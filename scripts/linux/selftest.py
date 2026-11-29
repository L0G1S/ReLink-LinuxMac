"""Phase 1 of the Linux testing plan (README.md, "Linux"): what this PC can check without the game.

    python -I scripts/linux/selftest.py [--work <dir>] [--jobs <n>] [--only vk,host,tests]

    vk      the Vulkan back end, relink_vk.so (macOS: relink_vk.dylib), built as a player's build makes it: nx2/build.py with
            RX_VK_ONLY=1, no game
    host    the host layer (host/ and host/posix) compiled with nx2/build.py's own Linux flags, then linked: every call it
            makes must have a definition on Linux. Only the game's own code is missing, which a build from the game brings
    tests   the tests of nx2/ that need neither the game nor Windows

RX_CPM names the Vulkan, SPIR-V and VMA headers (setup.sh downloads them into .relink/cpm). It writes
<work>/selftest-report.txt, for a tracker row or an issue. Exit status 0: everything passed.
"""
import argparse
import concurrent.futures
import os
import platform
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NX2 = os.path.join(ROOT, "nx2")
PY = [sys.executable, "-I", "-B"]
MACOS = sys.platform == "darwin"   # (macOS: the same steps, with Mach-O's names and Apple's linker)
VK_LIB = "relink_vk.dylib" if MACOS else "relink_vk.so"

# (game-free and Linux-ready: each runs as `python -I -B nx2/<name>.py`. The others need the game's files (--romfs, an exefs),
# a Windows fixture (windows.h, relink_game.dll) or a developer's own tools)
TESTS = ["test_cbuf_table_extent", "test_darwin_posix", "test_direct_ub_snapshot", "test_dump_ssbo_read", "test_exefs_mods", "test_group_marks",
         "test_mapped_memory_info", "test_mem_gate", "test_mesh_dynamic_state", "test_nup_codec", "test_nup_listing",
         "test_nup_paths", "test_nup_read_name", "test_nup_verify", "test_pgo_rt_linux", "test_radv_submit_thread",
         "test_romfs_version", "test_step_cuts", "test_step_rate", "test_timeline_modes", "test_version",
         "test_vk_accessors_once", "test_vk_failed_upscale_external", "test_vk_linux_presentation"]
HEADER_TESTS = ["test_texture_init_barrier"]   # (given --headers <Vulkan-Headers/include>)

# What only the game's own build defines: the lifted functions (f_<address>), the image's entry points and modules
# (hos_image.c), the lookup and dirty-page tables (a64_table.c), suyu's runtime (a64_suyu.c) and libopus, which the
# build compiles from third_party/opus. Any other undefined symbol is a call with no Linux definition
GAME_SYMBOLS = re.compile(r"^(f_[0-9a-f]+|hos_entry_\w+|hos_image_\w+|hos_module_\w+|hos_main_build_id|hos_main_stack_size|"
                          r"hos_program_id|hos_thread_(start|exit)_hook|a64_(dirty|icall|lookup)|recomp_\w+|opus_\w+)$")


def tail(text, n=25):
    lines = [l for l in text.splitlines() if l.strip()]
    errors = [l for l in lines if "error" in l.lower()]
    return "\n".join(errors[:n] if errors else lines[-n:])


def cpm_headers(name):
    root = os.environ.get("RX_CPM", "")
    d = os.path.join(root, name)
    if not root or not os.path.isdir(d) or not os.listdir(d):
        return None
    return os.path.join(d, sorted(os.listdir(d))[-1], "include")


def step_vk(work, jobs):
    if not cpm_headers("vulkanheaders"):
        return False, "RX_CPM does not hold the Vulkan headers (run ./setup.sh --no-build first)"
    out = os.path.join(work, "vk")
    env = dict(os.environ, RX_VK_ONLY="1", RX_RELEASE="1", OOT_WORK=out)
    t = time.time()
    r = subprocess.run(PY + [os.path.join(NX2, "build.py"), "--standalone", "--jobs", str(jobs)], cwd=ROOT, env=env,
                       capture_output=True, text=True, errors="replace")
    with open(os.path.join(work, "vk.log"), "w", encoding="utf-8") as f:
        f.write(r.stdout + r.stderr)
    lib = os.path.join(out, "sa", "build", VK_LIB)
    if r.returncode or not os.path.isfile(lib):
        return False, "nx2/build.py stopped (exit %d):\n%s" % (r.returncode, tail(r.stdout + r.stderr))
    return True, "%s %d MB in %.0f s" % (VK_LIB, os.path.getsize(lib) >> 20, time.time() - t)


def step_host(work, jobs):
    host_work = os.path.join(work, "host")
    os.environ["OOT_WORK"] = host_work   # (before nx2/kit.py is imported: its WORK)
    sys.path[:0] = [NX2, os.path.join(ROOT, "third_party", "a64-kit", "tools"), os.path.join(ROOT, "third_party", "a64-kit", "lift")]
    import build
    import rtgen
    import suyu_rt_fixes
    import a64_rtgen
    if not build.LINUX:
        return False, "nx2/build.py is set for Windows here (RX_TARGET=windows)"
    if not build.FFMPEG_LX:
        return False, "FFmpeg's development files were not found (pkg-config libavcodec libavutil libswscale libswresample)"
    rt64 = rtgen.write(os.path.join(host_work, "rt64"))
    gen = os.path.join(host_work, "gen")
    suyu_rt_fixes.install()
    a64_rtgen.write(gen)   # (a64_suyu.h: suyu's runtime header, as the lift writes it; no game needed)
    with open(os.path.join(gen, "a64_fpx.h"), "w") as f:   # (the lift's FP helpers for the game's code: none called by host/)
        f.write("/* selftest: the lift writes the real one */\n#pragma once\n")
    # (nx2/build.py's Linux host sources and flags, as its main() builds them)
    srcs = sorted(os.path.join(build.HOST, f) for f in os.listdir(build.HOST)
                  if f.endswith(".c") and f not in ("pgo_rt.c", "display.c", "mf_av1.c", "rx_nowgpu.c"))
    srcs += [os.path.join(build.POSIX, f) for f in ("win32_posix.c", "display_sdl.c", "linux_stubs.c",
                                                    "darwin_host.c" if MACOS else "prof.c")]
    flags = build.target() + build.CPU + ["-I" + build.POSIX, "-D_GNU_SOURCE", "-I" + build.HOST, "-I" + rt64, "-I" + gen,
                                          "-Wno-everything", "-O2", "-g0"] + build.CX16 + ["-DA64_POLLING"] + build.WRITE_TRACK + \
        ["-I" + os.path.join(build.OPUS, "include")] + build.FFMPEG_LX[0]
    cc = build.toolchain.need(build.toolchain.find("clang"))
    obj_dir = os.path.join(host_work, "obj")
    os.makedirs(obj_dir, exist_ok=True)

    def compile_one(src):
        obj = os.path.join(obj_dir, os.path.basename(os.path.dirname(src)) + "_" + os.path.basename(src)[:-2] + ".o")
        r = subprocess.run([cc] + flags + ["-c", src, "-o", obj], capture_output=True, text=True, errors="replace")
        return src, obj, r

    failed, objs = [], []
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for src, obj, r in pool.map(compile_one, srcs):
            if r.returncode:
                failed.append("%s:\n%s" % (os.path.relpath(src, ROOT), tail(r.stderr, 6)))
            else:
                objs.append(obj)
    if failed:
        return False, "%d of %d host sources did not compile:\n%s" % (len(failed), len(srcs), "\n".join(failed))
    exe = os.path.join(host_work, "relink-host-check")
    if MACOS:   # (Apple's ld, as nx2/build.py links the game there)
        link = [cc] + build.target() + ["-o", exe, "-Wl,-exported_symbol,_hos_posix_*"]
    else:
        link = [cc] + build.target() + ["-fuse-ld=lld", "-o", exe, "-Wl,--error-limit=0", "-Wl,--export-dynamic-symbol=hos_posix_*"]
    r = subprocess.run(link + objs + build.FFMPEG_LX[1] + build.HOST_LIBS, capture_output=True, text=True, errors="replace")
    out = r.stdout + r.stderr
    with open(os.path.join(work, "host-link.log"), "w", encoding="utf-8") as f:
        f.write(out)
    if MACOS:   # (ld: '  "_name", referenced from:'; C names with Mach-O's leading underscore, C++ ones demangled)
        undefined = sorted({re.sub(r"^_", "", m.group(1)) for m in re.finditer(r'^\s+"(.+)", referenced from:', out, re.M)})
        other = [l for l in out.splitlines() if l.startswith("ld: ") and "symbol(s) not found" not in l and
                 "warning" not in l]
    else:
        undefined = sorted({m.group(1).strip() for m in re.finditer(r"undefined symbol: (.+)", out)})
        # (the linker's own errors other than those: clang's closing "linker command failed" is only their sum)
        other = [l for l in out.splitlines() if "error:" in l and "undefined symbol" not in l and "linker command failed" not in l]
    missing = [s for s in undefined if not GAME_SYMBOLS.match(s)]
    if missing or other:
        return False, "%d host sources compiled; the link found %s%s" % (
            len(srcs), "calls with no Linux definition: " + ", ".join(missing) if missing else "",
            ("\n" if missing else "") + "\n".join(other[:20]))
    return True, "%d host sources compiled and linked; only the game's own %d symbols left to its build" % (
        len(srcs), len(undefined))


def step_tests(work, jobs):
    headers = cpm_headers("vulkanheaders")
    runs = [(t, []) for t in TESTS] + [(t, ["--headers", headers]) for t in HEADER_TESTS if headers]
    results, skipped = [], [t for t in HEADER_TESTS if not headers]

    def one(item):
        name, extra = item
        r = subprocess.run(PY + [os.path.join(NX2, name + ".py")] + extra, cwd=ROOT, capture_output=True, text=True,
                           errors="replace", timeout=900)
        return name, r

    with concurrent.futures.ThreadPoolExecutor(max_workers=min(jobs, 8)) as pool:
        for name, r in pool.map(one, runs):
            out = r.stdout + r.stderr
            results.append((name, r.returncode, out))
            if r.returncode == 0 and "skipped" in out.lower():
                skipped.append(name)
    with open(os.path.join(work, "tests.log"), "w", encoding="utf-8") as f:
        for name, code, out in results:
            f.write("==== %s (exit %d)\n%s\n" % (name, code, out))
    bad = [(n, c, o) for n, c, o in results if c]
    if bad:
        return False, "%d of %d tests failed:\n%s" % (len(bad), len(results), "\n".join(
            "%s (exit %d): %s" % (n, c, tail(o, 4)) for n, c, o in bad))
    return True, "%d tests passed%s" % (len(results) - len(skipped), ", %d skipped (%s)" % (len(skipped), ", ".join(skipped))
                                         if skipped else "")


def environment():
    info = {}
    try:
        with open("/etc/os-release") as f:
            info.update(l.strip().split("=", 1) for l in f if "=" in l)
    except OSError:
        pass

    def first_line(cmd):
        try:
            return subprocess.run(cmd, capture_output=True, text=True, timeout=20).stdout.strip().splitlines()[0]
        except (OSError, IndexError, subprocess.SubprocessError):
            return "-"
    gpu = "-"
    if shutil.which("vulkaninfo"):
        try:
            text = subprocess.run(["vulkaninfo", "--summary"], capture_output=True, text=True, timeout=20).stdout
            names = re.findall(r"deviceName\s*=\s*(.+)", text)
            drivers = re.findall(r"driverInfo\s*=\s*(.+)", text)
            gpu = "; ".join("%s (%s)" % (n.strip(), d.strip()) for n, d in zip(names, drivers)) or "no Vulkan device"
        except (OSError, subprocess.SubprocessError):
            pass
    profile = "-"
    prof = os.path.join(ROOT, "work", "relink_pieces.prof")
    if os.path.isfile(prof) and shutil.which("clang"):   # (as nx2/make_game.py profile_readable asks it)
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "t.c")
            with open(src, "w") as f:
                f.write("int f(int x) { return x + 1; }\n")
            r = subprocess.run(["clang", "-O2", "-Wno-everything", "-fprofile-instr-use=" + prof, "-c", src, "-o",
                                os.path.join(d, "t.o")], capture_output=True, text=True)
        profile = "readable" if r.returncode == 0 else "not readable by this clang (the game is built without it)"
    distro = "macOS %s (%s)" % (platform.mac_ver()[0], platform.machine()) if MACOS else info.get("PRETTY_NAME", "?").strip('"')
    return [("distribution", distro), ("kernel", platform.release()),
            ("compiler", first_line(["clang", "--version"])), ("python", platform.python_version()),
            ("ffmpeg (libavcodec)", first_line(["pkg-config", "--modversion", "libavcodec"])), ("gpu", gpu),
            ("play profile", profile),
            ("source", first_line(["git", "-C", ROOT, "describe", "--tags", "--always", "--dirty"]))]


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--work", default=os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"),
                                                  "relink-selftest"))
    p.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    p.add_argument("--only", default="vk,host,tests", help="the steps to run, of vk, host and tests")
    a = p.parse_args()
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    steps = [s for s in ("vk", "host", "tests") if s in a.only.split(",")]
    env = environment()
    for k, v in env:
        print("%-20s %s" % (k + ":", v), flush=True)
    results = []
    for s in steps:
        print("\n==> %s" % {"vk": "the Vulkan back end (%s)" % VK_LIB, "host": "the host layer (host/, host/posix)",
                            "tests": "the game-free tests"}[s], flush=True)
        try:
            ok, text = {"vk": step_vk, "host": step_host, "tests": step_tests}[s](work, max(1, a.jobs))
        except Exception as e:   # (said as a failed step, with what stopped it)
            ok, text = False, "%s: %s" % (type(e).__name__, e)
        results.append((s, ok, text))
        print(("PASS  " if ok else "FAIL  ") + text, flush=True)
    report = os.path.join(work, "selftest-report.txt")
    with open(report, "w", encoding="utf-8") as f:
        f.write("ReLink Linux self-test (phase 1), %s\n\n" % time.strftime("%Y-%m-%d %H:%M"))
        f.writelines("%-20s %s\n" % (k + ":", v) for k, v in env)
        f.write("\n")
        f.writelines("%s  %s: %s\n" % ("PASS" if ok else "FAIL", s, text) for s, ok, text in results)
    good = all(ok for _, ok, _ in results)
    print("\n%s. The report: %s (logs beside it)" % ("All passed" if good else "Something failed", report), flush=True)
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())

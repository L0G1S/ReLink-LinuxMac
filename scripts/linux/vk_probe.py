"""What this machine's Vulkan gives the game's renderer, before the game's first start (testing phase 3), game-free.

    python -I scripts/linux/vk_probe.py [--work <dir>] [--portability] [--device <n>] [--frames <n>] [--no-window]

Builds scripts/linux/vk_probe.c against the release's Vulkan headers (RX_CPM, as the self-test takes them) and runs it:
the devices the renderer's instance sees (and those portability enumeration adds: MoltenVK); a window on SDL, its
surface's formats, colour spaces, present modes and image counts, a swapchain presenting cleared frames on the device
pick_device would take; and host memory imported as the guest window would be (VK_EXT_external_memory_host). It needs
a display, so it is not part of --selftest (which runs headless in containers): without one it lists the devices and
says the window was skipped. Writes <work>/vk-probe.txt. Exit status 0: everything it tried passed.

  --portability   the window and the imports on the portability instance too (with --device: MoltenVK on macOS)
  --device <n>    that device of the instance's list, as RX_VK_DEVICE picks one for the game
"""
import argparse
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MACOS = sys.platform == "darwin"


def vulkan_headers(given):
    if given:
        return given
    root = os.environ.get("RX_CPM") or os.path.join(ROOT, ".relink", "cpm")
    d = os.path.join(root, "vulkanheaders")
    if os.path.isdir(d) and os.listdir(d):
        return os.path.join(d, sorted(os.listdir(d))[-1], "include")
    return None


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--work", default=os.path.join(ROOT, ".relink", "vk-probe"))
    p.add_argument("--headers", default="", help="a Vulkan-Headers include folder (default: RX_CPM's)")
    p.add_argument("--cc", default=os.environ.get("CC") or "clang")
    p.add_argument("--portability", action="store_true")
    p.add_argument("--device", type=int)
    p.add_argument("--frames", type=int, default=90)
    p.add_argument("--no-window", action="store_true")
    a = p.parse_args()
    headers = vulkan_headers(a.headers)
    if not headers or not os.path.isfile(os.path.join(headers, "vulkan", "vulkan.h")):
        sys.exit("no Vulkan headers: run ./setup.sh --no-build first (it downloads them into .relink/cpm), or give --headers")
    cc = shutil.which(a.cc)
    if not cc:
        sys.exit("%s is not installed" % a.cc)
    os.makedirs(a.work, exist_ok=True)
    exe = os.path.join(a.work, "vk_probe")
    target = []
    if MACOS:   # (nx2/build.py's macOS target)
        sdk = os.environ.get("SDKROOT") or subprocess.run(["xcrun", "--sdk", "macosx", "--show-sdk-path"], capture_output=True,
                                                          text=True).stdout.strip()
        target = ["-isysroot", sdk, "-mmacosx-version-min=14.4"]
    r = subprocess.run([cc] + target + ["-O1", "-g", "-Wno-everything", "-I" + headers,
                                        os.path.join(ROOT, "scripts", "linux", "vk_probe.c"), "-o", exe] +
                       ([] if MACOS else ["-ldl"]), capture_output=True, text=True)
    if r.returncode:
        sys.exit("vk_probe.c did not compile:\n" + r.stderr[-3000:])
    args = [exe, "--frames", str(a.frames)] + (["--portability"] if a.portability else []) + \
        (["--device", str(a.device)] if a.device is not None else []) + (["--no-window"] if a.no_window else [])
    report = os.path.join(a.work, "vk-probe.txt")
    with open(report, "w", encoding="utf-8") as out:
        proc = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        for line in proc.stdout:
            sys.stdout.write(line)
            sys.stdout.flush()
            out.write(line)
        code = proc.wait()
    print("The report: %s" % report)
    return code


if __name__ == "__main__":
    sys.exit(main())

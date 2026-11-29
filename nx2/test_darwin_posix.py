"""macOS: host/posix's Darwin pieces run as Windows' calls do, game-free.

    python -I -B nx2/test_darwin_posix.py [--cc clang]

host/posix/win32_posix.c is compiled with nx2/build.py's macOS flags beside a fixture that checks, on Apple Silicon:
fibers on darwin_posix.h's arm64 switch (ping-pong, the callee-saved FP registers and FPCR kept per fiber, a 64 MB stack
not committed up front, a fiber that returns ending its thread); host/posix/hos_setjmp_arm64.h's setjmp / longjmp across
deep frames inside a fiber; futexes on os_sync_wait_on_address (WaitOnAddress woken and timed out, a condition variable's
timeout); a 4 KB decommit inside a 16 KB page reading as zero with its neighbours kept; GlobalMemoryStatusEx and the
executable's path. Skipped elsewhere: Linux's fibers and futexes are glibc's and the kernel's.
"""
import argparse
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include <windows.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include "hos_setjmp_arm64.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); return 1; } } while (0)

static uint64_t fpcr(void) { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
static void set_fz(int on) { uint64_t v = fpcr(); v = on ? v | (1ull << 24) : v & ~(1ull << 24); __asm__ volatile("msr fpcr, %0" : : "r"(v)); }

static void *main_fiber, *fa, *fb;
static int steps, jumped, fz_kept = 1;
static double kept_d;
static void *jb[32];
__attribute__((noinline)) static void deep_jump(int n) { volatile char pad[512]; pad[0] = (char)n; if (n) deep_jump(n - 1); recomp_sj_longjmp(jb, 0); }
static void WINAPI fiber_a(void *p) {
    register double d8 __asm__("d8") = 2.5 * (double)(intptr_t)p;   /* (callee-saved: kept across the switches) */
    set_fz(1);
    for (int i = 0; i < 3; i++) {
        steps++;
        if (recomp_sj_setjmp(jb) == 0) deep_jump(40);
        else jumped++;
        SwitchToFiber(fb);
        if (!(fpcr() >> 24 & 1)) fz_kept = 0;
        __asm__ volatile("" : "+w"(d8));
    }
    kept_d = d8;
    SwitchToFiber(main_fiber);
}
static void WINAPI fiber_b(void *p) { (void)p; set_fz(0); for (;;) { steps += 10; SwitchToFiber(fa); } }

static void WINAPI returns(void *p) { (void)p; }
static DWORD WINAPI ends_by_returning(void *p) {
    (void)p;
    ConvertThreadToFiber(NULL);
    SwitchToFiber(CreateFiber(1 << 20, returns, NULL));
    return 7;   /* (not reached: the fiber's return ends the thread) */
}

static volatile uint32_t word;
static DWORD WINAPI waker(void *p) { (void)p; Sleep(20); __atomic_store_n(&word, 1, __ATOMIC_SEQ_CST); WakeByAddressSingle((void *)&word); return 0; }

int main(void) {
    /* fibers and setjmp */
    set_fz(0);
    main_fiber = ConvertThreadToFiber(NULL);
    fa = CreateFiber(256 << 10, fiber_a, (void *)(intptr_t)2);
    fb = CreateFiber(256 << 10, fiber_b, NULL);
    SwitchToFiber(fa);
    CHECK(steps == 33);
    CHECK(jumped == 3);
    CHECK(kept_d == 5.0);
    CHECK(fz_kept);
    CHECK(!(fpcr() >> 24 & 1));   /* (the thread's own FPCR back) */
    struct rusage ru0, ru1;
    getrusage(RUSAGE_SELF, &ru0);
    void *big = CreateFiberEx(64 << 10, 64 << 20, FIBER_FLAG_FLOAT_SWITCH, fiber_b, NULL);
    getrusage(RUSAGE_SELF, &ru1);
    CHECK(big != NULL);
    CHECK(ru1.ru_maxrss - ru0.ru_maxrss < (8 << 20));   /* (bytes on macOS: the 64 MB stack is not touched) */
    DeleteFiber(big);
    HANDLE t = CreateThread(NULL, 0, ends_by_returning, NULL, 0, NULL);
    CHECK(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0);
    DWORD code = 99;
    CHECK(GetExitCodeThread(t, &code) && code == 0);
    CloseHandle(t);

    /* futexes */
    uint32_t zero = 0;
    t = CreateThread(NULL, 0, waker, NULL, 0, NULL);
    CHECK(WaitOnAddress((void *)&word, &zero, 4, 5000));
    CHECK(word == 1);
    WaitForSingleObject(t, INFINITE), CloseHandle(t);
    uint32_t one = 1;
    CHECK(!WaitOnAddress((void *)&word, &one, 4, 30) && GetLastError() == ERROR_TIMEOUT);
    SRWLOCK l = SRWLOCK_INIT;
    CONDITION_VARIABLE cv;
    InitializeConditionVariable(&cv);
    AcquireSRWLockExclusive(&l);
    CHECK(!SleepConditionVariableSRW(&cv, &l, 30, 0) && GetLastError() == ERROR_TIMEOUT);
    ReleaseSRWLockExclusive(&l);

    /* a 4 KB decommit inside a 16 KB page */
    uint8_t *m = (uint8_t *)VirtualAlloc(NULL, 1 << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(m != NULL);
    memset(m, 0x5a, 1 << 20);
    CHECK(VirtualFree(m + 0x5000, 0x1000, MEM_DECOMMIT));
    CHECK(m[0x5000] == 0 && m[0x5fff] == 0);
    CHECK(m[0x4fff] == 0x5a && m[0x6000] == 0x5a);
    CHECK(VirtualFree(m + 0x8000, 0x10000, MEM_DECOMMIT));   /* (whole 16 KB pages and parts) */
    CHECK(m[0x8000] == 0 && m[0x17fff] == 0 && m[0x7fff] == 0x5a && m[0x18000] == 0x5a);
    CHECK(VirtualFree(m, 0, MEM_RELEASE));

    /* memory and paths */
    MEMORYSTATUSEX ms = {sizeof ms};
    uint64_t total = 0;
    size_t len = sizeof total;
    sysctlbyname("hw.memsize", &total, &len, NULL, 0);
    CHECK(GlobalMemoryStatusEx(&ms));
    CHECK(ms.ullTotalPhys == total && ms.ullAvailPhys > 0 && ms.ullAvailPhys <= total);
    char exe[1024];
    CHECK(GetModuleFileNameA(NULL, exe, sizeof exe) > 0 && exe[0] == '/');
    /* (the libraries setup.sh installs, by their Windows names: Homebrew's SDL, the Vulkan loader) */
    static const char *libs[][2] = {{"SDL3.dll", "libSDL3"}, {"SDL2.dll", "libSDL2"}, {"vulkan-1.dll", "libvulkan"}};
    for (int i = 0; i < 3; i++) {
        HMODULE m = LoadLibraryA(libs[i][0]);
        char path[1024] = "";
        if (m) GetModuleFileNameA(m, path, sizeof path);
        printf("  %s: %s\n", libs[i][0], m ? path : "not installed");
        if (m) CHECK(strstr(path, libs[i][1]) && path[0] == '/');
    }
    printf("darwin posix: fibers, setjmp, futexes, decommits, memory status ok\n");
    return 0;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--cc", default=os.environ.get("CC") or "clang")
    a = p.parse_args()
    if sys.platform != "darwin" or platform.machine() != "arm64":
        print("darwin posix: skipped (macOS on Apple Silicon only)")
        return 0
    cc = shutil.which(a.cc)
    if not cc:
        print("darwin posix: skipped (no %s)" % a.cc)
        return 0
    sdk = os.environ.get("SDKROOT") or subprocess.run(["xcrun", "--sdk", "macosx", "--show-sdk-path"], capture_output=True,
                                                      text=True).stdout.strip()
    # (nx2/build.py's macOS target, and the flags it gives win32_posix.c)
    target = ["-isysroot", sdk, "-mmacosx-version-min=14.4", "-mcpu=apple-m1"]
    flags = target + ["-O2", "-g0", "-D_GNU_SOURCE", "-I" + str(ROOT / "host" / "posix"), "-Wno-everything"]
    with tempfile.TemporaryDirectory(prefix="relink-darwin-posix-") as td:
        tmp = Path(td)
        (tmp / "fixture.c").write_text(FIXTURE, encoding="utf-8")
        for src, obj in ((ROOT / "host" / "posix" / "win32_posix.c", tmp / "w.o"), (tmp / "fixture.c", tmp / "f.o")):
            subprocess.run([cc] + flags + ["-c", str(src), "-o", str(obj)], check=True)
        exe = tmp / "fixture"
        subprocess.run([cc] + target + [str(tmp / "f.o"), str(tmp / "w.o"), "-Wl,-U,_hos_sdl_audio_open", "-o", str(exe)],
                       check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        return r.returncode


if __name__ == "__main__":
    sys.exit(main())

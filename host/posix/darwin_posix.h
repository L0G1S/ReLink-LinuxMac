/* (macOS) What win32_posix.c takes from Linux, on Darwin. Included by that file alone, after <windows.h>; Apple Silicon,
   macOS 14.4 or later (os_sync_wait_on_address). */
#pragma once
#include <limits.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <os/os_sync_wait_on_address.h>
#include <pthread/qos.h>
#include <ptrauth.h>
#include <sys/sysctl.h>
#include "darwin_zero.h"

#ifndef MAP_STACK
#define MAP_STACK 0
#endif
#define MAP_FIXED_NOREPLACE 0   /* (the address is a hint, and VirtualAlloc refuses any other) */
#define PAGE_BYTES ((uintptr_t)sysconf(_SC_PAGESIZE))   /* (16 KB) */
#define fdatasync fsync

/* the names Homebrew's and the Vulkan SDK's libraries have */
#define SDL3_LIB "libSDL3.0.dylib"
#define SDL2_LIB "libSDL2-2.0.0.dylib"
#define VULKAN_LIB "libvulkan.1.dylib"
/* (dlopen looks in neither Homebrew's folder nor, in every kind of process, /usr/local/lib) */
static void *open_installed(const char *name) {
    static const char *dirs[] = {"/opt/homebrew/lib", "/usr/local/lib"};
    void *m = NULL;
    for (size_t i = 0; !m && i < sizeof dirs / sizeof dirs[0]; i++) {
        char p[PATH_MAX];
        snprintf(p, sizeof p, "%s/%s", dirs[i], name);
        m = dlopen(p, RTLD_NOW | RTLD_LOCAL);
    }
    return m;
}

/* Linux's futex, the two operations used: 0, or -1 with errno (ETIMEDOUT) */
#define FUTEX_WAIT_PRIVATE 0
#define FUTEX_WAKE_PRIVATE 1
static long futex(volatile uint32_t *a, int op, uint32_t v, const struct timespec *ts) {
    void *at = (void *)(uintptr_t)a;
    if (op == FUTEX_WAKE_PRIVATE) {   /* (v: how many to wake, one or all) */
        if (v == 1) os_sync_wake_by_address_any(at, 4, OS_SYNC_WAKE_BY_ADDRESS_NONE);
        else os_sync_wake_by_address_all(at, 4, OS_SYNC_WAKE_BY_ADDRESS_NONE);
        return 0;   /* (nobody waiting is not an error) */
    }
    int r;
    if (ts) {
        const uint64_t ns = (uint64_t)ts->tv_sec * 1000000000ULL + (uint64_t)ts->tv_nsec;
        if (!ns) {   /* (a zero timeout is refused) */
            if (__atomic_load_n(a, __ATOMIC_SEQ_CST) != v) return 0;
            errno = ETIMEDOUT;
            return -1;
        }
        r = os_sync_wait_on_address_with_timeout(at, v, 4, OS_SYNC_WAIT_ON_ADDRESS_NONE, OS_CLOCK_MACH_ABSOLUTE_TIME, ns);
    } else {
        r = os_sync_wait_on_address(at, v, 4, OS_SYNC_WAIT_ON_ADDRESS_NONE);
    }
    return r < 0 ? -1 : 0;
}

/* Fibers on arm64 (AAPCS64): a switch keeps what a call must keep, x19-x30 and d8-d15, and FPCR (a fiber's own, as
   Windows keeps the FP state with FIBER_FLAG_FLOAT_SWITCH), on the stack being left; that stack's pointer goes into
   *from. x18 is the platform's and is left alone. A new fiber's stack starts as a switch's frame whose x30 is the
   trampoline, which calls entry(x19, x20) */
#define FIBER_FRAME 176
__attribute__((naked)) static void darwin_fiber_swap(void **from, void *to) {
    __asm__ volatile(
        "sub sp, sp, #176\n\t"
        "stp x19, x20, [sp, #0]\n\t"
        "stp x21, x22, [sp, #16]\n\t"
        "stp x23, x24, [sp, #32]\n\t"
        "stp x25, x26, [sp, #48]\n\t"
        "stp x27, x28, [sp, #64]\n\t"
        "stp x29, x30, [sp, #80]\n\t"
        "stp d8, d9, [sp, #96]\n\t"
        "stp d10, d11, [sp, #112]\n\t"
        "stp d12, d13, [sp, #128]\n\t"
        "stp d14, d15, [sp, #144]\n\t"
        "mrs x9, fpcr\n\t"
        "str x9, [sp, #160]\n\t"
        "mov x9, sp\n\t"
        "str x9, [x0]\n\t"
        "mov sp, x1\n\t"
        "ldr x9, [sp, #160]\n\t"
        "msr fpcr, x9\n\t"
        "ldp x19, x20, [sp, #0]\n\t"
        "ldp x21, x22, [sp, #16]\n\t"
        "ldp x23, x24, [sp, #32]\n\t"
        "ldp x25, x26, [sp, #48]\n\t"
        "ldp x27, x28, [sp, #64]\n\t"
        "ldp x29, x30, [sp, #80]\n\t"
        "ldp d8, d9, [sp, #96]\n\t"
        "ldp d10, d11, [sp, #112]\n\t"
        "ldp d12, d13, [sp, #128]\n\t"
        "ldp d14, d15, [sp, #144]\n\t"
        "add sp, sp, #176\n\t"
        "ret\n\t");
}
__attribute__((naked, noreturn)) static void darwin_fiber_trampoline(void) {
    __asm__ volatile(
        "mov w0, w19\n\t"
        "mov w1, w20\n\t"
        "blr x21\n\t"
        "brk #1\n\t");   /* (entry does not return: a fiber that ends ends its thread) */
}
/* a new fiber's first frame at the top of its stack; the stack pointer its first switch takes */
static void *darwin_fiber_stack(void *stack, size_t size, void (*entry)(unsigned, unsigned), unsigned a0, unsigned a1) {
    uint64_t *frame = (uint64_t *)((((uintptr_t)stack + size) & ~(uintptr_t)15) - FIBER_FRAME);
    memset(frame, 0, FIBER_FRAME);
    frame[0] = a0, frame[1] = a1, frame[2] = (uint64_t)(uintptr_t)entry;   /* (x19, x20, x21) */
    frame[11] = (uint64_t)(uintptr_t)darwin_fiber_trampoline;             /* (x30; x29 0: the end of a backtrace) */
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    frame[20] = fpcr;   /* (the creating thread's, until hos_fpcr_sync sets the fiber's) */
    return frame;
}

static pid_t thread_id(void) {
    uint64_t id = 0;
    pthread_threadid_np(NULL, &id);
    return (pid_t)id;
}
static int thread_cpu_time(pthread_t th, struct timespec *ts) {   /* (user and system together) */
    thread_basic_info_data_t info;
    mach_msg_type_number_t n = THREAD_BASIC_INFO_COUNT;
    if (thread_info(pthread_mach_thread_np(th), THREAD_BASIC_INFO, (thread_info_t)&info, &n) != KERN_SUCCESS) return -1;
    const long us = (long)info.user_time.microseconds + info.system_time.microseconds;
    ts->tv_sec = info.user_time.seconds + info.system_time.seconds + us / 1000000;
    ts->tv_nsec = (us % 1000000) * 1000;
    return 0;
}

/* total and available memory; swap grows on demand here, so the free commit is what is available and the free swap */
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX *ms) {
    if (!ms) return FALSE;
    uint64_t total = 0;
    size_t len = sizeof total;
    if (sysctlbyname("hw.memsize", &total, &len, NULL, 0) || !total) return FALSE;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t n = HOST_VM_INFO64_COUNT;
    const mach_port_t host = mach_host_self();
    const kern_return_t r = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &n);
    mach_port_deallocate(mach_task_self(), host);
    if (r != KERN_SUCCESS) return FALSE;
    /* (free, and what the kernel takes back at once: inactive and purgeable pages; speculative ones count as free) */
    uint64_t avail = ((uint64_t)vm.free_count + vm.inactive_count + vm.purgeable_count) * (uint64_t)sysconf(_SC_PAGESIZE);
    if (avail > total) avail = total;
    struct xsw_usage swap = {0};
    len = sizeof swap;
    if (sysctlbyname("vm.swapusage", &swap, &len, NULL, 0)) swap.xsu_total = swap.xsu_avail = 0;
    const DWORD length = ms->dwLength;
    memset(ms, 0, sizeof *ms);
    ms->dwLength = length;
    ms->ullTotalPhys = total, ms->ullAvailPhys = avail;
    ms->dwMemoryLoad = (DWORD)((total - avail) * 100 / total);
    ms->ullTotalPageFile = total + swap.xsu_total;
    ms->ullAvailPageFile = avail + swap.xsu_avail;
    ms->ullTotalVirtual = ms->ullAvailVirtual = 0x7FFFFFFEFFFFULL - 0x10000;
    return TRUE;
}

/* VirtualQuery outside the guest window: the region at or after the address */
static void region_query(uintptr_t a, uintptr_t page, MEMORY_BASIC_INFORMATION *mbi) {
    mach_vm_address_t at = a;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    mbi->State = MEM_FREE, mbi->Protect = PAGE_NOACCESS, mbi->RegionSize = (size_t)sysconf(_SC_PAGESIZE);
    page = a & ~(uintptr_t)(sysconf(_SC_PAGESIZE) - 1);
    mbi->BaseAddress = (void *)page;
    if (mach_vm_region(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &n, &object) !=
        KERN_SUCCESS)
        return;
    if (a < at) {
        mbi->RegionSize = at - page;
        return;
    }
    mbi->AllocationBase = (void *)(uintptr_t)at;
    mbi->RegionSize = at + size - page;
    const int r = info.protection & VM_PROT_READ, w = info.protection & VM_PROT_WRITE, x = info.protection & VM_PROT_EXECUTE;
    mbi->State = r || w || x ? MEM_COMMIT : MEM_RESERVE;
    mbi->Protect = mbi->AllocationProtect = !r ? PAGE_NOACCESS : x ? (w ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ)
                                                                   : (w ? PAGE_READWRITE : PAGE_READONLY);
    mbi->Type = 0x20000;
}

static void exe_path(char *out, size_t cap) {
    char raw[PATH_MAX], full[PATH_MAX];
    uint32_t n = sizeof raw;
    out[0] = 0;
    if (_NSGetExecutablePath(raw, &n)) return;
    snprintf(out, cap, "%s", realpath(raw, full) ? full : raw);
}
/* the file a dlopen handle was loaded from: no dlinfo, so each loaded image is asked for its handle */
static void module_path(void *m, char *out, size_t cap) {
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char *name = _dyld_get_image_name(i);
        void *h = name ? dlopen(name, RTLD_LAZY | RTLD_NOLOAD) : NULL;
        if (!h) continue;
        dlclose(h);
        if (h == m) { snprintf(out, cap, "%s", name); return; }
    }
}

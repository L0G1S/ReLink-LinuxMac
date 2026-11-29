/* (macOS) The executable's own Darwin pieces: the guest window (host/hos_main.c reserve_guest), freeing guest pages so
   that they read as zero (hos_posix_guest_discard, which the Vulkan back end's VirtualFree finds by name), and the
   profilers' start, which on Linux is host/posix/prof.c's (perf events: none here yet). */
#include "../hos.h"
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <windows.h>
#include "darwin_zero.h"

/* the whole window readable and writable at once, its pages made as they are first touched, as on Linux. Anonymous
   memory only: no memfd here, and both Mac drivers import host memory (VK_EXT_external_memory_host) */
int hos_darwin_guest_window(void *base, uint64_t size) {
    void *p = mmap(base, (size_t)size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    if (p == base) return 1;
    if (p != MAP_FAILED) munmap(p, (size_t)size);   /* (taken already: the kernel put it elsewhere) */
    hos_log("mem: the guest window cannot be reserved at %p (errno %d)", base, errno);
    return 0;
}

int hos_guest_memfd = -1;   /* (never a memfd here) */
int hos_posix_guest_memfd(void) { return -1; }
int hos_posix_guest_discard(void *p, size_t n) { return darwin_zero(p, n); }

void hos_prof_start(void) {
    static const char *vars[] = {"HOS_PROFILE", "HOS_THREAD_TIMES", "HOS_SAMPLE", "HOS_SAMPLE_ALL", "HOS_WATCH"};
    for (size_t i = 0; i < sizeof vars / sizeof *vars; i++)
        if (getenv(vars[i])) hos_log("prof: %s is not in the macOS build yet", vars[i]);
}

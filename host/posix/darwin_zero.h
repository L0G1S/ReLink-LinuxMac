/* (macOS) Memory given back so that it reads as zero, on 16 KB pages: the whole pages inside the range freed with
   MADV_ZERO (the protection kept; a read-only page refuses it and gets fresh pages mapped over it), the partial pages at
   its ends cleared by hand where they are writable, as a 4 KB page of Windows' or Linux' would read after a decommit. */
#pragma once
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int darwin_writable(uintptr_t a) {
    mach_vm_address_t at = a;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    if (mach_vm_region(mach_task_self(), &at, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &n, &object) !=
        KERN_SUCCESS)
        return 0;
    return at <= a && (info.protection & VM_PROT_WRITE);
}
static int darwin_zero(void *p, size_t n) {
    const uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE), a = (uintptr_t)p, end = a + n;
    const uintptr_t lo = (a + page - 1) & ~(page - 1), hi = end & ~(page - 1);
    if (hi <= lo) {   /* (inside one page, or across one boundary with no whole page) */
        if (darwin_writable(a)) memset(p, 0, n);
        return 0;
    }
    if (a < lo && darwin_writable(a)) memset(p, 0, lo - a);
    if (hi < end && darwin_writable(hi)) memset((void *)hi, 0, end - hi);
    if (madvise((void *)lo, hi - lo, MADV_ZERO) == 0) return 0;
    return mmap((void *)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) == MAP_FAILED ? -1 : 0;
}

/* (macOS) host/hos_setjmp.c's pair on arm64 (AAPCS64), included by that file alone: its callee-saved registers
   (x19-x28, the frame pointer x29, the link register x30, the stack pointer, the low halves of v8-v15: d8-d15) and
   FPCR, as the x86-64 versions keep MXCSR. x18 is the platform's on Darwin and is left alone. buf in x0, the value in
   w1; the buffer (32 pointers): x19-x30 at 0-88, sp at 96, d8-d15 at 112-168, FPCR at 176 */
#pragma once

__attribute__((naked, returns_twice)) int recomp_sj_setjmp(void **buf) {
    __asm__ volatile(
        "stp x19, x20, [x0, #0]\n\t"
        "stp x21, x22, [x0, #16]\n\t"
        "stp x23, x24, [x0, #32]\n\t"
        "stp x25, x26, [x0, #48]\n\t"
        "stp x27, x28, [x0, #64]\n\t"
        "stp x29, x30, [x0, #80]\n\t"
        "mov x9, sp\n\t"
        "str x9, [x0, #96]\n\t"
        "stp d8, d9, [x0, #112]\n\t"
        "stp d10, d11, [x0, #128]\n\t"
        "stp d12, d13, [x0, #144]\n\t"
        "stp d14, d15, [x0, #160]\n\t"
        "mrs x9, fpcr\n\t"
        "str x9, [x0, #176]\n\t"
        "mov w0, #0\n\t"
        "ret\n\t");
}

__attribute__((naked, noreturn)) static void recomp_sj_longjmp(void **buf, int value) {
    __asm__ volatile(
        "ldp x19, x20, [x0, #0]\n\t"
        "ldp x21, x22, [x0, #16]\n\t"
        "ldp x23, x24, [x0, #32]\n\t"
        "ldp x25, x26, [x0, #48]\n\t"
        "ldp x27, x28, [x0, #64]\n\t"
        "ldp x29, x30, [x0, #80]\n\t"
        "ldr x9, [x0, #96]\n\t"
        "mov sp, x9\n\t"
        "ldp d8, d9, [x0, #112]\n\t"
        "ldp d10, d11, [x0, #128]\n\t"
        "ldp d12, d13, [x0, #144]\n\t"
        "ldp d14, d15, [x0, #160]\n\t"
        "ldr x9, [x0, #176]\n\t"
        "msr fpcr, x9\n\t"
        "cmp w1, #0\n\t"
        "csinc w0, w1, wzr, ne\n\t"   /* (0 comes back as 1, as longjmp's does) */
        "ret\n\t");                   /* (to x30: setjmp's return address) */
}

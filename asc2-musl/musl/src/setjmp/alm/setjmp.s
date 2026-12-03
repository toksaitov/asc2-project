# setjmp(buf): keeps in buf the registers that a function must give back,
# r4 to r7, fp and sp, and the return address in lr, and returns 0. The
# order is that of __jmp_buf in bits/setjmp.h.

.section .text

.global ___setjmp
.hidden ___setjmp
.global __setjmp
.global _setjmp
.global setjmp
.type __setjmp,%function
.type _setjmp,%function
.type setjmp,%function
___setjmp:
__setjmp:
_setjmp:
setjmp:
    lr 0x0(sp) r0
    sr r4 0x0(r0)
    sr r5 0x4(r0)
    sr r6 0x8(r0)
    sr r7 0xc(r0)
    sr fp 0x10(r0)
    sr sp 0x14(r0)
    sr lr 0x18(r0)
    li 0x0 r0
    ret

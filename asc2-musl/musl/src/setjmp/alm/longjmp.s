# longjmp(buf, val): puts back the registers that setjmp kept in buf and
# returns from that setjmp a second time, with val, or 1 if val is 0.

.section .text

.global _longjmp
.global longjmp
.type _longjmp,%function
.type longjmp,%function
_longjmp:
longjmp:
    lr 0x0(sp) r1
    lr 0x4(sp) r0
    cmp 0x0 r0
    jne _restore
    li 0x1 r0
_restore:
    lr 0x0(r1) r4
    lr 0x4(r1) r5
    lr 0x8(r1) r6
    lr 0xc(r1) r7
    lr 0x10(r1) fp
    lr 0x14(r1) sp
    lr 0x18(r1) lr
    ret

# The two steps of usertests that C has no words for. TinyCC has no
# `asm` in C code, so they are functions here.
#
# The caller has pushed the arguments, the first one on the top of the
# stack, and a function may change `r0`-`r3`.

.global validateint
.global readport

.section .text

# int validateint(int *p)
#
# The system call `sleep` with the stack pointer at `p`, so that the
# kernel looks for the argument of the call there. 13 is SYS_sleep of
# syscall.h. The kernel keeps `r2` over the call and returns the
# result of the call in `r0`.
validateint:
    lr 0(sp) r1
    mov sp r2
    mov r1 sp
    li 13 r0
    int 0x40
    mov r2 sp
    ret

# uchar readport(ushort port)
#
# Reads an IO port of the chip, which only the kernel may do: in a
# program `inb` raises the exception of a privileged instruction.
readport:
    lr 0(sp) r1
    inb r1 r0
    ret

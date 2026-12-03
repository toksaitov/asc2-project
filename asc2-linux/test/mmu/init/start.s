# The first instructions of the `/init` of the test of the kernel with the
# MMU, and its way into the kernel.
#
# The kernel starts a program at `_start`, the entry of its ELF file, in user
# mode with `sp` at the number of its arguments. A system call is `int 0x80`
# with the number in `r7`, the arguments in `r0` to `r5`, and the result in
# `r0`.

.global _start
.global syscall

.section .text
_start:
    call main

    # exit(the result of main)
    li 0x5d r7
    int 0x80

# long syscall(long number, long a, long b, long c, long d, long e, long f)
#
# C has pushed the arguments, the number last, so that it is on the top of
# the stack. A function keeps `r4` to `r7` for its caller.
syscall:
    push r4
    push r5
    push r7
    lr 12(sp) r7
    lr 16(sp) r0
    lr 20(sp) r1
    lr 24(sp) r2
    lr 28(sp) r3
    lr 32(sp) r4
    lr 36(sp) r5
    int 0x80
    pop r7
    pop r5
    pop r4
    ret

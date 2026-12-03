# The probe's first instructions and its system calls.
#
# `exec` starts a program with `argc` at the stack pointer and `argv` above
# it, which is where `main` looks for its arguments. A system call is
# `int 0x40` with the number of the call in `r0` (syscall.h); the kernel
# takes the arguments from the stack, where the caller of these functions
# has pushed them, and leaves the result in `r0`.

.global _start
.global fork
.global exit
.global wait
.global read
.global exec
.global dup
.global sleep
.global open
.global write
.global mknod

.section .text
_start:
    call main
exit:
    li 2 r0
    int 0x40
    jmp exit

fork:
    li 1 r0
    int 0x40
    ret

wait:
    li 3 r0
    int 0x40
    ret

read:
    li 5 r0
    int 0x40
    ret

exec:
    li 7 r0
    int 0x40
    ret

dup:
    li 10 r0
    int 0x40
    ret

sleep:
    li 13 r0
    int 0x40
    ret

open:
    li 15 r0
    int 0x40
    ret

write:
    li 16 r0
    int 0x40
    ret

mknod:
    li 17 r0
    int 0x40
    ret

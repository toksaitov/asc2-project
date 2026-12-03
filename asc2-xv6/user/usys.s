# The first instructions of a program and its system calls.
#
# `exec` starts a program at `_start` with `argc` at the stack pointer and
# `argv` above it, which is where `main` looks for its arguments, so
# `_start` calls `main` with the stack as it found it. A `main` that
# returns ends the process.
#
# A system call is `int 0x40` with the number of the call in `r0`
# (syscall.h). The kernel takes the arguments from the stack, where the
# caller of these functions has pushed them, and leaves the result in `r0`.
# The x86 had one macro for all of them; the assembler has no macros, and
# `user.mk` checks the numbers here against syscall.h.

.global _start
.global fork
.global exit
.global wait
.global pipe
.global read
.global write
.global close
.global kill
.global exec
.global open
.global mknod
.global unlink
.global fstat
.global link
.global mkdir
.global chdir
.global dup
.global getpid
.global sbrk
.global sleep
.global uptime

.section .text
_start:
    call main
    call exit

fork:
    li 1 r0
    int 0x40
    ret

exit:
    li 2 r0
    int 0x40
    ret

wait:
    li 3 r0
    int 0x40
    ret

pipe:
    li 4 r0
    int 0x40
    ret

read:
    li 5 r0
    int 0x40
    ret

write:
    li 16 r0
    int 0x40
    ret

close:
    li 21 r0
    int 0x40
    ret

kill:
    li 6 r0
    int 0x40
    ret

exec:
    li 7 r0
    int 0x40
    ret

open:
    li 15 r0
    int 0x40
    ret

mknod:
    li 17 r0
    int 0x40
    ret

unlink:
    li 18 r0
    int 0x40
    ret

fstat:
    li 8 r0
    int 0x40
    ret

link:
    li 19 r0
    int 0x40
    ret

mkdir:
    li 20 r0
    int 0x40
    ret

chdir:
    li 9 r0
    int 0x40
    ret

dup:
    li 10 r0
    int 0x40
    ret

getpid:
    li 11 r0
    int 0x40
    ret

sbrk:
    li 12 r0
    int 0x40
    ret

sleep:
    li 13 r0
    int 0x40
    ret

uptime:
    li 14 r0
    int 0x40
    ret

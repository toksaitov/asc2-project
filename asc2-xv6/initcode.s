# Initial process execs /init.
# This code runs in user space.
#
# `userinit` copies these instructions into the first page of the first
# process, so they must work at any address. A jump is a distance, but the
# address of a string is not. `call` leaves the address of what follows it
# in `lr`, and what follows it here is the string.

.global initcode
.global initcodeend

.section .text

# exec(init, argv)
initcode:
    call _exec
    .asciz "/init"
    .align 4
_exec:
    # char *argv[] = { init, 0 }, built on the stack
    push 0x0
    push lr
    mov sp r1

    # A system call: the number in `r0`, the arguments on the stack with
    # the first one on the top, and `int 0x40` (T_SYSCALL)
    push r1
    push lr
    li 7 r0
    int 0x40

# for(;;) exit();
_exit:
    li 2 r0
    int 0x40
    jmp _exit
initcodeend:

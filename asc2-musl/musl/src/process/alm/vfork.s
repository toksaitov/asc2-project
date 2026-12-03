# vfork(): clone(CLONE_VM | CLONE_VFORK | SIGCHLD, 0), the system call 220.
# The child runs on the parent's stack while the parent waits, so the child
# must find the stack as the parent left it: the caller's r7 waits in r3,
# which a function may change, not on the stack. A child exists only if the
# call succeeded; the error path, the parent's alone, may use the stack.

.section .text

.global vfork
.type vfork,%function
.hidden __syscall_ret
vfork:
    mov r7 r3
    li 0x4111 r0
    li 0x0 r1
    li 0xdc r7
    int 0x80
    mov r3 r7
    cmp -0xfff r0
    jae _error
    ret

# __syscall_ret(r) sets errno from the result -4095 to -1 and returns -1.
_error:
    push lr
    push r0
    call __syscall_ret
    add 0x4 sp
    pop lr
    ret

# __syscall_cp_asm(cancel, nr, u, v, w, x, y, z): a system call that a
# thread can be cancelled in. If the thread is cancelled before the `int`
# completes, the signal handler of pthread_cancel.c finds `ip` between
# __cp_begin and __cp_end and sends the thread to __cp_cancel instead, which
# jumps to __cancel with the stack as it was at the call.

.section .text

.global __cp_begin
.hidden __cp_begin
.global __cp_end
.hidden __cp_end
.global __cp_cancel
.hidden __cp_cancel
.hidden __cancel
.global __syscall_cp_asm
.hidden __syscall_cp_asm
.type __syscall_cp_asm,%function
__syscall_cp_asm:
    push r4
    push r5
    push r7

# The arguments are now 12 bytes up: cancel at 0xc(sp), nr at 0x10(sp), the
# six of the call from 0x14(sp).
__cp_begin:
    lr 0xc(sp) r0
    lr 0x0(r0) r0
    cmp 0x0 r0
    jne __cp_cancel
    lr 0x10(sp) r7
    lr 0x14(sp) r0
    lr 0x18(sp) r1
    lr 0x1c(sp) r2
    lr 0x20(sp) r3
    lr 0x24(sp) r4
    lr 0x28(sp) r5
    int 0x80
__cp_end:
    pop r7
    pop r5
    pop r4
    ret

__cp_cancel:
    pop r7
    pop r5
    pop r4
    jmp __cancel

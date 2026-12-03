# The kernel and the program of traps.c, for the trap sessions of
# session.sh.
#
# `handle_int` and `ret_from_trap` are those of Linux's
# `arch/alm/kernel/entry.S`, with the offsets of `struct pt_regs` written
# out: SAVE_ALL builds the frame of 64 bytes below the kernel's sp, and
# RESTORE_ALL takes it off again up to `iret`. This kernel has no task, so
# the exit leaves out the array of the task, and the entry clears T in
# `cr0` and leaves its other bits as they are.
#
# The program runs in user mode at the physical address of its code, below
# the kernel's window, with paging off. Its stack pointer, 0x20000, is far
# from the kernel's, and every register that it sets has a value of its
# own, so a register that GDB takes from the wrong slot shows.

.global enter_user
.global kernel_return
.global handle_int
.global ret_from_trap

.section .text

# int enter_user(void)
#
# Goes to user mode at `user_code` and returns the value of the system call
# that the code makes, when `do_int` sends the call back to
# `kernel_return`.
enter_user:
    push lr
    push fp
    push r7
    push r6
    push r5
    push r4

    # The vector of `int`, entry 6 of the table at physical address 0
    li handle_int r0
    li 0x80000018 r1
    sr r0 0(r1)

    # iret continues at the code in user mode, interrupts off
    li user_code - 0x80000000 r0
    mov r0 cr1
    li 0x20 r0
    mov r0 cr4
    li 0x20000 r0
    mov r0 cr6
    iret

kernel_return:
    pop r4
    pop r5
    pop r6
    pop r7
    pop fp
    pop lr
    ret

# The program: the system call r1 + r2
user_code:
    li 0x10101010 r0
    li 0x11111111 r1
    li 0x22222222 r2
    li 0x30303030 r3
    li 0x40404040 r4
    li 0x50505050 r5
    li 0x60606060 r6
    li 0x70707070 r7
    li 0x0 fp
    li 0x0cccccc0 lr
    int 0x80
_user_end:
    jmp _user_end

# `int`: a system call
handle_int:
    sub 0x40 sp
    sr r0 0x0(sp)
    sr r0 0x3c(sp)
    sr r1 0x4(sp)
    sr r2 0x8(sp)
    sr r3 0xc(sp)
    sr r4 0x10(sp)
    sr r5 0x14(sp)
    sr r6 0x18(sp)
    sr r7 0x1c(sp)
    sr fp 0x20(sp)
    sr lr 0x28(sp)
    mov cr6 r0
    sr r0 0x24(sp)
    mov cr1 r0
    sr r0 0x2c(sp)
    mov cr4 r0
    sr r0 0x30(sp)
    mov cr5 r0
    sr r0 0x34(sp)
    mov cr2 r0
    sr r0 0x38(sp)
    mov cr0 r0
    and -0x9 r0
    mov r0 cr0

    # do_int(the frame)
    push sp
    li do_int r0
    call r0
    add 0x4 sp
    jmp ret_from_trap

ret_from_trap:
    mov cr0 r0
    or 0x8 r0
    mov r0 cr0
    lr 0x2c(sp) r0
    mov r0 cr1
    lr 0x30(sp) r0
    mov r0 cr4
    test 0x20 r0
    je _restore_registers
    lr 0x24(sp) r0
    mov r0 cr6
_restore_registers:
    lr 0x0(sp) r0
    lr 0x4(sp) r1
    lr 0x8(sp) r2
    lr 0xc(sp) r3
    lr 0x10(sp) r4
    lr 0x14(sp) r5
    lr 0x18(sp) r6
    lr 0x1c(sp) r7
    lr 0x20(sp) fp
    lr 0x28(sp) lr
    add 0x40 sp
    iret

# The way into the kernel and back.
#
# Every entry of the interrupt vector table names `alltraps`: an exception,
# a device interrupt and `int` all arrive here, and the cause tells them
# apart. The chip has written nothing to memory. It has left the trap record
# in control registers: the address to continue at in `cr1`, the fault
# address in `cr2`, the flags in `cr4` and the cause in `cr5`. It runs in
# kernel mode with interrupts off, so `sp` is the kernel's stack pointer,
# which the last return to user mode left at the top of the kernel stack of
# the process. The stack pointer of the user program waits in `cr6`.

.global alltraps
.global trapret
.global forkstart

.section .text
alltraps:
    # Build trap frame: struct trapframe of alm.h, its last field first
    push lr
    push fp
    push r7
    push r6
    push r5
    push r4
    push r3
    push r2
    push r1
    push r0
    mov cr1 r0
    push r0
    mov cr4 r0
    push r0
    mov cr5 r0
    push r0
    mov cr2 r0
    push r0
    mov cr6 r0
    push r0

    # While CR0_T (0x8) is set, an exception stops the chip with a double
    # fault, because it would overwrite a record that nobody has saved. The
    # record is on the stack now.
    mov cr0 r0
    and -0x9 r0
    mov r0 cr0

    # The frames of the kernel end here, whatever the program had in `fp`
    li 0x0 fp

    # Call trap(tf), where tf=sp
    push sp
    call trap
    add 0x4 sp

    # Return falls through to trapret...
trapret:
    # The record goes back into the control registers. Nothing may take
    # their place on the way: no interrupt, and CR0_T set again.
    cli
    mov cr0 r0
    or 0x8 r0
    mov r0 cr0

    pop r0
    mov r0 cr6
    # The fault address and the cause are not put back
    add 0x8 sp
    pop r0
    mov r0 cr4
    pop r0
    mov r0 cr1
    pop r0
    pop r1
    pop r2
    pop r3
    pop r4
    pop r5
    pop r6
    pop r7
    pop fp
    pop lr

    # Continue at `cr1` with the flags of `cr4`: in user mode, if FL_U is
    # among them, and then on the user stack pointer
    iret

# A new process starts here: `allocproc` puts this address into the context
# that the first `swtch` to the process loads. `call` leaves its return
# address in `lr` and not on the stack, so `forkret` cannot be made to
# return to `trapret` by a word on the stack, as it is on the x86. The
# stack pointer is at the trap frame that `allocproc` left room for.
forkstart:
    call forkret
    jmp trapret

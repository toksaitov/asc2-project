# The start of the test of the drivers, the way in and out of a device
# interrupt, and the instructions that C cannot write. The CPU starts here
# after a reset, so the linker gets this file first.

.global _start
.global inb
.global outb
.global standin_irq_save
.global standin_irq_restore
.global standin_cli
.global standin_sti
.global standin_wait

.section .text
_start:
    li 0x80030000 sp

    # The variables without a value are zeros in C
    li _edata r0
    li _end r1
    li 0x0 r2
_zero_next:
    cmp r1 r0
    jae _zero_end
    srb r2 0(r0)
    add 0x1 r0
    jmp _zero_next
_zero_end:

    # The vectors 8 to 15, of the eight lines of the interrupt controller, in
    # the table at the physical address 0
    li irq_entry r0
    li 0x80000020 r1
    li 0x8 r2
_vector_next:
    sr r0 0(r1)
    add 0x4 r1
    sub 0x1 r2
    cmp 0x0 r2
    jne _vector_next

    # `main` returns the number of the checks that have failed
    call main
    cmp 0x0 r0
    jne _park
    li 0x600d r0
_park:
    cli
    hlt

# A device interrupt: standin_irq(the cause register), with the registers of
# the interrupted code kept around the call. An exception in a handler is a
# double fault, which the runner reports.
irq_entry:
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
    mov cr5 r0
    push r0
    call standin_irq
    add 0x4 sp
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
    iret

# u8 inb(unsigned long port)
inb:
    lr 0(sp) r1
    inb r1 r0
    ret

# void outb(u8 value, unsigned long port)
outb:
    lr 0(sp) r0
    lr 4(sp) r1
    outb r0 r1
    ret

# unsigned long standin_irq_save(void): the flags, and no interrupts after it
standin_irq_save:
    mov flags r0
    cli
    ret

# void standin_irq_restore(unsigned long flags): interrupts again, if the
# flags had them allowed
standin_irq_restore:
    lr 0(sp) r0
    test 0x10 r0
    je _restore_end
    sti
_restore_end:
    ret

standin_cli:
    cli
    ret

standin_sti:
    sti
    ret

# void standin_wait(void): halts until the next interrupt
standin_wait:
    sti
    hlt
    ret

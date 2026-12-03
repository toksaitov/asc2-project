# Routines to let C code use special Alm instructions: the IO ports of the
# chip, the flags, the control registers and `hlt`. alm.h declares them.
#
# The caller has pushed the arguments, the first one on the top of the
# stack, and a function may change `r0`-`r3`.

.global inb
.global outb
.global readflags
.global cli
.global sti
.global idle
.global idlehlt
.global rcr0
.global lcr0
.global lcr3
.global halt

.section .text

# uchar inb(ushort port)
inb:
    lr 0(sp) r1
    inb r1 r0
    ret

# void outb(ushort port, uchar data)
outb:
    lr 0(sp) r1
    lr 4(sp) r0
    outb r0 r1
    ret

# uint readflags(void)
readflags:
    mov flags r0
    ret

# void cli(void)
cli:
    cli
    ret

# void sti(void)
sti:
    sti
    ret

# void idle(void)
#
# Stops the chip until the next interrupt. The caller has interrupts off
# and has found nothing to do. `sti` lets in an interrupt that has waited:
# the chip takes it before the `hlt` and then, back from the handler, would
# sleep on news that it already has. So `trap` moves a return to `idlehlt`
# on to the instruction after it. Interrupts are off again at the return.
idle:
    sti
idlehlt:
    hlt
    cli
    ret

# uint rcr0(void)
rcr0:
    mov cr0 r0
    ret

# void lcr0(uint val)
lcr0:
    lr 0(sp) r0
    mov r0 cr0
    ret

# void lcr3(uint val)
#
# Names the page directory by its physical address. The chip forgets every
# translation that it remembers, so the call is also the way to make a
# change of a page table entry visible.
lcr3:
    lr 0(sp) r0
    mov r0 cr3
    ret

# void halt(uint code)
#
# Stops the machine for good: no interrupt wakes a chip that has halted
# with interrupts off. The code stays in `r0` for whoever looks at it.
halt:
    lr 0(sp) r0
    cli
_halt_again:
    hlt
    jmp _halt_again

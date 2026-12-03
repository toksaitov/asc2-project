# The loader of the test, the code that the test runs in user mode, and the
# instructions that C has no words for.
#
# The CPU starts here after a reset, so the linker gets this file first, and
# the first label here is `_start`. The build of the test renames the
# `_start` of head.S to `kernel_start`. The loader gives head.S what the
# loader of the kernel gives it: the amount of RAM in `r0`, the physical
# address of the command line in `r1`, and a jump to the physical address of
# its first instruction, with paging off. The kernel of the test is linked
# for the window, 0x80000000 above, as the kernel with the MMU is.

.global _start
.global user_read
.global user_write
.global user_jump
.global user_stack
.global read_cr0
.global read_cr3
.global write_cr3
.global read_flags
.global local_irq_enable
.global local_irq_disable
.global halt

.section .data
_cmdline:
    .asciz "console=test"

.section .text
_start:
    li 0x800000 r0
    li 0x80000000 r3
    li _cmdline r1
    sub r3 r1
    li kernel_start r2
    sub r3 r2
    mov r2 ip

# The code of user mode. It is read at the address where the test has
# mapped its page, so every jump of it is relative. It ends with `int 0x81`
# and its result in `r0`.

    .align 4096
user_read:
    lr 0(r1) r0
    int 0x81

user_write:
    sr r2 0(r1)
    li 0x0 r0
    int 0x81

user_jump:
    mov r1 ip

user_stack:
    push r2
    pop r0
    int 0x81

    .align 4096

# unsigned long read_cr0(void)
read_cr0:
    mov cr0 r0
    ret

# unsigned long read_cr3(void)
read_cr3:
    mov cr3 r0
    ret

# void write_cr3(unsigned long value)
write_cr3:
    lr 0(sp) r0
    mov r0 cr3
    ret

# unsigned long read_flags(void)
read_flags:
    mov flags r0
    ret

# void local_irq_enable(void)
local_irq_enable:
    sti
    ret

# void local_irq_disable(void)
local_irq_disable:
    cli
    ret

# void halt(unsigned code)
#
# Stops the machine with the code in `r0`, where the runner of the test
# reads it: 0x600d if the test has passed.
halt:
    lr 0(sp) r0
    cli
_halt_again:
    hlt
    jmp _halt_again

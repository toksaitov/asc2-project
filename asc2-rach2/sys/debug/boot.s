# The first instruction of a kernel with the debug server. The CPU starts at
# the first word of the boot ROM, but the server writes its breakpoints into
# the kernel's code, so `sys/debug/kernel.ld` puts the code in RAM and only
# this jump in the ROM.

.global _boot

.section .text
_boot:
    li _start r0
    jmp r0

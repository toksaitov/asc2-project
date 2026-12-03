# The loader of the test: gives head.S what the loader of the kernel gives
# it, the amount of RAM in `r0` and the address of the command line in `r1`,
# and jumps to its first instruction. The CPU starts here after a reset, so
# the linker gets this file first, and the first label here is `_start`. The
# build of the test renames the `_start` of head.S to `kernel_start`.
#
# The command line is longer than the kernel of the test has room for, and
# the loader leaves it in `loader_line` of harness.c, a variable without a
# value: head.S must copy the line before it clears such variables, and must
# cut it.

.global _start

.section .data
_cmdline:
    .asciz "console=test and more"

.section .text
_start:
    li _cmdline r2
    li loader_line r1
_copy_next:
    lrbu 0(r2) r3
    srb r3 0(r1)
    add 0x1 r2
    add 0x1 r1
    cmp 0x0 r3
    jne _copy_next

    li 0x30000 r0
    li loader_line r1
    jmp kernel_start

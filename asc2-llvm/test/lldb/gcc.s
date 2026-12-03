# Functions that build their frames as GCC does, for the LLDB session of
# session.sh that unwinds frames of GCC with no call frame information
# (asc2-gcc/gcc/config/alm/alm.cc): `push lr`, `push fp`, `mov sp fp`, a
# push of each register that the function keeps, the first at -0x4(fp),
# the room for the locals, and at the end a load of each register from
# its slot, `mov fp sp`, `pop fp`, `pop lr` and `ret`. LLDB finds the
# registers that a caller kept in these slots by the plan that the
# assembly profiler makes from the code.
#
# int main(void) fills r4-r7 with 0x40404040-0x70707070, calls keep, and
# returns 0 when keep returns 0x0d0d0d0e and r4-r7 hold their values.
#
# int keep(void) pushes r4 and r5, fills them with 0x04040404 and
# 0x05050505, and returns leaf(r4) + r5.

    .section .text
    .globl main
    .type main, @function
main:
    push lr
    push fp
    mov sp fp
    push r4
    push r5
    push r6
    push r7
    li 0x40404040 r4
    li 0x50505050 r5
    li 0x60606060 r6
    li 0x70707070 r7
    call keep
    li 0x1 r1
    li 0x0d0d0d0e r2
    cmp r2 r0
    jne _main_end
    li 0x40404040 r2
    cmp r2 r4
    jne _main_end
    li 0x50505050 r2
    cmp r2 r5
    jne _main_end
    li 0x60606060 r2
    cmp r2 r6
    jne _main_end
    li 0x70707070 r2
    cmp r2 r7
    jne _main_end
    li 0x0 r1
_main_end:
    mov r1 r0
    lr -0x4(fp) r4
    lr -0x8(fp) r5
    lr -0xc(fp) r6
    lr -0x10(fp) r7
    mov fp sp
    pop fp
    pop lr
    ret
    .size main, . - main

    .globl keep
    .type keep, @function
keep:
    push lr
    push fp
    mov sp fp
    push r4
    push r5
    add -0x4 sp
    li 0x04040404 r4
    li 0x05050505 r5
    sr r4 0x0(sp)
    call leaf
    add r5 r0
    lr -0x4(fp) r4
    lr -0x8(fp) r5
    mov fp sp
    pop fp
    pop lr
    ret
    .size keep, . - keep

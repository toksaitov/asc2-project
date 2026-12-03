# The functions of assembly of frames.c, for the sessions of session.sh.
#
# `seed_registers` and `gcc_frame` build their frames as GCC does
# (asc2-gcc/gcc/config/alm/alm.cc): `push lr`, `push fp`, `mov sp fp`, a
# push of each register that the function keeps, the first at -0x4(fp), and
# then the room for the locals. Each fills r4-r7 with values of its own
# before its call, so in a backtrace from `weigh` the frame of `gcc_frame`
# has its values in the registers, and the frames of `seed_registers` and
# `main` have theirs in the slots that the callee pushed. The call frame
# information below gives the same places, so that session.sh can compare
# the prologue analyser with it at every instruction.
#
# `keep_registers` starts and ends as `keep_registers` of Rach2's
# `tests/work_asm.s`: it pushes lr, fp and r7-r4 and never sets fp. It has
# no call frame information.

.global seed_registers
.global gcc_frame
.global keep_registers

.cfi_sections .debug_frame

.section .text

# int seed_registers(void)
#
# Returns gcc_frame(), with 0x40404040-0x70707070 in r4-r7. The frame is
# larger than 32 KB, so its size goes through r0, as GCC does it.
seed_registers:
    .cfi_startproc
    push lr
    .cfi_def_cfa_offset 4
    .cfi_offset lr, -4
    push fp
    .cfi_def_cfa_offset 8
    .cfi_offset fp, -8
    mov sp fp
    .cfi_def_cfa fp, 8
    push r4
    .cfi_offset r4, -12
    push r5
    .cfi_offset r5, -16
    push r6
    .cfi_offset r6, -20
    push r7
    .cfi_offset r7, -24
    li -0x8010 r0
    add r0 sp

    li 0x40404040 r4
    li 0x50505050 r5
    li 0x60606060 r6
    li 0x70707070 r7
    call gcc_frame

    lr -0x4(fp) r4
    lr -0x8(fp) r5
    lr -0xc(fp) r6
    lr -0x10(fp) r7
    mov fp sp
    .cfi_def_cfa sp, 8
    pop fp
    .cfi_def_cfa_offset 4
    pop lr
    .cfi_def_cfa_offset 0
    ret
    .cfi_endproc

# int gcc_frame(void)
#
# Returns weigh(4, 5, 6), with 0x04040404-0x07070707 in r4-r7.
gcc_frame:
    .cfi_startproc
    push lr
    .cfi_def_cfa_offset 4
    .cfi_offset lr, -4
    push fp
    .cfi_def_cfa_offset 8
    .cfi_offset fp, -8
    mov sp fp
    .cfi_def_cfa fp, 8
    push r4
    .cfi_offset r4, -12
    push r5
    .cfi_offset r5, -16
    push r6
    .cfi_offset r6, -20
    push r7
    .cfi_offset r7, -24
    add -0x8 sp

    li 0x04040404 r4
    li 0x05050505 r5
    li 0x06060606 r6
    li 0x07070707 r7
    li 0x6 r0
    push r0
    li 0x5 r0
    push r0
    li 0x4 r0
    push r0
    call weigh
    add 0xc sp

    lr -0x4(fp) r4
    lr -0x8(fp) r5
    lr -0xc(fp) r6
    lr -0x10(fp) r7
    mov fp sp
    .cfi_def_cfa sp, 8
    pop fp
    .cfi_def_cfa_offset 4
    pop lr
    .cfi_def_cfa_offset 0
    ret
    .cfi_endproc

# int keep_registers(int x)
#
# Returns x + 1, with 0x44444444-0x77777777 in r4-r7 on the way.
keep_registers:
    push lr
    push fp
    push r7
    push r6
    push r5
    push r4
    sub 0x10 sp

    # x, above the room and the six saved registers
    lr 0x28(sp) r0
    li 0x44444444 r4
    li 0x55555555 r5
    li 0x66666666 r6
    li 0x77777777 r7
    add 0x1 r0

    add 0x10 sp
    pop r4
    pop r5
    pop r6
    pop r7
    pop fp
    pop lr
    ret

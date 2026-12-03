# The last instructions before a stop: the program of `make check` for the
# options `-l` and `-y`.
#
# The runner remembers the addresses of the last 4096 instructions that have
# retired, and `-l` writes them into a file at the end of the run, each with
# its symbol from the map of `-y`. They tell how a program came to the place
# where it stopped, which the trap record alone does not: the record names
# one instruction, and not the calls that led to it.
#
# The program first turns in the loop of `spin` for more than 6000
# instructions, more than the runner remembers, so that the oldest of them
# are forgotten. Then it calls `fall`, which runs a word that is no
# instruction. The handler of that exception runs such a word too, with the
# trap record not saved, and the CPU stops with a double fault. The last
# lines of the file must be those of `last.expect`: the end of the loop, the
# return to `main`, the call, and the way through `fall` and the handler.
# `last.map` holds the symbols as `llvm-nm -n` prints them for a linked
# program, with two lines that name no place in the program and must be left
# out. A program that reaches a `hlt` has failed.

.section .text
main:
    li 0x80020000 sp

    li 0x80000000 r0
    li on_invalid r1
    sr r1 0(r0)

    call spin
    call fall

    li 0x1 r0
    hlt

spin:
    li 0x800 r4
_spin_next:
    sub 0x1 r4
    cmp 0x0 r4
    jne _spin_next
    ret

fall:
    li 0x1 r5
    .long 0xffffffff

    li 0x2 r0
    hlt

on_invalid:
    li 0x2 r5
    .long 0xffffffff

    li 0x3 r0
    hlt

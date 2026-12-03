# The first instructions of a program of the inference suite: those of
# `../c/start.s`, with the instruction cache on, and `measure`, which runs
# a job between two marks on the console and leaves `measure_return`, the
# address that the job returns to, for the suite to count up to.
#
# The suite counts what the layers cost with the cache on (the C bit of
# `cr0`, 0x10), so that a loop of the layers is fetched over the bus once
# and the requests that are left are those of the data. The rest is as in
# `../c/start.s`: a stack, zeros in the variables that have no starting
# value, `main`, and 0x600d in `r0` when `main` returns 0.

.global _start
.global measure
.global measure_return

.section .text
_start:
    li 0x80030000 sp

    # Clear the F bit (0x4), so that consecutive fetches ask for "the next
    # word", and set the C bit (0x10), which turns the cache on
    mov cr0 r0
    and -5 r0
    or 0x10 r0
    mov r0 cr0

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

    call main
    cmp 0x0 r0
    jne _park
    li 0x600d r0
_park:
    hlt

# void measure(void (*job)(void))
#
# Calls the job between two marks on the console, '[' and ']', each stored
# by `_mark`. The suite counts the job alone: from the first fetch of the
# job's first instruction to its `ret`, which returns to `measure_return`.
# The count takes in the frame of `lr` and `fp` that every C function makes
# and takes down, and nothing of `measure`. Just before the call, `measure`
# empties the instruction cache by writing `cr0` back unchanged, as any
# write to a control register does, so that the job starts with the cache
# empty whatever ran before it. The marks only frame the run on the
# console.
measure:
    push lr
    push r4
    lr 8(sp) r4
    li 0x5b r0
    call _mark
    mov cr0 r2
    mov r2 cr0
    call r4
measure_return:
    li 0x5d r0
    call _mark
    pop r4
    pop lr
    ret

# Stores the byte in r0 in the console's data register once the console
# can take it.
_mark:
    li 0x80ff0000 r1
_mark_wait:
    lr 0x10(r1) r2
    test 0x2 r2
    je _mark_wait
    sr r0 0x14(r1)
    ret

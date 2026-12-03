/*
    `__builtin_longjmp` out of a function that saves `r4`-`r7`, for the
    check of the call frame information by unwind.py.

    The longjmp loads `fp`, the address to resume at and `sp` from the
    buffer. From its first load the CFA of `jump` is reached from a copy of
    its own `fp`, and once `sp` is the target's, its frame lies below `sp`
    and the registers of its caller are undefined. unwind.py checks each of
    these rows against the trace and, when the jump lands in `land`, takes
    the frames of `relay` and `jump` off its stack.

    `jump` also returns, when `go` is 0. The jump is the likely way, so clang
    puts its block before that of the return, and the rules of the return,
    which `.cfi_restore_state` brings back after the jump, are checked as
    well.

    `recurse` jumps from one of its activations to an older one, whose
    setjmp is in the same function: the two share an FDE, and unwind.py
    tells them apart by their CFA.

    `main` returns 0 when every check has passed, or the number of the check
    that has failed.
*/

#include "out.h"

/* Jumps to the setjmp of `buf` when `go` is not 0, and returns 1 when it is */
__attribute__((noinline)) int jump(void **buf, int go)
{
    __asm__ volatile(
        "li 0x14 r4\n\t"
        "li 0x15 r5\n\t"
        "li 0x16 r6\n\t"
        "li 0x17 r7"
        : : : "r4", "r5", "r6", "r7");
    if (__builtin_expect(go, 1))
        __builtin_longjmp(buf, 1);
    return 1;
}

__attribute__((noinline)) int relay(void **buf)
{
    return jump(buf, 1) + 1;
}

/* Returns the second result of the setjmp */
__attribute__((noinline)) int land(void)
{
    void *buf[5] = {0};
    volatile int result = __builtin_setjmp(buf);

    if (result == 0)
        relay(buf);
    return result;
}

/*
    Calls itself down to depth 0, whose longjmp goes back to the setjmp of
    the activation of depth 2, past that of depth 1. Returns 2 at depth 2
    and one more at each depth above it.
*/
__attribute__((noinline)) int recurse(void **buf, int depth)
{
    void *own[5] = {0};

    if (depth == 2) {
        if (__builtin_setjmp(own))
            return 2;
        buf = own;
    }
    if (depth == 0)
        __builtin_longjmp(buf, 1);
    return recurse(buf, depth - 1) + 1;
}

/*
    Stores `sp` in the word below it and loads it back with `lr`: an
    ordinary reload of `sp`, which leaves it at the CFA, as an epilogue may.
    The function is naked and has no frame, so its rules are those of the
    entry: the CFA is `sp`, and every register keeps its value. unwind.py
    accepts an undefined rule only at the jump of a longjmp, not after this
    load.
*/
__attribute__((naked, noinline)) void reload(void)
{
    __asm__ volatile(
        "sr sp -4(sp)\n\t"
        "lr -4(sp) sp\n\t"
        "ret");
}

int main(void)
{
    int returned = jump(0, 0);
    int landed = land() + land();
    int deep = recurse(0, 3);

    reload();

    show("returned", returned);
    show("landed", landed);
    show("deep", deep);
    if (returned != 1)
        return 1;
    if (landed != 2)
        return 2;
    if (deep != 3)
        return 3;
    return 0;
}

/*
    Registers a function keeps for its caller, each with its own value, for
    the check of the call frame information by unwind.py.

    unwind.py compares the value a rule gives a register with the value the
    register had at the function's entry. Where the caller's registers hold
    equal values, as the zeros of the start file, a rule that names the slot
    of another register gives the right value and passes. `main` therefore
    loads `r4`-`r7` with distinct values and calls `clobber` with them still
    there, in one block of assembly; `clobber` overwrites all four, so its
    prologue saves them and its epilogue restores them.

    `main` returns 0 when every check has passed, or the number of the check
    that has failed.
*/

#include "out.h"

int count;

void clobber(void)
{
    __asm__ volatile(
        "li 0x14 r4\n\t"
        "li 0x15 r5\n\t"
        "li 0x16 r6\n\t"
        "li 0x17 r7"
        : : : "r4", "r5", "r6", "r7");
    count = count * 3 + 1;
}

int main(void)
{
    __asm__ volatile(
        "li 0x4444 r4\n\t"
        "li 0x5555 r5\n\t"
        "li 0x6666 r6\n\t"
        "li 0x7777 r7\n\t"
        "call clobber\n\t"
        "call clobber"
        : : : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "lr", "memory");
    show("count", count);
    if (count != 4)
        return 1;
    return 0;
}

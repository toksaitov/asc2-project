/*
 * longcall.c: a call from the middle of a function of more than 256 KB
 * reaches its callee. Reduced from csmith's seed 3120, whose `main` is
 * 297 KB at -O0: ld.lld places a thunk only at either end of a section, so
 * a call more than 128 KB from both ends of its function reached none, and
 * the link failed. clang now calls through a register in a function longer
 * than 120 KB (AlmLongCalls.cpp). The code on each side of the call is
 * inline assembly of one `nop` a line, which clang counts, and which builds
 * in a moment where as many C statements take an hour at -O2.
 */

#include <stdio.h>

static volatile int sink;

// 36864 lines of `nop`, 144 KB of code, more than a call reaches.
#define NOP1 "nop\n\t"
#define NOP4 NOP1 NOP1 NOP1 NOP1
#define NOP16 NOP4 NOP4 NOP4 NOP4
#define NOP64 NOP16 NOP16 NOP16 NOP16
#define NOP256 NOP64 NOP64 NOP64 NOP64
#define NOP1K NOP256 NOP256 NOP256 NOP256
#define NOP4K NOP1K NOP1K NOP1K NOP1K
#define FAR \
    __asm__ volatile(NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K)

__attribute__((noinline)) static int twice(int x)
{
    return 2 * x;
}

int main(void)
{
    int r;

    sink = 1;
    FAR;
    r = twice(sink);
    FAR;
    printf("%d %d\n", r, sink);
    return 0;
}

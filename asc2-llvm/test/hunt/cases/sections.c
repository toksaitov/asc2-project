/*
 * sections.c: a call reaches its callee across an object whose code is more
 * than 256 KB. Reduced from csmith's seed 24286, whose `.text` is 481 KB at
 * -O0. ld.lld places a thunk only at either end of an input section, and
 * `main` lies more than 128 KB from both ends of `.text`, so its calls
 * reached none, and the link failed. The driver now puts each function in a
 * section of its own (`-ffunction-sections`, Alm.cpp of the driver), and the
 * ends of `main`'s section give the linker a place for a thunk near `main`.
 * `before` and `after` are each 144 KB of `nop` lines of inline assembly, as
 * in longcall.c, more than a call reaches.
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

// clang puts a static function after the first that calls it; these are
// global, and lie in the object in this order: `twice`, `before`, `main`
// and `after`, so `main` is 144 KB from `twice` and from either end.
__attribute__((noinline)) int twice(int x)
{
    return 2 * x;
}

__attribute__((noinline)) void before(void)
{
    FAR;
    sink++;
}

void after(void);

int main(void)
{
    int r;

    sink = 1;
    before();
    after();
    r = twice(sink);
    printf("%d %d\n", r, sink);
    return 0;
}

__attribute__((noinline)) void after(void)
{
    FAR;
    sink++;
}

/*
 * align.c: a local that needs 8 bytes of alignment is at a multiple of 8,
 * however the caller leaves the stack, and `alloca` and `aligned` with no
 * number keep the 4 bytes they promise. Reduced from alloca-1.c of the gcc
 * torture suite, which clang built to say so at -O2 while the frame was
 * aligned to 4 bytes only, and `aligned` with no number meant 16 bytes.
 */

#include <stdio.h>

struct dummy { int x __attribute__((aligned)); };

// A volatile pointer keeps the compiler from assuming the alignment.
static void * volatile sink;

static unsigned low_bits(void *p, unsigned align)
{
    sink = p;
    return (unsigned)sink & (align - 1);
}

// The sum of the low bits of the addresses of a `long long`, a struct
// aligned with `aligned` and 32 bytes of `alloca`, as known at run time and
// as the compiler knows them.
__attribute__((noinline)) static unsigned locals(int n)
{
    long long x = n;
    struct dummy d = { n };
    char *p = __builtin_alloca(32);

    p[0] = n;
    return low_bits(&x, 8) + low_bits(&d, __alignof__(struct dummy)) +
           low_bits(p, __alignof__(struct dummy)) +
           ((unsigned)&x & 7) +
           (unsigned)(x - n) + (unsigned)(d.x - n) + (unsigned)(p[0] - n);
}

// The caller moves the stack by N bytes, which the compiler rounds to 4
__attribute__((noinline)) static unsigned shifted(int n)
{
    char *q = __builtin_alloca(n);

    q[0] = 0;
    return locals(n + q[0]);
}

int main(void)
{
    printf("%u %u %u\n", locals(1), shifted(4), shifted(8));
    return 0;
}

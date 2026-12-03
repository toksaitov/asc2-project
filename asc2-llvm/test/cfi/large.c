/*
    A frame larger than a displacement of 16 bits reaches, for the check of
    the call frame information by unwind.py.

    `fill` keeps 40000 bytes of locals, so its prologue moves `sp` with a
    loaded constant and reaches its slots through a scratch register. It
    calls itself, so frames of that size nest, and its values live across
    the calls in the registers a function keeps for its caller.

    `main` returns 0 when every check has passed, or the number of the check
    that has failed.
*/

#include "out.h"

#define SIZE 40000

static int sum(const unsigned char *buf, int n)
{
    int total = 0;
    int i;

    for (i = 0; i < n; i += 1000)
        total += buf[i];
    return total;
}

int fill(int depth, int seed)
{
    unsigned char buf[SIZE];
    int a = seed * 3;
    int b = seed + 7;
    int c = depth * 5;
    int i;

    for (i = 0; i < SIZE; i += 1000)
        buf[i] = (unsigned char) (seed + i / 1000);
    buf[SIZE - 1] = (unsigned char) depth;
    if (depth > 0)
        a += fill(depth - 1, seed + 1);
    return a + b + c + sum(buf, SIZE) + buf[SIZE - 1];
}

int main(void)
{
    int result = fill(2, 1);

    show("fill", result);
    if (result != 2643)
        return 1;
    return 0;
}

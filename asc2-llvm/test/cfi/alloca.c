/*
    Frames that `__builtin_alloca` changes while the function runs, for the
    check of the call frame information by unwind.py.

    `walk` takes a block of a size it learns only at run time and calls
    itself with it, so `sp` moves inside the body and the CFA must follow
    `fp`. `aligned` also has a local of 16-byte alignment, which aligns `sp`
    with `and` and keeps a base register for the locals.

    `main` returns 0 when every check has passed, or the number of the check
    that has failed.
*/

#include "out.h"

static int total(const int *values, int n)
{
    int sum = 0;
    int i;

    for (i = 0; i < n; i++)
        sum += values[i];
    return sum;
}

int walk(int depth, int n)
{
    int *values = __builtin_alloca(n * sizeof(int));
    int keep = depth * 11;
    int i;

    for (i = 0; i < n; i++)
        values[i] = depth + i;
    if (depth > 0)
        keep += walk(depth - 1, n + 3);
    return keep + total(values, n);
}

int aligned(int n)
{
    _Alignas(16) int block[4];
    int *values = __builtin_alloca(n * sizeof(int));
    int i;

    for (i = 0; i < 4; i++)
        block[i] = i;
    for (i = 0; i < n; i++)
        values[i] = i * 2;
    if (((unsigned int) block & 15) != 0)
        return -1;
    return total(block, 4) + total(values, n);
}

int main(void)
{
    int a = walk(3, 5);
    int b = aligned(6);

    show("walk", a);
    show("aligned", b);
    if (a != 292)
        return 1;
    if (b != 36)
        return 2;
    return 0;
}

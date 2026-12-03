/*
 * bigbyval.c: a structure of 128 KB passed by value. Reduced from pr23135.c
 * of the gcc torture suite: the caller copied it with a load and a store
 * for each word, and at -O0 the 64K pairs of each copy put the call between
 * two copies out of the reach of a branch and of any thunk of the linker.
 * A structure of 66 bytes, not a multiple of a word, checks the last bytes
 * copied after the loop.
 */

#include <stdio.h>

struct big
{
    int w[32768];
};

struct odd
{
    char c[66];
};

static struct big b;

__attribute__((noinline)) static int sum(struct big v, int n)
{
    int s = 0;
    int i;

    for (i = 0; i < 32768; i += 4096)
        s += v.w[i];
    return s + v.w[32767] + n;
}

__attribute__((noinline)) static int last(int n, struct odd v, int m)
{
    return v.c[0] + v.c[63] + v.c[64] + v.c[65] + n + m;
}

int main(void)
{
    struct odd o;
    int i;

    for (i = 0; i < 32768; i++)
        b.w[i] = i;
    for (i = 0; i < 66; i++)
        o.c[i] = (char)i;
    printf("%d\n", sum(b, 1) + sum(b, 2));
    printf("%d\n", last(100, o, 1000));
    return 0;
}

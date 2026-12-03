/*
 * vector.c: a vector of 4 bytes or 2 halfwords passed by value comes as one
 * word for each element. Reduced from pr60960.c and 20050316-1.c of the gcc
 * torture suite: at -O0 the copy of the argument into a local was given the
 * place of the first word, and the elements were read back from its bytes.
 */

#include <stdio.h>

typedef unsigned char v4qi __attribute__((vector_size(4)));
typedef short v2hi __attribute__((vector_size(4)));

__attribute__((noinline)) static v4qi halve(v4qi v)
{
    return v / 2;
}

__attribute__((noinline)) static int join(v2hi v)
{
    return v[0] << 16 | (v[1] & 0xffff);
}

int main(void)
{
    v4qi x = { 5, 7, 9, 11 };
    v2hi y = { 4, -3 };
    v4qi z = halve(x);

    printf("%d %d %d %d %x\n", z[0], z[1], z[2], z[3], join(y));
    return 0;
}

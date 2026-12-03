/*
    The program of the debug matrix, matrix.sh: three frames with their
    arguments, a global structure and a loop. clang and alm-elf-gcc build
    it with -g at -O2 into a firmware image with the start file of the C
    suite, and clang builds it with musl into a Linux program for
    qemu-alm. In both, `main` returns 0 when the sums are right.
*/

/* A function that the optimizer must keep, so that it has a frame of its
   own and a debugger a place to stop */
#define KEEP __attribute__((noinline))

struct point
{
    int x;
    int y;
};

struct point origin = { 3, -4 };

/* The number of turns of the loop of `main`, which the optimizer cannot
   know */
volatile int turns = 3;

KEEP int inner(int a, int b, int c)
{
    int sum = a + b * 2 + c * 3;

    return sum * 2;
}

KEEP int middle(int a, int b)
{
    int r = inner(a, b, a + b);

    return r + 1;
}

KEEP int outer(int n)
{
    struct point p = { n, n + origin.x };

    return middle(p.x, p.y) - p.x;
}

int main(void)
{
    int i, total = 0;

    for (i = 0; i < turns; i++) {
        total += outer(i + 5);
    }
    return total == 399 ? 0 : 1;
}

/*
    The program of the session of session.sh through unavailable.py, a
    proxy that reports r1 unavailable: `finish` from `widen` reads the low
    word of its result in r0 and cannot read the high word in r1. clang
    builds it with -g at -O2 into a firmware image with the start file of
    the C suite, which parks the CPU when `main` returns 0.
*/

/* A function that the optimizer must keep, so that GDB has a frame to
   finish */
#define KEEP __attribute__((noinline))

/* The high word of the result, which the optimizer cannot know */
volatile int high = 4;

KEEP long long widen(int high, int low)
{
    return (long long) high << 32 | (unsigned int) low;
}

int main(void)
{
    long long wide = widen(high, 3);

    return wide == 0x400000003LL ? 0 : 1;
}

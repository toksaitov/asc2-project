/*
    The integer part of the runtime library, called by the names that the
    code generator uses.

    The program prints its results. `lib.sh` builds it twice: for the
    machine with the functions of `lib/`, and for the computer that runs the
    tests with the operators of C in `integer_host.c`. The two outputs must
    be equal. TinyCC compiles the build for the machine, so the library is
    tested before clang writes any code.
*/

#include "integer.h"
#include "out.h"

/* Each operation runs on every pair of these numbers. A line of the output
   is the sum of the results of one first operand with every second one. */

#define WORD_COUNT 16

static const unsigned int WORDS[WORD_COUNT] = {
    0x00000000, 0x00000001, 0x00000002, 0x00000007,
    0x0000ffff, 0x00010000, 0x7fffffff, 0x80000000,
    0x80000001, 0xffffffff, 0xfffffff9, 0xffff0000,
    0x12345678, 0x9abcdef0, 0x000186a0, 0xdeadbeef
};

#define LONG_COUNT 14

static const unsigned long long LONGS[LONG_COUNT] = {
    0x0000000000000000ULL, 0x0000000000000001ULL,
    0x0000000000000007ULL, 0x00000000ffffffffULL,
    0x0000000100000000ULL, 0x000000037fffffffULL,
    0x7fffffffffffffffULL, 0x8000000000000000ULL,
    0xffffffffffffffffULL, 0xfffffffffffffff9ULL,
    0xffffffff00000000ULL, 0x0123456789abcdefULL,
    0xfedcba9876543210ULL, 0x00000000000186a0ULL
};

#define COUNT_COUNT 10

static const int COUNTS[COUNT_COUNT] = { 0, 1, 4, 16, 31, 32, 33, 48, 60, 63 };

/* Division */

static void test_division(void)
{
    int i;
    int j;

    put_str("32-bit division\n");
    for (i = 0; i < WORD_COUNT; ++i) {
        unsigned int a = WORDS[i];
        unsigned int sums[4] = { 0, 0, 0, 0 };

        for (j = 0; j < WORD_COUNT; ++j) {
            unsigned int b = WORDS[j];
            unsigned int urem;
            int rem;

            sums[0] += __udivsi3(a, b) + j;
            sums[1] += __umodsi3(a, b) + j;
            sums[2] += (unsigned int) __divsi3(a, b) + j;
            sums[3] += (unsigned int) __modsi3(a, b) + j;

            /* the functions that give both results agree with those that give one */
            if (__udivmodsi4(a, b, &urem) != __udivsi3(a, b) || urem != __umodsi3(a, b)) {
                show("__udivmodsi4 differs", b);
            }
            if (__divmodsi4(a, b, &rem) != __divsi3(a, b) || rem != __modsi3(a, b)) {
                show("__divmodsi4 differs", b);
            }
        }

        show("a", a);
        show("  __udivsi3", sums[0]);
        show("  __umodsi3", sums[1]);
        show("  __divsi3", sums[2]);
        show("  __modsi3", sums[3]);
    }
}

static void test_long_division(void)
{
    int i;
    int j;

    put_str("64-bit division\n");
    for (i = 0; i < LONG_COUNT; ++i) {
        unsigned long long a = LONGS[i];
        unsigned long long sums[4] = { 0, 0, 0, 0 };

        for (j = 0; j < LONG_COUNT; ++j) {
            unsigned long long b = LONGS[j];
            unsigned long long urem;
            long long rem;

            sums[0] += __udivdi3(a, b) + j;
            sums[1] += __umoddi3(a, b) + j;
            sums[2] += (unsigned long long) __divdi3(a, b) + j;
            sums[3] += (unsigned long long) __moddi3(a, b) + j;

            if (__udivmoddi4(a, b, &urem) != __udivdi3(a, b) || urem != __umoddi3(a, b)) {
                show64("__udivmoddi4 differs", b);
            }
            if (__divmoddi4(a, b, &rem) != __divdi3(a, b) || rem != __moddi3(a, b)) {
                show64("__divmoddi4 differs", b);
            }
        }

        show64("a", a);
        show64("  __udivdi3", sums[0]);
        show64("  __umoddi3", sums[1]);
        show64("  __divdi3", sums[2]);
        show64("  __moddi3", sums[3]);
    }
}

/* The contract for a divisor of zero, and the one quotient that does not fit */
static void test_division_edges(void)
{
    put_str("division by zero\n");
    show("__udivsi3(100000, 0)", __udivsi3(100000, 0));
    show("__umodsi3(100000, 0)", __umodsi3(100000, 0));
    show("__divsi3(100000, 0)", __divsi3(100000, 0));
    show("__modsi3(100000, 0)", __modsi3(100000, 0));
    show("__divsi3(-100000, 0)", __divsi3(-100000, 0));
    show("__modsi3(-100000, 0)", __modsi3(-100000, 0));
    show64("__udivdi3(100000, 0)", __udivdi3(100000, 0));
    show64("__umoddi3(100000, 0)", __umoddi3(100000, 0));
    show64("__divdi3(100000, 0)", __divdi3(100000, 0));
    show64("__moddi3(100000, 0)", __moddi3(100000, 0));
    show64("__divdi3(-100000, 0)", __divdi3(-100000, 0));
    show64("__moddi3(-100000, 0)", __moddi3(-100000, 0));

    put_str("the smallest number divided by -1\n");
    show("__divsi3", __divsi3(0x80000000, -1));
    show("__modsi3", __modsi3(0x80000000, -1));
    show64("__divdi3", __divdi3(0x8000000000000000ULL, -1));
    show64("__moddi3", __moddi3(0x8000000000000000ULL, -1));
}

/* Multiplication and Shifts */

static void test_multiplication(void)
{
    int i;
    int j;

    put_str("64-bit multiplication\n");
    for (i = 0; i < LONG_COUNT; ++i) {
        unsigned long long sum = 0;

        for (j = 0; j < LONG_COUNT; ++j) {
            sum += (unsigned long long) __muldi3(LONGS[i], LONGS[j]) + j;
        }

        show64("a", LONGS[i]);
        show64("  __muldi3", sum);
    }
    show64("__muldi3(-3, 5)", __muldi3(-3, 5));
    show64("__muldi3(100000, 100000)", __muldi3(100000, 100000));
}

static void test_shifts(void)
{
    int i;
    int j;

    put_str("64-bit shifts\n");
    for (i = 0; i < LONG_COUNT; ++i) {
        unsigned long long sums[3] = { 0, 0, 0 };

        for (j = 0; j < COUNT_COUNT; ++j) {
            sums[0] += (unsigned long long) __ashldi3(LONGS[i], COUNTS[j]) + j;
            sums[1] += __lshrdi3(LONGS[i], COUNTS[j]) + j;
            sums[2] += (unsigned long long) __ashrdi3(LONGS[i], COUNTS[j]) + j;
        }

        show64("a", LONGS[i]);
        show64("  __ashldi3", sums[0]);
        show64("  __lshrdi3", sums[1]);
        show64("  __ashrdi3", sums[2]);
    }
    show64("__ashldi3(1, 33)", __ashldi3(1, 33));
    show64("__lshrdi3(-1, 60)", __lshrdi3(0xffffffffffffffffULL, 60));
    show64("__ashrdi3(smallest, 60)", __ashrdi3(0x8000000000000000ULL, 60));
}

/* Memory */

#define AREA_SIZE 48

static unsigned char g_area[AREA_SIZE];
static unsigned char g_copy[AREA_SIZE];

/* Sets the area to bytes that all differ. */
static void fill_area(void)
{
    int i;

    for (i = 0; i < AREA_SIZE; ++i) {
        g_area[i] = 0x40 + i;
        g_copy[i] = 0;
    }
}

/* Prints a sum of the bytes of the area in which a moved byte changes it. */
static void show_area(const char *name, const unsigned char *area)
{
    unsigned int sum = 0;
    int i;

    for (i = 0; i < AREA_SIZE; ++i) {
        sum = sum * 31 + area[i];
    }
    show(name, sum);
}

static int sign_of(int value)
{
    return value < 0 ? -1 : value > 0;
}

/* Every function runs with every start from 0 to 4 and sizes from 0 to 13,
   so with addresses that are multiples of 4 and with ones that are not, and
   with whole words and with single bytes at the end. */
static void test_memory(void)
{
    int start;
    int size;

    put_str("memory\n");

    for (start = 0; start < 5; ++start) {
        for (size = 0; size < 14; ++size) {
            fill_area();
            if (memcpy(g_copy + start, g_area + 1, size) != g_copy + start) {
                show("memcpy returns another address", size);
            }
            show_area("memcpy", g_copy);

            fill_area();
            if (memset(g_area + start, 0xa5a5a500 + size, size) != g_area + start) {
                show("memset returns another address", size);
            }
            show_area("memset", g_area);

            /* a move up and a move down inside one area */
            fill_area();
            memmove(g_area + start + 3, g_area + start, size);
            show_area("memmove up", g_area);

            fill_area();
            memmove(g_area + start, g_area + start + 3, size);
            show_area("memmove down", g_area);
        }
    }

    fill_area();
    memcpy(g_copy, g_area, AREA_SIZE);
    show("memcmp of equal areas", memcmp(g_area, g_copy, AREA_SIZE));
    g_copy[20] = 0xff;
    show("memcmp below", sign_of(memcmp(g_area, g_copy, AREA_SIZE)));
    show("memcmp above", sign_of(memcmp(g_copy, g_area, AREA_SIZE)));
    show("memcmp before the difference", memcmp(g_area, g_copy, 20));
    show("memcmp of nothing", memcmp(g_area, g_copy + 1, 0));
}

int main(void)
{
    test_division();
    test_long_division();
    test_division_edges();
    test_multiplication();
    test_shifts();
    test_memory();
    return 0;
}

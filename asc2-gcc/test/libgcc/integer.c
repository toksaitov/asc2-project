/*
    The integer functions of libgcc, called through the operators of C and
    the builtins of GCC.
    Under the GNU General Public License v3 or later, as GCC is; see
    COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

    The machine has no instruction that divides, so `a / b` on two `int`
    values calls `__divsi3`, and GCC calls libgcc for `long long` division
    and multiplication, and for the builtins that count bits or swap bytes.
    `test/libgcc.sh` builds the program with clang and its runtime, and
    with GCC and libgcc. The outputs must be equal.

    C leaves division by zero and the smallest number divided by -1
    undefined, so a compiler may assume that they never happen, and the
    program prints `-` for them. The machine defines both, and the script
    checks what the helpers give for them by calling the helpers by name in
    `../asc2-llvm/test/lib/integer.c`.
*/

#include "out.h"

/* The shifts of 64 bits, which GCC writes inline and clang calls; the
   program calls them by name as well, so that those of libgcc run. */
long long __ashldi3(long long a, int count);
unsigned long long __lshrdi3(unsigned long long a, int count);
long long __ashrdi3(long long a, int count);

/* The numbers are not `const`, so neither compiler can compute a result
   while it compiles and every operation calls the library. */

#define WORD_COUNT 12

unsigned int words[WORD_COUNT] = {
    0x00000000, 0x00000001, 0x00000002, 0x00000007,
    0xffffffff, 0xfffffff9, 0x7fffffff, 0x80000000,
    0x80000001, 0x00010000, 0x12345678, 0xdeadbeef
};

#define LONG_COUNT 14

unsigned long long longs[LONG_COUNT] = {
    0x0000000000000000ULL, 0x0000000000000001ULL,
    0x0000000000000007ULL, 0x00000000ffffffffULL,
    0x0000000100000000ULL, 0x000000037fffffffULL,
    0x7fffffffffffffffULL, 0x8000000000000000ULL,
    0x8000000000000001ULL, 0xffffffffffffffffULL,
    0xfffffffffffffff9ULL, 0xffffffff00000000ULL,
    0x0123456789abcdefULL, 0xfedcba9876543210ULL
};

static void put_word(unsigned int value)
{
    put_char(' ');
    put_hex(value);
}

static void put_long(unsigned long long value)
{
    put_char(' ');
    put_hex64(value);
}

/* Division and Multiplication */

static void test_words(void)
{
    for (int i = 0; i < WORD_COUNT; ++i) {
        for (int j = 0; j < WORD_COUNT; ++j) {
            unsigned int a = words[i];
            unsigned int b = words[j];

            put_str("word");
            put_word(a);
            put_word(b);
            put_str(" div mod udiv umod mul:");
            if (b != 0 && !(a == 0x80000000 && b == 0xffffffff)) {
                put_word((unsigned int) ((int) a / (int) b));
                put_word((unsigned int) ((int) a % (int) b));
            } else {
                put_str(" - -");
            }
            if (b != 0) {
                put_word(a / b);
                put_word(a % b);
            } else {
                put_str(" - -");
            }
            put_word(a * b);
            put_char('\n');
        }
    }
}

static void test_longs(void)
{
    for (int i = 0; i < LONG_COUNT; ++i) {
        for (int j = 0; j < LONG_COUNT; ++j) {
            unsigned long long a = longs[i];
            unsigned long long b = longs[j];

            put_str("long");
            put_long(a);
            put_long(b);
            put_str(" div mod udiv umod mul:");
            if (b != 0 && !(a == 0x8000000000000000ULL && b == 0xffffffffffffffffULL)) {
                put_long((unsigned long long) ((long long) a / (long long) b));
                put_long((unsigned long long) ((long long) a % (long long) b));
            } else {
                put_str(" - -");
            }
            if (b != 0) {
                put_long(a / b);
                put_long(a % b);
            } else {
                put_str(" - -");
            }
            put_long(a * b);
            put_char('\n');
        }
    }
}

/* Shifts of 64 bits by every count that C defines */

static void test_shifts(void)
{
    for (int i = 0; i < LONG_COUNT; ++i) {
        unsigned long long a = longs[i];
        unsigned long long left = 0;
        unsigned long long right = 0;
        unsigned long long arithmetic = 0;
        unsigned long long called = 0;

        for (int n = 0; n < 64; ++n) {
            left = left * 3 + (a << n);
            right = right * 3 + (a >> n);
            arithmetic = arithmetic * 3 + (unsigned long long) ((long long) a >> n);
            called = called * 3 + (unsigned long long) __ashldi3((long long) a, n);
            called = called * 3 + __lshrdi3(a, n);
            called = called * 3 + (unsigned long long) __ashrdi3((long long) a, n);
        }
        put_str("shift");
        put_long(a);
        put_str(" left right arithmetic called:");
        put_long(left);
        put_long(right);
        put_long(arithmetic);
        put_long(called);
        put_char('\n');
    }
}

/* Bits. The count of leading or trailing zeros of 0 is left out: GCC does
   not define it. */

static void test_bits(void)
{
    for (int i = 0; i < WORD_COUNT; ++i) {
        unsigned int a = words[i];

        put_str("bits");
        put_word(a);
        put_str(" clz ctz ffs popcount parity bswap:");
        put_word(a != 0 ? (unsigned int) __builtin_clz(a) : 32);
        put_word(a != 0 ? (unsigned int) __builtin_ctz(a) : 32);
        put_word((unsigned int) __builtin_ffs((int) a));
        put_word((unsigned int) __builtin_popcount(a));
        put_word((unsigned int) __builtin_parity(a));
        put_word(__builtin_bswap32(a));
        put_char('\n');
    }

    for (int i = 0; i < LONG_COUNT; ++i) {
        unsigned long long a = longs[i];

        put_str("bits");
        put_long(a);
        put_str(" clz ctz ffs popcount parity bswap:");
        put_word(a != 0 ? (unsigned int) __builtin_clzll(a) : 64);
        put_word(a != 0 ? (unsigned int) __builtin_ctzll(a) : 64);
        put_word((unsigned int) __builtin_ffsll((long long) a));
        put_word((unsigned int) __builtin_popcountll(a));
        put_word((unsigned int) __builtin_parityll(a));
        put_long(__builtin_bswap64(a));
        put_char('\n');
    }
}

int main(void)
{
    test_words();
    test_longs();
    test_shifts();
    test_bits();

    return 0;
}

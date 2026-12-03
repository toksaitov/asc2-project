/* The helpers of the runtime that the code of both compilers calls: 32-bit
   division, 64-bit division and multiplication, and arithmetic and
   conversions on float and double.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   gcc.c and clang.c each include the file and call helpers(), which
   returns the number of the check that failed, or 0. The image has only
   libgcc, so the calls of both go there.

   The operands are volatile, so that neither compiler computes a result
   while it compiles. Every division is one that C defines: a compiler may
   assume that no division is by zero and that the smallest number is not
   divided by -1, and give those any result. What the helpers give for
   them is checked by `test/libgcc.sh`, which calls them by name. */

static volatile int seven = 7;
static volatile int smallest = -2147483647 - 1;

static volatile unsigned long long wide_a = 0x0123456789abcdefULL;
static volatile unsigned long long wide_b = 0xfedcba9876543210ULL;

static volatile float one_f = 1.0f;
static volatile float three_f = 3.0f;
static volatile double one_d = 1.0;
static volatile double three_d = 3.0;
static volatile double big_d = -1e15;
static volatile int largest = 2147483647;

static unsigned int float_bits(float f)
{
    union { float f; unsigned int u; } x;

    x.f = f;
    return x.u;
}

static unsigned long long double_bits(double d)
{
    union { double d; unsigned long long u; } x;

    x.d = d;
    return x.u;
}

static int helpers(void)
{
    // __divsi3, __modsi3, __udivsi3 and __umodsi3
    if (smallest / seven != -306783378 || smallest % seven != -2)
        return 1;
    if ((unsigned int) smallest / (unsigned int) seven != 0x12492492U ||
        (unsigned int) smallest % (unsigned int) seven != 2)
        return 2;
    if (smallest / -seven != 306783378 || smallest % -seven != -2)
        return 3;
    if (-seven / 2 != -3 || -seven % 2 != -1)
        return 4;

    // __udivdi3, __umoddi3, __divdi3, __moddi3 and __muldi3
    if (wide_a / 7 != 0x00299c335ccf668fULL || wide_a % 7 != 6)
        return 5;
    if ((long long) wide_b / -10 != 0x001d208a5a912e31LL ||
        (long long) wide_b % -10 != -6)
        return 6;
    if (wide_a * wide_b != 0x2236d88fe5618cf0ULL)
        return 7;

    // soft-float: division, conversions and a compare
    if (float_bits(one_f / three_f) != 0x3eaaaaabU)
        return 8;
    if (double_bits(one_d / three_d) != 0x3fd5555555555555ULL)
        return 9;
    if ((long long) big_d != -1000000000000000LL)
        return 10;
    if (float_bits((float) largest) != 0x4f000000U)
        return 11;
    if (double_bits((double) (one_f / three_f)) != 0x3fd5555560000000ULL)
        return 12;
    if (!(one_f < three_f) || one_d > three_d)
        return 13;

    return 0;
}

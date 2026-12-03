/*
    The floating-point part of the runtime library, called through the
    operators of C on `float` and `double`.

    The machine has no floating-point instruction, so clang turns each
    operation into a call to a function of compiler-rt: `a + b` on two
    `float` values calls `__addsf3`, a conversion of a `double` to an `int`
    calls `__fixdfsi`. `lib.sh` builds the program with clang at -O0 and at
    -O2 for the machine, and with the compiler of the computer that runs the
    tests, whose processor computes the same operations of IEEE 754. The
    outputs must be equal.
*/

#include "out.h"

/*
    The numbers are kept as their bits and are not `const`, so the
    optimizer of clang cannot compute the results while it compiles and
    every operation calls the library.

    Each list holds zero of both signs, small and large numbers, numbers
    that are not exact in binary, the smallest denormal, the largest
    finite number, the smallest normal number, infinity and a NaN.
*/

#define FLOAT_COUNT 13

unsigned int float_bits[FLOAT_COUNT] = {
    0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x3dcccccd, 0x40400000, 0x7149f2ca,
    0xc0200000, 0x00000001, 0x7f7fffff, 0x00800000, 0x7f800000, 0x7fc00000
};

#define DOUBLE_COUNT 13

unsigned long long double_bits[DOUBLE_COUNT] = {
    0x0000000000000000ULL, 0x8000000000000000ULL, 0x3ff0000000000000ULL,
    0xbff0000000000000ULL, 0x3fb999999999999aULL, 0x4008000000000000ULL,
    0x7e37e43c8800759cULL, 0xc004000000000000ULL, 0x0000000000000001ULL,
    0x7fefffffffffffffULL, 0x0010000000000000ULL, 0x7ff0000000000000ULL,
    0x7ff8000000000000ULL
};

/* The integers that are converted to `float` and `double`: the ends of
   each range, and numbers with more significant bits than a `float` keeps,
   which must be rounded to the nearest, to even on a tie. */

#define INT_COUNT 8

int ints[INT_COUNT] = {
    0, 1, -1, 7, 0x7fffffff, (int) 0x80000000, 0x01000001, 0x01000003
};

#define LONG_COUNT 7

long long longs[LONG_COUNT] = {
    0, -3, 0x7fffffffffffffffLL, (long long) 0x8000000000000000ULL,
    0x0020000000000001LL, 0x0020000000000003LL, (long long) 0xfffffffffffffc01ULL
};

/* The numbers converted to integers. Each one fits each integer type it is
   converted to: C does not say what a number out of the range gives. */

#define SMALL_COUNT 6

unsigned int small_bits[SMALL_COUNT] = {
    0x00000000, 0x3f666666, 0x40200000, 0x4e6e6b28, 0xbf666666, 0x3dcccccd
};

#define SIGNED_COUNT 4

unsigned int signed_bits[SIGNED_COUNT] = {
    0xc0200000, 0xcf000000, 0xce6e6b28, 0xbf800000
};

union float_word
{
    float value;
    unsigned int bits;
};

union double_word
{
    double value;
    unsigned long long bits;
};

static float to_float(unsigned int bits)
{
    union float_word word;

    word.bits = bits;
    return word.value;
}

static double to_double(unsigned long long bits)
{
    union double_word word;

    word.bits = bits;
    return word.value;
}

/*
    A NaN is printed as `nan`, whatever its bits: IEEE 754 does not say
    which NaN an invalid operation gives. The processor of the computer that
    runs the tests gives 0xffc00000, compiler-rt gives 0x7fc00000. The test
    for a NaN uses the bits, not a comparison, which is under test itself.
*/
static void put_float(float value)
{
    union float_word word;

    word.value = value;
    put_char(' ');
    if ((word.bits & 0x7fffffff) > 0x7f800000) {
        put_str("nan");
    } else {
        put_hex(word.bits);
    }
}

static void put_double(double value)
{
    union double_word word;

    word.value = value;
    put_char(' ');
    if ((word.bits & 0x7fffffffffffffffULL) > 0x7ff0000000000000ULL) {
        put_str("nan");
    } else {
        put_hex64(word.bits);
    }
}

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

/* Every comparison as one bit of a number. */
static unsigned int compare_floats(float a, float b)
{
    return (a == b) | (a != b) << 1 | (a < b) << 2 | (a <= b) << 3 | (a > b) << 4 | (a >= b) << 5;
}

static unsigned int compare_doubles(double a, double b)
{
    return (a == b) | (a != b) << 1 | (a < b) << 2 | (a <= b) << 3 | (a > b) << 4 | (a >= b) << 5;
}

/* Arithmetic */

static void test_floats(void)
{
    for (int i = 0; i < FLOAT_COUNT; ++i) {
        float a = to_float(float_bits[i]);

        put_str("float");
        put_word(float_bits[i]);
        put_str(" neg double:");
        put_float(-a);
        put_double((double) a);
        put_char('\n');

        for (int j = 0; j < FLOAT_COUNT; ++j) {
            float b = to_float(float_bits[j]);

            put_str("float");
            put_word(float_bits[i]);
            put_word(float_bits[j]);
            put_str(" add sub mul div compare:");
            put_float(a + b);
            put_float(a - b);
            put_float(a * b);
            put_float(a / b);
            put_word(compare_floats(a, b));
            put_char('\n');
        }
    }
}

static void test_doubles(void)
{
    for (int i = 0; i < DOUBLE_COUNT; ++i) {
        double a = to_double(double_bits[i]);

        put_str("double");
        put_long(double_bits[i]);
        put_str(" neg float:");
        put_double(-a);
        put_float((float) a);
        put_char('\n');

        for (int j = 0; j < DOUBLE_COUNT; ++j) {
            double b = to_double(double_bits[j]);

            put_str("double");
            put_long(double_bits[i]);
            put_long(double_bits[j]);
            put_str(" add sub mul div compare:");
            put_double(a + b);
            put_double(a - b);
            put_double(a * b);
            put_double(a / b);
            put_word(compare_doubles(a, b));
            put_char('\n');
        }
    }
}

/* Conversions */

static void test_from_integers(void)
{
    for (int i = 0; i < INT_COUNT; ++i) {
        int a = ints[i];
        unsigned int u = (unsigned int) a;

        put_str("int");
        put_word(u);
        put_str(" float double unsigned:");
        put_float((float) a);
        put_double((double) a);
        put_float((float) u);
        put_double((double) u);
        put_char('\n');
    }

    for (int i = 0; i < LONG_COUNT; ++i) {
        long long a = longs[i];
        unsigned long long u = (unsigned long long) a;

        put_str("long");
        put_long(u);
        put_str(" float double unsigned:");
        put_float((float) a);
        put_double((double) a);
        put_float((float) u);
        put_double((double) u);
        put_char('\n');
    }
}

static void test_to_integers(void)
{
    for (int i = 0; i < SMALL_COUNT; ++i) {
        float a = to_float(small_bits[i]);
        double d = (double) a;

        put_str("small");
        put_word(small_bits[i]);
        put_str(" int unsigned long unsigned:");
        put_word((unsigned int) (int) a);
        put_word((unsigned int) a);
        put_long((unsigned long long) (long long) a);
        put_long((unsigned long long) a);
        put_word((unsigned int) (int) d);
        put_word((unsigned int) d);
        put_long((unsigned long long) (long long) d);
        put_long((unsigned long long) d);
        put_char('\n');
    }

    for (int i = 0; i < SIGNED_COUNT; ++i) {
        float a = to_float(signed_bits[i]);
        double d = (double) a;

        put_str("signed");
        put_word(signed_bits[i]);
        put_str(" int long:");
        put_word((unsigned int) (int) a);
        put_long((unsigned long long) (long long) a);
        put_word((unsigned int) (int) d);
        put_long((unsigned long long) (long long) d);
        put_char('\n');
    }

    /* Numbers beyond 32 bits, in the range of 64-bit integers */
    float big = to_float(0x5f000000) * to_float(float_bits[4]);
    double huge = to_double(0x43d0000000000000ULL) + to_double(0x43c0000000000000ULL);

    put_str("big long unsigned:");
    put_long((unsigned long long) (long long) big);
    put_long((unsigned long long) big);
    put_long((unsigned long long) (long long) huge);
    put_long((unsigned long long) (huge + huge));
    put_char('\n');
}

int main(void)
{
    test_floats();
    test_doubles();
    test_from_integers();
    test_to_integers();

    return 0;
}

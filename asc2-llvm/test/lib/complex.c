/*
    The products and quotients of complex numbers in the runtime library,
    called through the operators of C on `_Complex float` and
    `_Complex double`.

    clang multiplies two complex numbers itself and calls `__mulsc3` or
    `__muldc3` only when both parts of its product are NaNs, for the
    infinities that Annex G of C asks for; it calls `__divsc3` or `__divdc3`
    for every quotient. `lib.sh` builds the program with clang at -O0 and at
    -O2 for the machine, and with the compiler of the computer that runs the
    tests and the same four files of compiler-rt. The outputs must be equal.

    A fault in those four files would change both outputs alike, so a few
    results are also fixed here, and the program returns the number of the
    first that it does not get, or 0.
*/

#include "out.h"

/*
    The numbers are kept as the bits of their real and imaginary parts and
    are not `const`, so the optimizer of clang cannot compute the results
    while it compiles.

    Each list holds numbers with small parts, parts that are not exact in
    binary, zero of both signs, parts at the ends of the range, which the
    quotient must scale, an infinity in either part, and NaNs.
*/

#define FLOAT_COUNT 13

unsigned int float_bits[FLOAT_COUNT][2] = {
    { 0x3f800000, 0x40000000 }, { 0x40400000, 0xc0800000 }, { 0x3dcccccd, 0x40400000 },
    { 0x00000000, 0x00000000 }, { 0x80000000, 0x00000000 }, { 0x7f7fffff, 0x7f7fffff },
    { 0x00000001, 0x00800000 }, { 0x7149f2ca, 0x8da24260 }, { 0x7f800000, 0x00000000 },
    { 0x00000000, 0xff800000 }, { 0x7fc00000, 0x3f800000 }, { 0x7f800000, 0x7fc00000 },
    { 0x7fc00000, 0x7fc00000 }
};

#define DOUBLE_COUNT 13

unsigned long long double_bits[DOUBLE_COUNT][2] = {
    { 0x3ff0000000000000ULL, 0x4000000000000000ULL },
    { 0x4008000000000000ULL, 0xc010000000000000ULL },
    { 0x3fb999999999999aULL, 0x4008000000000000ULL },
    { 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x8000000000000000ULL, 0x0000000000000000ULL },
    { 0x7fefffffffffffffULL, 0x7fefffffffffffffULL },
    { 0x0000000000000001ULL, 0x0010000000000000ULL },
    { 0x7e37e43c8800759cULL, 0x81a56e1fc2f8f359ULL },
    { 0x7ff0000000000000ULL, 0x0000000000000000ULL },
    { 0x0000000000000000ULL, 0xfff0000000000000ULL },
    { 0x7ff8000000000000ULL, 0x3ff0000000000000ULL },
    { 0x7ff0000000000000ULL, 0x7ff8000000000000ULL },
    { 0x7ff8000000000000ULL, 0x7ff8000000000000ULL }
};

/*
    The fixed results: a quotient that is exact in binary, a zero whose sign
    the formula sets, the infinities and zeros that Annex G of C asks for
    when one operand is zero or infinite, and a product that clang passes
    to `__mulsc3` or `__muldc3`, since both parts of its own are NaNs.
*/

#define FIXED_COUNT 6

struct float_case
{
    char op;
    unsigned int a[2];
    unsigned int b[2];
    unsigned int result[2];
};

struct double_case
{
    char op;
    unsigned long long a[2];
    unsigned long long b[2];
    unsigned long long result[2];
};

struct float_case float_fixed[FIXED_COUNT] = {
    // (1 + 2i) / (1 + i) = 1.5 + 0.5i
    { '/', { 0x3f800000, 0x40000000 }, { 0x3f800000, 0x3f800000 }, { 0x3fc00000, 0x3f000000 } },
    // (1 + 0i) / (-1 + 0i) = -1 - 0i
    { '/', { 0x3f800000, 0x00000000 }, { 0xbf800000, 0x00000000 }, { 0xbf800000, 0x80000000 } },
    // (1 + i) / (0 + 0i) = inf + inf i
    { '/', { 0x3f800000, 0x3f800000 }, { 0x00000000, 0x00000000 }, { 0x7f800000, 0x7f800000 } },
    // (inf + 0i) / (1 + i) = inf - inf i
    { '/', { 0x7f800000, 0x00000000 }, { 0x3f800000, 0x3f800000 }, { 0x7f800000, 0xff800000 } },
    // (1 + i) / (-inf + 0i) = -0 - 0i
    { '/', { 0x3f800000, 0x3f800000 }, { 0xff800000, 0x00000000 }, { 0x80000000, 0x80000000 } },
    // (inf + nan i) * (1 + i) = inf + inf i
    { '*', { 0x7f800000, 0x7fc00000 }, { 0x3f800000, 0x3f800000 }, { 0x7f800000, 0x7f800000 } }
};

struct double_case double_fixed[FIXED_COUNT] = {
    { '/', { 0x3ff0000000000000ULL, 0x4000000000000000ULL },
           { 0x3ff0000000000000ULL, 0x3ff0000000000000ULL },
           { 0x3ff8000000000000ULL, 0x3fe0000000000000ULL } },
    { '/', { 0x3ff0000000000000ULL, 0x0000000000000000ULL },
           { 0xbff0000000000000ULL, 0x0000000000000000ULL },
           { 0xbff0000000000000ULL, 0x8000000000000000ULL } },
    { '/', { 0x3ff0000000000000ULL, 0x3ff0000000000000ULL },
           { 0x0000000000000000ULL, 0x0000000000000000ULL },
           { 0x7ff0000000000000ULL, 0x7ff0000000000000ULL } },
    { '/', { 0x7ff0000000000000ULL, 0x0000000000000000ULL },
           { 0x3ff0000000000000ULL, 0x3ff0000000000000ULL },
           { 0x7ff0000000000000ULL, 0xfff0000000000000ULL } },
    { '/', { 0x3ff0000000000000ULL, 0x3ff0000000000000ULL },
           { 0xfff0000000000000ULL, 0x0000000000000000ULL },
           { 0x8000000000000000ULL, 0x8000000000000000ULL } },
    { '*', { 0x7ff0000000000000ULL, 0x7ff8000000000000ULL },
           { 0x3ff0000000000000ULL, 0x3ff0000000000000ULL },
           { 0x7ff0000000000000ULL, 0x7ff0000000000000ULL } }
};

/* A complex number is laid out as an array of its two parts, the real
   part first. */

union float_pair
{
    _Complex float value;
    unsigned int bits[2];
};

union double_pair
{
    _Complex double value;
    unsigned long long bits[2];
};

static _Complex float to_complex_float(const unsigned int bits[2])
{
    union float_pair pair;

    pair.bits[0] = bits[0];
    pair.bits[1] = bits[1];
    return pair.value;
}

static _Complex double to_complex_double(const unsigned long long bits[2])
{
    union double_pair pair;

    pair.bits[0] = bits[0];
    pair.bits[1] = bits[1];
    return pair.value;
}

/*
    A NaN is printed as `nan`, whatever its bits, as in `float.c`: IEEE 754
    does not say which NaN an invalid operation gives.
*/
static void put_float_bits(unsigned int bits)
{
    put_char(' ');
    if ((bits & 0x7fffffff) > 0x7f800000) {
        put_str("nan");
    } else {
        put_hex(bits);
    }
}

static void put_double_bits(unsigned long long bits)
{
    put_char(' ');
    if ((bits & 0x7fffffffffffffffULL) > 0x7ff0000000000000ULL) {
        put_str("nan");
    } else {
        put_hex64(bits);
    }
}

static void put_complex_float(_Complex float value)
{
    union float_pair pair;

    pair.value = value;
    put_float_bits(pair.bits[0]);
    put_float_bits(pair.bits[1]);
}

static void put_complex_double(_Complex double value)
{
    union double_pair pair;

    pair.value = value;
    put_double_bits(pair.bits[0]);
    put_double_bits(pair.bits[1]);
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

/* Arithmetic */

static void test_floats(void)
{
    for (int i = 0; i < FLOAT_COUNT; ++i) {
        _Complex float a = to_complex_float(float_bits[i]);

        for (int j = 0; j < FLOAT_COUNT; ++j) {
            _Complex float b = to_complex_float(float_bits[j]);

            put_str("float");
            put_word(float_bits[i][0]);
            put_word(float_bits[i][1]);
            put_word(float_bits[j][0]);
            put_word(float_bits[j][1]);
            put_str(" mul div:");
            put_complex_float(a * b);
            put_complex_float(a / b);
            put_char('\n');
        }
    }
}

static void test_doubles(void)
{
    for (int i = 0; i < DOUBLE_COUNT; ++i) {
        _Complex double a = to_complex_double(double_bits[i]);

        for (int j = 0; j < DOUBLE_COUNT; ++j) {
            _Complex double b = to_complex_double(double_bits[j]);

            put_str("double");
            put_long(double_bits[i][0]);
            put_long(double_bits[i][1]);
            put_long(double_bits[j][0]);
            put_long(double_bits[j][1]);
            put_str(" mul div:");
            put_complex_double(a * b);
            put_complex_double(a / b);
            put_char('\n');
        }
    }
}

/* The cases of `float_fixed` are numbered from 1, those of `double_fixed`
   from FIXED_COUNT + 1. */
static int test_fixed(void)
{
    for (int i = 0; i < FIXED_COUNT; ++i) {
        _Complex float a = to_complex_float(float_fixed[i].a);
        _Complex float b = to_complex_float(float_fixed[i].b);
        union float_pair pair;

        pair.value = float_fixed[i].op == '*' ? a * b : a / b;
        if (pair.bits[0] != float_fixed[i].result[0] ||
            pair.bits[1] != float_fixed[i].result[1])
            return i + 1;
    }

    for (int i = 0; i < FIXED_COUNT; ++i) {
        _Complex double a = to_complex_double(double_fixed[i].a);
        _Complex double b = to_complex_double(double_fixed[i].b);
        union double_pair pair;

        pair.value = double_fixed[i].op == '*' ? a * b : a / b;
        if (pair.bits[0] != double_fixed[i].result[0] ||
            pair.bits[1] != double_fixed[i].result[1])
            return FIXED_COUNT + i + 1;
    }

    return 0;
}

int main(void)
{
    test_floats();
    test_doubles();

    return test_fixed();
}

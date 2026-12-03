/*
    What the tests of the library share: a generator of pseudo-random
    numbers with a fixed seed, so the machine and the host draw the same
    values, and the dump of the bytes of a tensor.

    A test prints every output of every layer it runs and ends with the
    line "shapes N". check.sh compares the output of the plain form and of
    the array form on the machine with that of the plain form on the host.
    The functions are inline so that a test may leave some of them unused.
*/

#ifndef NN_TEST_H
#define NN_TEST_H

#include <stdint.h>

#include "out.h"

/* Numbers

   xorshift32 of Marsaglia, with a seed that is not 0. */

static uint32_t test_state = 2463534242u;

static inline uint32_t rnd(void)
{
    uint32_t x = test_state;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    test_state = x;
    return x;
}

// a number from lo to hi, both included, short of the whole of int32_t;
// the span is taken in int64_t, since hi - lo may pass INT32_MAX
static inline int32_t rnd_range(int32_t lo, int32_t hi)
{
    uint32_t span = (uint32_t) ((int64_t) hi - lo + 1);

    return (int32_t) ((int64_t) lo + rnd() % span);
}

// n values from lo to hi, then zeros up to nn_pad4(n)
static inline void rnd_fill(int8_t *p, int n, int lo, int hi)
{
    for (int i = 0; i < n; i++) {
        p[i] = (int8_t) rnd_range(lo, hi);
    }
    for (int i = n; i < ((n + 3) & ~3); i++) {
        p[i] = 0;
    }
}

/* Output */

// "name: " and the bytes in hex, sixteen to a line
static inline void dump(const char *name, const int8_t *p, int n)
{
    static const char digits[] = "0123456789abcdef";

    put_str(name);
    put_str(":");
    for (int i = 0; i < n; i++) {
        put_char(i % 16 == 0 ? '\n' : ' ');
        put_char(digits[(uint8_t) p[i] >> 4]);
        put_char(digits[p[i] & 0xf]);
    }
    put_char('\n');
}

static inline void end_shapes(int shapes)
{
    put_str("shapes ");
    put_dec(shapes);
    put_char('\n');
}

#endif

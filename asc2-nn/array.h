/*
    The array form's helpers: words of four int8 values, the largest of
    four lanes at a time, requantization in words, and the rows of a matrix
    on the array. Only the layer files built with -DALM_ARRAY include this
    file.
*/

#ifndef NN_ARRAY_H
#define NN_ARRAY_H

#include <stdint.h>

#include <alm_array.h>

#include "nn.h"

/* Words

   A word holds four values, the first in the low byte, as a register of
   the array holds them. For nn_word and nn_put_word, p must be a multiple
   of 4 and the access is one `lr` or `sr`. nn_load takes any address and
   reads the four bytes one at a time, since a misaligned word traps. */

static inline uint32_t nn_word(const int8_t *p)
{
    uint32_t v;

    __builtin_memcpy(&v, __builtin_assume_aligned(p, 4), 4);
    return v;
}

static inline uint32_t nn_load(const int8_t *p)
{
    uint32_t v;

    __builtin_memcpy(&v, p, 4);
    return v;
}

static inline void nn_put_word(int8_t *p, uint32_t v)
{
    __builtin_memcpy(__builtin_assume_aligned(p, 4), &v, 4);
}

/* Four lanes at a time

   nn_max4 gives, in each byte, the larger of the two signed bytes in that
   lane of a and b. A lane of (a | 0x80) - (b & 0x7f) cannot borrow from the
   next, and its top bit says whether the low seven bits of a are at least
   those of b; the top bits of a and b decide the rest, a set top bit being
   a negative value. lt has the top bit of each lane where a < b, and
   (m << 8) - m turns the bit 0 of each lane of m into 0xff. */

#define NN_HIGH 0x80808080u

static inline uint32_t nn_max4(uint32_t a, uint32_t b)
{
    uint32_t t = (a | NN_HIGH) - (b & ~NN_HIGH);
    uint32_t lt = ((a & ~b) | (~(a ^ b) & ~t)) & NN_HIGH;
    uint32_t m = lt >> 7;
    uint32_t mask = (m << 8) - m;

    return (a & ~mask) | (b & mask);
}

/* Requantization in words

   nn_rescale(sum, scale) gives the bytes of nn_requant(sum, scale) with no
   64-bit arithmetic, which the machine does in calls. |sum| * mult is put
   together in the words hi and lo from four 16-bit products: |sum| is at
   most 2^31 and mult below 2^31, so the two middle products together stay
   below 2^32. The rounding half and the shift carry from lo into hi and
   back. A magnitude past 128 is held at 128, which ssat makes 127 for a
   positive sum. */

static inline int8_t nn_rescale(int32_t sum, nn_scale_t scale)
{
    uint32_t a = sum < 0 ? -(uint32_t) sum : (uint32_t) sum;
    uint32_t b = (uint32_t) scale.mult;
    uint32_t mid = (a >> 16) * (b & 0xffff) + (a & 0xffff) * (b >> 16);
    uint32_t lo = (a & 0xffff) * (b & 0xffff);
    uint32_t hi = (a >> 16) * (b >> 16) + (mid >> 16);
    uint32_t t = lo + (mid << 16);
    int s = scale.shift;

    hi += t < lo;
    lo = t;
    if (s > 0) {
        t = lo + ((uint32_t) 1 << (s - 1));
        hi += t < lo;
        lo = (t >> s) | (hi << (32 - s));
        hi >>= s;
    }
    if (hi != 0 || lo > 128) {
        lo = 128;
    }
    return (int8_t) __builtin_alm_ssat(sum < 0 ? -(int32_t) lo : (int32_t) lo);
}

/* Rows on the array

   nn_matvec: y[i * step] = requant(bias[i] + row i of w dotted with x) for
   i below rows, the rows nn_pad4(n) bytes apart. nn_dense and nn_conv share
   it. */

void nn_matvec(const int8_t *w, const int32_t *bias, nn_scale_t scale,
               const int8_t *x, int n, int8_t *y, int rows, int step);

#endif

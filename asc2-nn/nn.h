/*
    The int8 inference library: dense layers, convolutions, the activation,
    max pooling and argmax, each in plain C and on the array of the dot
    products, chosen by -DALM_ARRAY at compile time.

    Both forms give equal bytes for equal input. The plain form is the
    reference; the Python reference of the model copies its requantization
    exactly.
*/

#ifndef NN_H
#define NN_H

#include <stdint.h>

/* Tensors

   A tensor is int8, row-major. A picture of several channels is stored as
   CHW: channel by channel, row by row, a row from left to right.

   Every vector, picture and row of weights starts at an address that is a
   multiple of 4 and takes nn_pad4(n) bytes for n values; the bytes after
   the last value up to that size are zeros. The array form reads four bytes
   at a time, the low byte of a word being the first value, as a register of
   the array holds them. Every layer writes the zeros of its output's tail.
   A picture is padded as one vector of c * h * w values, not row by row. */

#define NN_PAD4(n) (((n) + 3) & ~3)

static inline int nn_pad4(int n)
{
    return NN_PAD4(n);
}

typedef struct nn_shape
{
    int c; // channels
    int h; // rows
    int w; // columns
} nn_shape_t;

static inline int nn_size(nn_shape_t s)
{
    return s.c * s.h * s.w;
}

/* Requantization

   A layer adds the products of int8 weights and int8 inputs to an int32
   bias and brings the sum back to int8 with its scale:

       p = (int64_t) sum * mult
       r = p                                          when shift is 0
       r = sign(p) * ((|p| + 2^(shift - 1)) >> shift) otherwise
       y = r clamped to -128..127

   The zero points are 0. mult is 0 to 2^31 - 1, shift is 0 to 31, and the
   rounding is half away from zero: 2.5 gives 3, -2.5 gives -3. The array
   form clamps with `ssat`.

   Bounds of the sums: a product is at most 128 * 128 = 2^14 in magnitude,
   so |bias| + n * 2^14 < 2^31 holds for every layer with at most NN_MAX_IN
   inputs to an output and |bias| at most NN_MAX_BIAS. No sum then leaves
   int32, and the array, which adds modulo 2^32, gives the same sums as the
   plain form in any order. */

#define NN_MAX_IN   65535     // inputs to one output of a dense layer or a convolution
#define NN_MAX_BIAS (1 << 30) // magnitude of a bias

typedef struct nn_scale
{
    int32_t mult;  // multiplier, 0 to 2^31 - 1
    int32_t shift; // right shift, 0 to 31
} nn_scale_t;

int8_t nn_requant(int32_t sum, nn_scale_t scale);

/* Layers

   nn_dense: y[i] = requant(bias[i] + sum over j of w[i][j] * x[j]) for i
   below n_out. Row i of w starts at w + i * nn_pad4(n_in) and ends in zeros
   as a vector does. The array form takes three rows at a time with `dotm`
   and the rest one row at a time with `dotv`.

   nn_conv: a convolution of k x k windows, stride 1 and no padding, from a
   picture of in.c channels to c_out channels of in.h - k + 1 rows and
   in.w - k + 1 columns. The weights of output channel o are one row as in
   nn_dense, of in.c * k * k values in the order channel, row, column, so a
   window of the input in that order dotted with the row gives the sum.
   in.c * k * k is at most NN_MAX_WINDOW. When in.c * k is at most 3, the
   rows of the array, the array form keeps the weights of one output
   channel in its registers and shifts the picture's rows through them, one
   `dotv` to a place; otherwise it copies each window into a vector
   (im2col) and goes on as nn_dense does.

   nn_relu: x[i] = max(x[i], 0) in place, `usat` in the array form.

   nn_saturate: y[i] = v[i] clamped to -128..127, `ssat` in the array form.

   nn_maxpool: the largest value of each k x k window, stride k, of every
   channel; in.h / k rows and in.w / k columns, the rest of the rows and
   columns dropped. in.w is at most NN_MAX_ROW. The array form compares
   four bytes at a time in a register.

   nn_argmax: the index of the largest of n values, the first of equal
   ones; n is at least 1. */

#define NN_MAX_WINDOW 1024 // values in one window of a convolution
#define NN_MAX_ROW    1024 // columns of a picture for max pooling

void nn_dense(const int8_t *w, const int32_t *bias, nn_scale_t scale,
              const int8_t *x, int n_in, int8_t *y, int n_out);
void nn_conv(const int8_t *w, const int32_t *bias, nn_scale_t scale, int k,
             const int8_t *x, nn_shape_t in, int8_t *y, int c_out);
void nn_relu(int8_t *x, int n);
void nn_saturate(const int32_t *v, int8_t *y, int n);
void nn_maxpool(const int8_t *x, nn_shape_t in, int k, int8_t *y);
int nn_argmax(const int8_t *x, int n);

#endif

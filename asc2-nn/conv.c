/*
    The convolution: k x k windows of a picture of one or more channels,
    stride 1 and no padding, each window dotted with one row of weights per
    output channel. When the window has no more rows than the array, the
    array form keeps the weights of one output channel on it while the
    windows pass; otherwise it copies each window into a vector (im2col) and
    computes all output channels of that place as a dense layer does.
*/

#include <stdint.h>

#include "nn.h"
#ifdef ALM_ARRAY
#include "array.h"
#endif

#ifdef ALM_ARRAY

/* The Weights Kept on the Array

   A window of in.c * k <= 3 rows of k bytes: row r, line r % k of the
   window in channel r / k, goes on row r of the array. Its k weights are in
   the top cells of w(r), and x(r) holds the last four bytes of the picture
   row up to the right edge of the window, the newest in the top cell.
   Moving one place right shifts each x word down a byte and takes the next
   byte of the row in at the top; the older bytes in the cells under a zero
   weight do not count. One `dotv` gives the sum of a place. A row of the
   array past in.c * k has zero weights and repeats row 0. */

#define CONV_ROWS 3

static uint32_t conv_weights(const int8_t *wo, int k, int r)
{
    uint32_t v = 0;

    for (int j = 0; j < k; j++) {
        v |= (uint32_t) (uint8_t) wo[r * k + j] << 8 * (4 - k + j);
    }
    return v;
}

static const int8_t *conv_line(const int8_t *x, nn_shape_t in, int k, int r,
                               int oy)
{
    return x + ((r / k) * in.h + oy + r % k) * in.w;
}

static inline uint32_t conv_next(uint32_t v, int8_t b)
{
    return (v >> 8) | (uint32_t) (uint8_t) b << 24;
}

static void conv_kept(const int8_t *w, const int32_t *bias, nn_scale_t scale,
                      int k, const int8_t *x, nn_shape_t in, int8_t *y,
                      int c_out)
{
    int oh = in.h - k + 1;
    int ow = in.w - k + 1;
    int rows = in.c * k;
    int stride = nn_pad4(rows * k);

    for (int o = 0; o < c_out; o++) {
        const int8_t *wo = w + o * stride;

        __builtin_alm_array_set(ALM_W0, conv_weights(wo, k, 0));
        __builtin_alm_array_set(ALM_W1, rows > 1 ? conv_weights(wo, k, 1) : 0);
        __builtin_alm_array_set(ALM_W2, rows > 2 ? conv_weights(wo, k, 2) : 0);
        for (int oy = 0; oy < oh; oy++) {
            const int8_t *p0 = conv_line(x, in, k, 0, oy);
            const int8_t *p1 = rows > 1 ? conv_line(x, in, k, 1, oy) : p0;
            const int8_t *p2 = rows > 2 ? conv_line(x, in, k, 2, oy) : p0;
            int8_t *yo = y + (o * oh + oy) * ow;
            uint32_t v0 = 0;
            uint32_t v1 = 0;
            uint32_t v2 = 0;

            for (int j = 0; j < k - 1; j++) {
                v0 = conv_next(v0, p0[j]);
                v1 = conv_next(v1, p1[j]);
                v2 = conv_next(v2, p2[j]);
            }
            for (int ox = 0; ox < ow; ox++) {
                int32_t sum = bias[o];

                v0 = conv_next(v0, p0[ox + k - 1]);
                v1 = conv_next(v1, p1[ox + k - 1]);
                v2 = conv_next(v2, p2[ox + k - 1]);
                __builtin_alm_array_set(ALM_X0, v0);
                __builtin_alm_array_set(ALM_X1, v1);
                __builtin_alm_array_set(ALM_X2, v2);
                sum = __builtin_alm_dotv(sum);
                yo[ox] = nn_rescale(sum, scale);
            }
        }
    }
}

/* Windows Copied into Vectors */

static void conv_windows(const int8_t *w, const int32_t *bias,
                         nn_scale_t scale, int k, const int8_t *x,
                         nn_shape_t in, int8_t *y, int c_out)
{
    int oh = in.h - k + 1;
    int ow = in.w - k + 1;
    int n = in.c * k * k;
    // the window of one place, channel by channel, row by row, with the
    // zero tail of a vector
    _Alignas(4) int8_t win[NN_MAX_WINDOW];

    for (int i = n; i < nn_pad4(n); i++) {
        win[i] = 0;
    }
    for (int oy = 0; oy < oh; oy++) {
        for (int ox = 0; ox < ow; ox++) {
            int8_t *p = win;

            for (int c = 0; c < in.c; c++) {
                for (int ky = 0; ky < k; ky++) {
                    const int8_t *row = x + (c * in.h + oy + ky) * in.w + ox;

                    for (int kx = 0; kx < k; kx++) {
                        *p++ = row[kx];
                    }
                }
            }
            // output channel o of this place is at y + o * oh * ow
            nn_matvec(w, bias, scale, win, n, y + oy * ow + ox, c_out, oh * ow);
        }
    }
}

#endif

void nn_conv(const int8_t *w, const int32_t *bias, nn_scale_t scale, int k,
             const int8_t *x, nn_shape_t in, int8_t *y, int c_out)
{
    int oh = in.h - k + 1;
    int ow = in.w - k + 1;

#ifdef ALM_ARRAY
    if (in.c * k <= CONV_ROWS) {
        conv_kept(w, bias, scale, k, x, in, y, c_out);
    } else {
        conv_windows(w, bias, scale, k, x, in, y, c_out);
    }
#else
    int n = in.c * k * k;
    int stride = nn_pad4(n);

    for (int o = 0; o < c_out; o++) {
        const int8_t *wo = w + o * stride;

        for (int oy = 0; oy < oh; oy++) {
            for (int ox = 0; ox < ow; ox++) {
                int32_t sum = bias[o];

                for (int c = 0; c < in.c; c++) {
                    for (int ky = 0; ky < k; ky++) {
                        for (int kx = 0; kx < k; kx++) {
                            sum += wo[(c * k + ky) * k + kx] *
                                   x[(c * in.h + oy + ky) * in.w + ox + kx];
                        }
                    }
                }
                y[(o * oh + oy) * ow + ox] = nn_requant(sum, scale);
            }
        }
    }
#endif
    for (int i = c_out * oh * ow; i < nn_pad4(c_out * oh * ow); i++) {
        y[i] = 0;
    }
}

/*
    Max pooling: the largest value of each k x k window, stride k, of every
    channel of a picture. The array form takes the largest of the k rows of
    a window four columns at a time in a register, then the largest of each
    k columns.
*/

#include <stdint.h>

#include "nn.h"
#ifdef ALM_ARRAY
#include "array.h"
#endif

void nn_maxpool(const int8_t *x, nn_shape_t in, int k, int8_t *y)
{
    int oh = in.h / k;
    int ow = in.w / k;
#ifdef ALM_ARRAY
    int cols = ow * k; // the columns that some window covers
#endif

    for (int c = 0; c < in.c; c++) {
        for (int oy = 0; oy < oh; oy++) {
            const int8_t *top = x + (c * in.h + oy * k) * in.w;
            int8_t *out = y + (c * oh + oy) * ow;
#ifdef ALM_ARRAY
            // m[j]: the largest of column j over the k rows of the window
            _Alignas(4) int8_t m[NN_MAX_ROW];
            int j = 0;

            for (; j + 4 <= cols; j += 4) {
                uint32_t v = nn_load(top + j);

                for (int ky = 1; ky < k; ky++) {
                    v = nn_max4(v, nn_load(top + ky * in.w + j));
                }
                nn_put_word(m + j, v);
            }
            // the last columns one at a time, so no load passes the picture
            for (; j < cols; j++) {
                int8_t v = top[j];

                for (int ky = 1; ky < k; ky++) {
                    if (top[ky * in.w + j] > v) {
                        v = top[ky * in.w + j];
                    }
                }
                m[j] = v;
            }
            for (int ox = 0; ox < ow; ox++) {
                int8_t v = m[ox * k];

                for (int kx = 1; kx < k; kx++) {
                    if (m[ox * k + kx] > v) {
                        v = m[ox * k + kx];
                    }
                }
                out[ox] = v;
            }
#else
            for (int ox = 0; ox < ow; ox++) {
                int8_t v = top[ox * k];

                for (int ky = 0; ky < k; ky++) {
                    for (int kx = 0; kx < k; kx++) {
                        int8_t t = top[ky * in.w + ox * k + kx];

                        if (t > v) {
                            v = t;
                        }
                    }
                }
                out[ox] = v;
            }
#endif
        }
    }
    for (int i = in.c * oh * ow; i < nn_pad4(in.c * oh * ow); i++) {
        y[i] = 0;
    }
}

/*
    The dense layer: a matrix of int8 weights times an int8 vector, plus the
    bias, requantized to int8. The array form sends three rows at a time
    through `dotm` and one row three words at a time through `dotv`.
*/

#include <stdint.h>

#include "nn.h"
#ifdef ALM_ARRAY
#include "array.h"
#endif

#ifdef ALM_ARRAY

/* The Array Form

   For `dotm`, register w(i) holds a word of row i and every x holds the
   same word of the vector; each row's sum goes to its own register. For
   `dotv`, w0-w2 hold three words of one row and x0-x2 the three words of
   the vector under them; all twelve products go to one sum. Past the end
   of a row, the w registers hold 0. */

static void array_rows3(const int8_t *w, int stride, const int8_t *x,
                        int words, int32_t sum[3])
{
    const int8_t *w0 = w;
    const int8_t *w1 = w0 + stride;
    const int8_t *w2 = w1 + stride;

    for (int k = 0; k < words; k++) {
        uint32_t xk = nn_word(x + 4 * k);

        __builtin_alm_array_set(ALM_X0, xk);
        __builtin_alm_array_set(ALM_X1, xk);
        __builtin_alm_array_set(ALM_X2, xk);
        __builtin_alm_array_set(ALM_W0, nn_word(w0 + 4 * k));
        __builtin_alm_array_set(ALM_W1, nn_word(w1 + 4 * k));
        __builtin_alm_array_set(ALM_W2, nn_word(w2 + 4 * k));
        __builtin_alm_dotm(sum, sum);
    }
}

static int32_t array_row(const int8_t *w, const int8_t *x, int words,
                         int32_t sum)
{
    int k = 0;

    for (; k + 3 <= words; k += 3) {
        __builtin_alm_array_set(ALM_W0, nn_word(w + 4 * k));
        __builtin_alm_array_set(ALM_W1, nn_word(w + 4 * k + 4));
        __builtin_alm_array_set(ALM_W2, nn_word(w + 4 * k + 8));
        __builtin_alm_array_set(ALM_X0, nn_word(x + 4 * k));
        __builtin_alm_array_set(ALM_X1, nn_word(x + 4 * k + 4));
        __builtin_alm_array_set(ALM_X2, nn_word(x + 4 * k + 8));
        sum = __builtin_alm_dotv(sum);
    }
    if (k < words) {
        // one or two words are left; the x under a zero w does not count
        __builtin_alm_array_set(ALM_W0, nn_word(w + 4 * k));
        __builtin_alm_array_set(ALM_X0, nn_word(x + 4 * k));
        if (k + 1 < words) {
            __builtin_alm_array_set(ALM_W1, nn_word(w + 4 * k + 4));
            __builtin_alm_array_set(ALM_X1, nn_word(x + 4 * k + 4));
        } else {
            __builtin_alm_array_set(ALM_W1, 0);
        }
        __builtin_alm_array_set(ALM_W2, 0);
        sum = __builtin_alm_dotv(sum);
    }
    return sum;
}

void nn_matvec(const int8_t *w, const int32_t *bias, nn_scale_t scale,
               const int8_t *x, int n, int8_t *y, int rows, int step)
{
    int stride = nn_pad4(n);
    int words = stride / 4;
    int i = 0;

    for (; i + 3 <= rows; i += 3) {
        int32_t sum[3] = { bias[i], bias[i + 1], bias[i + 2] };

        array_rows3(w + i * stride, stride, x, words, sum);
        y[i * step] = nn_requant(sum[0], scale);
        y[(i + 1) * step] = nn_requant(sum[1], scale);
        y[(i + 2) * step] = nn_requant(sum[2], scale);
    }
    for (; i < rows; i++) {
        y[i * step] = nn_requant(array_row(w + i * stride, x, words, bias[i]), scale);
    }
}

void nn_dense(const int8_t *w, const int32_t *bias, nn_scale_t scale,
              const int8_t *x, int n_in, int8_t *y, int n_out)
{
    nn_matvec(w, bias, scale, x, n_in, y, n_out, 1);
    for (int i = n_out; i < nn_pad4(n_out); i++) {
        y[i] = 0;
    }
}

#else

/* The Plain Form */

void nn_dense(const int8_t *w, const int32_t *bias, nn_scale_t scale,
              const int8_t *x, int n_in, int8_t *y, int n_out)
{
    int stride = nn_pad4(n_in);

    for (int i = 0; i < n_out; i++) {
        const int8_t *row = w + i * stride;
        int32_t sum = bias[i];

        for (int j = 0; j < n_in; j++) {
            sum += row[j] * x[j];
        }
        y[i] = nn_requant(sum, scale);
    }
    for (int i = n_out; i < nn_pad4(n_out); i++) {
        y[i] = 0;
    }
}

#endif

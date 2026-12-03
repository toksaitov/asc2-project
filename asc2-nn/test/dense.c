/*
    The dense layer on random shapes and scales, and on the largest sums
    that nn.h allows: 65535 inputs to one row and to three rows, with the
    largest bias.
*/

#include <stdint.h>

#include "nn.h"
#include "test.h"

#define MAX_ROWS 40

_Alignas(4) static int8_t w[NN_PAD4(NN_MAX_IN)];
_Alignas(4) static int8_t x[NN_PAD4(NN_MAX_IN)];
_Alignas(4) static int8_t y[NN_PAD4(MAX_ROWS)];
static int32_t bias[MAX_ROWS];

static int shapes;

// runs the layer on what w, x and bias hold and prints y with its tail
static void run(nn_scale_t scale, int n_in, int n_out)
{
    for (int i = 0; i < NN_PAD4(MAX_ROWS); i++) {
        y[i] = 0x5a;
    }
    nn_dense(w, bias, scale, x, n_in, y, n_out);
    put_str("dense ");
    put_dec(n_in);
    put_str(" -> ");
    put_dec(n_out);
    put_char(' ');
    dump("y", y, nn_pad4(n_out));
    shapes++;
}

static void random_shape(void)
{
    int n_in = rnd_range(1, 300);
    int n_out = rnd_range(1, MAX_ROWS);
    nn_scale_t scale;

    for (int i = 0; i < n_out; i++) {
        rnd_fill(w + i * nn_pad4(n_in), n_in, -128, 127);
        bias[i] = rnd_range(-(1 << 20), 1 << 20);
    }
    rnd_fill(x, n_in, -128, 127);
    // one draw to a statement, so both machines draw in one order
    scale.mult = (int32_t) (rnd() >> 1);
    scale.mult >>= rnd_range(0, 24);
    scale.shift = rnd() % 4 == 0 ? rnd_range(0, 31) : rnd_range(20, 31);
    run(scale, n_in, n_out);
}

// one row of n inputs, each product wx * xx
static void largest(int n, int8_t wx, int8_t xx, int32_t b, nn_scale_t scale)
{
    for (int i = 0; i < n; i++) {
        w[i] = wx;
        x[i] = xx;
    }
    for (int i = n; i < nn_pad4(n); i++) {
        w[i] = 0;
        x[i] = 0;
    }
    bias[0] = b;
    run(scale, n, 1);
}

int main(void)
{
    for (int i = 0; i < 80; i++) {
        random_shape();
    }

    // 2^30 + 65535 * 2^14 = 2147467264 and -2^30 - 65535 * 16256 =
    // -2139078784, the largest sums of each sign; the third ends at -16384
    largest(NN_MAX_IN, -128, -128, NN_MAX_BIAS, (nn_scale_t) { 1, 25 });
    largest(NN_MAX_IN, -128, 127, -NN_MAX_BIAS, (nn_scale_t) { 1, 25 });
    largest(NN_MAX_IN, -128, -128, -NN_MAX_BIAS, (nn_scale_t) { 1, 8 });

    // three rows of 21844 inputs, through dotm, and the same with small
    // values so that the sums are exact in the output
    int n = 21844;

    for (int i = 0; i < 3; i++) {
        rnd_fill(w + i * n, n, -128, 127);
        bias[i] = rnd_range(-NN_MAX_BIAS, NN_MAX_BIAS);
    }
    rnd_fill(x, n, -128, 127);
    run((nn_scale_t) { 1, 24 }, n, 3);
    for (int i = 0; i < 3; i++) {
        rnd_fill(w + i * n, n, -3, 3);
        bias[i] = rnd_range(-100, 100);
    }
    rnd_fill(x, n, -3, 3);
    run((nn_scale_t) { 1, 3 }, n, 3);

    end_shapes(shapes);
    return 0;
}

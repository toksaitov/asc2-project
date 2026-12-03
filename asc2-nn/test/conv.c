/*
    The convolution on random shapes, windows of 1 x 1 to 5 x 5; on windows
    of up to three rows, which the array form keeps on the array, with any
    scale; on the picture of the table in asc2-tests; on a window of 1000
    values, near NN_MAX_WINDOW; and on sums whose rounding at shift 1
    carries into the high word.
*/

#include <stdint.h>

#include "nn.h"
#include "test.h"

#define MAX_W 16384
#define MAX_X 4096
#define MAX_Y 4096
#define MAX_OUT 16

_Alignas(4) static int8_t w[MAX_W];
_Alignas(4) static int8_t x[MAX_X];
_Alignas(4) static int8_t y[MAX_Y];
static int32_t bias[MAX_OUT];

static int shapes;

// the convolution of w, bias and x as they are, printed with its shape
static void conv(nn_shape_t in, int k, int c_out, nn_scale_t scale)
{
    int size = c_out * (in.h - k + 1) * (in.w - k + 1);

    for (int i = 0; i < MAX_Y; i++) {
        y[i] = 0x5a;
    }
    nn_conv(w, bias, scale, k, x, in, y, c_out);
    put_str("conv ");
    put_dec(in.c);
    put_char('x');
    put_dec(in.h);
    put_char('x');
    put_dec(in.w);
    put_str(" k ");
    put_dec(k);
    put_str(" -> ");
    put_dec(c_out);
    put_char(' ');
    dump("y", y, nn_pad4(size));
    shapes++;
}

// the convolution of random weights, biases and values
static void run(nn_shape_t in, int k, int c_out, nn_scale_t scale)
{
    int n = in.c * k * k;

    for (int o = 0; o < c_out; o++) {
        rnd_fill(w + o * nn_pad4(n), n, -128, 127);
        bias[o] = rnd_range(-(1 << 16), 1 << 16);
    }
    rnd_fill(x, nn_size(in), -128, 127);
    conv(in, k, c_out, scale);
}

// weights of 0, so each sum is its bias, 65535 or -65535; times 65537 it is
// 2^32 - 1, and its rounding at shift 1 carries from the low word into the
// high one
static void carry(nn_shape_t in, int k, int c_out)
{
    int n = in.c * k * k;

    for (int i = 0; i < c_out * nn_pad4(n); i++) {
        w[i] = 0;
    }
    for (int o = 0; o < c_out; o++) {
        bias[o] = o % 2 == 0 ? 65535 : -65535;
    }
    rnd_fill(x, nn_size(in), -128, 127);
    conv(in, k, c_out, (nn_scale_t) { 65537, 1 });
}

int main(void)
{
    for (int i = 0; i < 60; i++) {
        // one draw to a statement, so both machines draw in one order
        int k = rnd_range(1, 5);
        nn_shape_t in;
        nn_scale_t scale = { 0, 31 };
        int c_out;

        in.c = rnd_range(1, 4);
        in.h = rnd_range(k, 12);
        in.w = rnd_range(k, 12);
        c_out = rnd_range(1, 8);
        scale.mult = (int32_t) rnd();
        scale.mult = (int32_t) ((uint32_t) scale.mult >> rnd_range(8, 14));

        run(in, k, c_out, scale);
    }
    for (int i = 0; i < 40; i++) {
        // in.c * k of 1 to 3: 1 x 1 on one to three channels, 2 x 2 or 3 x 3
        // on one, and the shifts 0 to 31 in turn
        int c = rnd_range(1, 3);
        int k = rnd_range(1, 3);
        nn_shape_t in;
        nn_scale_t scale = { 0, 0 };
        int c_out;

        in.c = c * k <= 3 ? c : 1;
        in.h = rnd_range(k, 16);
        in.w = rnd_range(k, 16);
        c_out = rnd_range(1, 8);
        scale.shift = i % 32;
        scale.mult = (int32_t) rnd();
        scale.mult = (int32_t) ((uint32_t) scale.mult >> rnd_range(1, 31));

        run(in, k, c_out, scale);
    }
    // the convolution of the table: 16 x 16 by 3 x 3, 1 to 8
    run((nn_shape_t) { 1, 16, 16 }, 3, 8, (nn_scale_t) { 1 << 21, 31 });
    // 40 channels of 5 x 5, 1000 values in a window, and 16 outputs
    run((nn_shape_t) { 40, 7, 6 }, 5, MAX_OUT, (nn_scale_t) { 1 << 20, 31 });
    // the carry at shift 1, on the array and in windows
    carry((nn_shape_t) { 1, 5, 5 }, 3, 2);
    carry((nn_shape_t) { 2, 5, 5 }, 2, 2);

    end_shapes(shapes);
    return 0;
}

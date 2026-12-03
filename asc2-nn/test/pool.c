/*
    Max pooling on random pictures, windows of 1 x 1 to 4 x 4 and widths
    that leave columns and rows over, and on rows of NN_MAX_ROW columns.
*/

#include <stdint.h>

#include "nn.h"
#include "test.h"

#define MAX_X 8192

_Alignas(4) static int8_t x[MAX_X];
_Alignas(4) static int8_t y[MAX_X];

static int shapes;

static void run(nn_shape_t in, int k, int lo, int hi)
{
    int size = in.c * (in.h / k) * (in.w / k);

    rnd_fill(x, nn_size(in), lo, hi);
    for (int i = 0; i < MAX_X; i++) {
        y[i] = 0x5a;
    }
    nn_maxpool(x, in, k, y);
    put_str("maxpool ");
    put_dec(in.c);
    put_char('x');
    put_dec(in.h);
    put_char('x');
    put_dec(in.w);
    put_str(" k ");
    put_dec(k);
    put_char(' ');
    dump("y", y, nn_pad4(size));
    shapes++;
}

int main(void)
{
    for (int i = 0; i < 80; i++) {
        // one draw to a statement, so both machines draw in one order
        int k = rnd_range(1, 4);
        nn_shape_t in;

        in.c = rnd_range(1, 4);
        in.h = rnd_range(k, 40);
        in.w = rnd_range(k, 40);
        // a narrow range a third of the time, so windows hold equal values
        if (rnd() % 3 == 0) {
            run(in, k, -128, -120);
        } else {
            run(in, k, -128, 127);
        }
    }
    // the widest rows, with a column over and with none
    run((nn_shape_t) { 2, 3, NN_MAX_ROW }, 3, -128, 127);
    run((nn_shape_t) { 1, 4, NN_MAX_ROW }, 2, -128, 127);

    end_shapes(shapes);
    return 0;
}

/*
    argmax on random vectors of 1 to 70 values, on narrow ranges that give
    ties, on vectors of one value and on vectors that hold only -128.
*/

#include <stdint.h>

#include "nn.h"
#include "test.h"

#define N 70

_Alignas(4) static int8_t x[NN_PAD4(N)];

static int shapes;

static void run(int n)
{
    int i = nn_argmax(x, n);

    put_str("argmax ");
    put_dec(n);
    put_char(' ');
    put_dec(i);
    put_char(' ');
    dump("x", x, n);
    shapes++;
}

int main(void)
{
    for (int i = 0; i < 120; i++) {
        // one draw to a statement, so both machines draw in one order
        int n = rnd_range(1, N);
        int lo = rnd_range(-128, 127);
        int hi = lo;

        // a range of 1 to 4 values half of the time, which gives ties
        if (rnd() % 2 == 0) {
            hi = lo + rnd_range(0, 3);
        } else {
            hi = rnd_range(lo, 127);
        }
        if (hi > 127) {
            hi = 127;
        }
        rnd_fill(x, n, lo, hi);
        run(n);
    }
    // all -128, then -128 with the largest value in the last place, which a
    // vector of n % 4 != 0 holds past its last word
    for (int n = 1; n <= 9; n++) {
        for (int i = 0; i < n; i++) {
            x[i] = -128;
        }
        for (int i = n; i < nn_pad4(n); i++) {
            x[i] = 0;
        }
        run(n);
        x[n - 1] = -127;
        run(n);
    }

    end_shapes(shapes);
    return 0;
}

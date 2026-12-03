/*
    Requantization on its boundaries and on random sums and scales; the
    array form's nn_rescale against nn_requant on every shift; ReLU, and the
    clamp of int32 values to int8.
*/

#include <stdint.h>

#include "nn.h"
#include "test.h"

// The machine runs nn_rescale of array.h in both forms; the host prints
// the bytes of nn_requant, so check.sh compares the two.
#ifdef __alm__
#include "array.h"
#else
#define nn_rescale nn_requant
#endif

#define N 61

_Alignas(4) static int8_t x[NN_PAD4(N)];
_Alignas(4) static int8_t y[NN_PAD4(N)];
static int32_t v[N];

static int shapes;

// one requantization, printed as "requant SUM MULT SHIFT -> HEX"
static void requant(int32_t sum, int32_t mult, int32_t shift)
{
    int8_t r = nn_requant(sum, (nn_scale_t) { mult, shift });

    put_str("requant ");
    put_hex((uint32_t) sum);
    put_char(' ');
    put_hex((uint32_t) mult);
    put_char(' ');
    put_dec(shift);
    put_char(' ');
    dump("->", &r, 1);
    shapes++;
}

// one nn_rescale, printed as "rescale SUM MULT SHIFT -> HEX"; a sum or a
// multiplier out of its range is skipped
static void rescale(int64_t sum, int64_t mult, int32_t shift)
{
    int8_t r;

    if (sum < INT32_MIN || sum > INT32_MAX || mult < 0 || mult > INT32_MAX) {
        return;
    }
    r = nn_rescale((int32_t) sum, (nn_scale_t) { (int32_t) mult, shift });
    put_str("rescale ");
    put_hex((uint32_t) sum);
    put_char(' ');
    put_hex((uint32_t) mult);
    put_char(' ');
    put_dec(shift);
    put_char(' ');
    dump("->", &r, 1);
    shapes++;
}

// sum, its neighbours and their negatives
static void around(int64_t sum, int64_t mult, int32_t shift)
{
    for (int d = -1; d <= 1; d++) {
        rescale(sum + d, mult, shift);
        rescale(-sum + d, mult, shift);
    }
}

// nn_rescale on every shift: ties of 0.5, 1.5, 127.5 and 128.5 with the
// product split between the sum and the multiplier in three ways; products
// of (q + 1) * 2^32 - 2^(shift - 1), whose rounding carries from the low
// word into the high one, and at shift 1, where the sum cannot hold that,
// 65535 * 65537 = 2^32 - 1; the largest values; and random ones
static void rescale_shifts(void)
{
    static const int64_t odd[] = { 1, 3, 255, 257 };

    for (int s = 0; s < 32; s++) {
        for (int i = 0; s > 0 && i < 4; i++) {
            int j[3] = { 0, (s - 1) / 2, s - 1 };

            for (int m = 0; m < 3; m++) {
                around(odd[i] << (s - 1 - j[m]), (int64_t) 1 << j[m], s);
            }
        }
        for (int q = 0; s > 0 && q < 3; q++) {
            around((((int64_t) q + 1) << (33 - s)) - 1, (int64_t) 1 << (s - 1), s);
        }
        if (s == 1) {
            around(65535, 65537, 1);
        }
        rescale(INT32_MIN, INT32_MAX, s);
        rescale(INT32_MAX, INT32_MAX, s);
        rescale(INT32_MIN, 1, s);
        rescale(INT32_MIN, 0, s);
        for (int i = 0; i < 8; i++) {
            // one draw to a statement, so both machines draw in one order
            int32_t sum = (int32_t) rnd();
            int32_t mult = (int32_t) (rnd() >> 1);

            sum >>= rnd_range(0, 31);
            mult >>= rnd_range(0, 30);
            rescale(sum, mult, s);
        }
    }
}

int main(void)
{
    // shift 0: no rounding, the clamp alone
    requant(127, 1, 0);
    requant(128, 1, 0);
    requant(-128, 1, 0);
    requant(-129, 1, 0);
    // ties, half away from zero: 2.5 -> 3, -2.5 -> -3, 1.5 -> 2, -1.5 -> -2
    requant(5, 1 << 30, 31);
    requant(-5, 1 << 30, 31);
    requant(3, 1 << 30, 31);
    requant(-3, 1 << 30, 31);
    // near a half: 2.4999 -> 2, -2.4999 -> -2, -2.5001 -> -3
    requant(5 * 4096 - 1, 1 << 18, 31);
    requant(-(5 * 4096 - 1), 1 << 18, 31);
    requant(-5 * 4096 - 1, 1 << 18, 31);
    // the largest products and the largest shift
    requant(INT32_MAX, INT32_MAX, 31);
    requant(INT32_MIN, INT32_MAX, 31);
    requant(INT32_MAX, INT32_MAX, 0);
    requant(INT32_MIN, INT32_MAX, 0);
    requant(INT32_MIN, 1, 31);
    requant(INT32_MAX, 1, 31);
    requant(-(1 << 30), 1, 31);
    requant(1 << 30, 1, 31);
    // a multiplier of 0
    requant(INT32_MIN, 0, 0);
    requant(12345, 0, 7);

    // any sum and scale, which mostly clamp, then sums and scales whose
    // results are mostly within -256..256
    for (int i = 0; i < 100; i++) {
        // one draw to a statement, so both machines draw in one order
        int32_t sum = (int32_t) rnd();
        int32_t mult = (int32_t) (rnd() >> 1);
        int32_t shift = rnd_range(0, 31);

        sum >>= rnd_range(0, 31);
        mult >>= rnd_range(0, 30);
        requant(sum, mult, shift);
    }
    for (int i = 0; i < 100; i++) {
        int32_t sum = rnd_range(-(1 << 20), 1 << 20);
        int32_t shift = rnd_range(13, 31);
        int32_t mult = rnd_range(1, 1 << (shift - 12));

        requant(sum, mult, shift);
    }
    rescale_shifts();

    // ReLU on every int8 value, in groups of N
    for (int lo = -128; lo < 128; lo += N) {
        int n = 128 - lo < N ? 128 - lo : N;

        for (int i = 0; i < n; i++) {
            x[i] = (int8_t) (lo + i);
        }
        nn_relu(x, n);
        put_str("relu ");
        put_dec(n);
        put_char(' ');
        dump("x", x, n);
        shapes++;
    }

    // the clamp on its edges and on random values, with the tail
    for (int n = 1; n <= N; n += 6) {
        for (int i = 0; i < n; i++) {
            int32_t r = (int32_t) rnd();

            v[i] = r >> rnd_range(0, 31);
        }
        v[0] = INT32_MIN;
        if (n > 4) {
            v[1] = INT32_MAX;
            v[2] = -129;
            v[3] = 128;
            v[4] = -128;
        }
        for (int i = 0; i < NN_PAD4(N); i++) {
            y[i] = 0x5a;
        }
        nn_saturate(v, y, n);
        put_str("saturate ");
        put_dec(n);
        put_char(' ');
        dump("y", y, nn_pad4(n));
        shapes++;
    }

    end_shapes(shapes);
    return 0;
}

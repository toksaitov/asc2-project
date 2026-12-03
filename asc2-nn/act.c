/*
    Requantization and the activations: the int32 sum of a layer back to
    int8, ReLU in place, and the clamp of int32 values to int8.
*/

#include <stdint.h>

#include "nn.h"
#ifdef ALM_ARRAY
#include "array.h"
#endif

/* Requantization

   The product of a sum and a multiplier needs 62 bits. The rounding adds
   half of the divisor to the magnitude, shifts it and puts the sign back,
   so -2.5 rounds as 2.5 does. */

int8_t nn_requant(int32_t sum, nn_scale_t scale)
{
    int64_t p = (int64_t) sum * scale.mult;
    int64_t r = p;

    if (scale.shift > 0) {
        uint64_t m = p < 0 ? -(uint64_t) p : (uint64_t) p;

        m = (m + ((uint64_t) 1 << (scale.shift - 1))) >> scale.shift;
        r = p < 0 ? -(int64_t) m : (int64_t) m;
    }
#ifdef ALM_ARRAY
    // ssat takes an int32; anything beyond it saturates the same way
    if (r > INT32_MAX) {
        r = INT32_MAX;
    } else if (r < INT32_MIN) {
        r = INT32_MIN;
    }
    return (int8_t) __builtin_alm_ssat((int32_t) r);
#else
    if (r > 127) {
        return 127;
    }
    if (r < -128) {
        return -128;
    }
    return (int8_t) r;
#endif
}

/* Activations */

void nn_relu(int8_t *x, int n)
{
    for (int i = 0; i < n; i++) {
#ifdef ALM_ARRAY
        x[i] = (int8_t) __builtin_alm_usat(x[i]);
#else
        if (x[i] < 0) {
            x[i] = 0;
        }
#endif
    }
}

void nn_saturate(const int32_t *v, int8_t *y, int n)
{
    for (int i = 0; i < n; i++) {
#ifdef ALM_ARRAY
        y[i] = (int8_t) __builtin_alm_ssat(v[i]);
#else
        y[i] = v[i] > 127 ? 127 : v[i] < -128 ? -128 : (int8_t) v[i];
#endif
    }
    for (int i = n; i < nn_pad4(n); i++) {
        y[i] = 0;
    }
}

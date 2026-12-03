/*
    argmax: the index of the largest of n int8 values, the first of equal
    ones. The array form finds the largest value four lanes at a time in a
    register, then the first index that holds it.
*/

#include <stdint.h>

#include "nn.h"
#ifdef ALM_ARRAY
#include "array.h"
#endif

int nn_argmax(const int8_t *x, int n)
{
#ifdef ALM_ARRAY
    uint32_t v = NN_HIGH; // -128 in every lane
    int words = n / 4;
    int8_t best;

    for (int i = 0; i < words; i++) {
        v = nn_max4(v, nn_word(x + 4 * i));
    }
    // the largest of the four lanes, then of the values past the last word,
    // which are fewer than four and are followed by the zero tail
    best = (int8_t) v;
    for (int s = 8; s < 32; s += 8) {
        if ((int8_t) (v >> s) > best) {
            best = (int8_t) (v >> s);
        }
    }
    for (int i = 4 * words; i < n; i++) {
        if (x[i] > best) {
            best = x[i];
        }
    }
    for (int i = 0; i < n; i++) {
        if (x[i] == best) {
            return i;
        }
    }
    return 0;
#else
    int best = 0;

    for (int i = 1; i < n; i++) {
        if (x[i] > x[best]) {
            best = i;
        }
    }
    return best;
#endif
}

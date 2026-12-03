/*
    The convolutional digit recognizer: the int8 model of model/train.py
    --conv on the test pictures of model/weights.c. Prints the answer for
    each picture and the count right, the text of model/conv_expected.txt.
*/

#include <stdint.h>

#include "nn.h"
#include "out.h"
#include "weights.h"
#include "conv_weights.h"

/* The Network

   A convolution of CONV_K x CONV_K windows from the picture to
   CONV_CHANNELS channels of CONV_OUT by CONV_OUT, ReLU, max pooling of
   CONV_POOL x CONV_POOL windows to CONV_POOLED by CONV_POOLED, and one
   dense layer from those CONV_FEATURES values, channel by channel, to the
   ten digits. The answer is the digit of the largest output, the lowest on
   a tie. Each tensor starts at a multiple of 4 and is padded as nn.h asks. */

#define CONV_MAPS (CONV_CHANNELS * CONV_OUT * CONV_OUT)

_Alignas(4) static int8_t maps[NN_PAD4(CONV_MAPS)];
_Alignas(4) static int8_t features[NN_PAD4(CONV_FEATURES)];
_Alignas(4) static int8_t scores[NN_PAD4(CONV_CLASSES)];

static int read_digit(const int8_t *picture)
{
    static const nn_scale_t l1 = { CONV_L1_MULT, CONV_L1_SHIFT };
    static const nn_scale_t l2 = { CONV_L2_MULT, CONV_L2_SHIFT };
    static const nn_shape_t in = { 1, DIGITS_SIDE, DIGITS_SIDE };
    static const nn_shape_t out = { CONV_CHANNELS, CONV_OUT, CONV_OUT };

    nn_conv(conv_l1_weights, conv_l1_bias, l1, CONV_K,
            picture, in, maps, CONV_CHANNELS);
    nn_relu(maps, CONV_MAPS);
    nn_maxpool(maps, out, CONV_POOL, features);
    nn_dense(conv_l2_weights, conv_l2_bias, l2,
             features, CONV_FEATURES, scores, CONV_CLASSES);

    return nn_argmax(scores, CONV_CLASSES);
}

int main(void)
{
    int right = 0;

    for (int i = 0; i < DIGITS_TESTS; i++) {
        int digit = digits_test_labels[i];
        int answer = read_digit(digits_tests[i]);

        put_str("picture ");
        put_dec(i);
        put_str(": digit ");
        put_dec(digit);
        put_str(", read ");
        put_dec(answer);
        put_char('\n');
        if (answer == digit) {
            right++;
        }
    }

    put_str("right: ");
    put_dec(right);
    put_str(" of ");
    put_dec(DIGITS_TESTS);
    put_char('\n');
    return 0;
}

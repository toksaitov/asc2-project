/*
    The digit recognizer: the int8 model of model/train.py on the test
    pictures built into the program. Prints the answer for each picture and
    the count right, the text of model/expected.txt.
*/

#include <stdint.h>

#include "nn.h"
#include "out.h"
#include "weights.h"

/* The Network

   Three dense layers, 256 inputs to 64, 64 to 32 and 32 to the ten digits,
   with ReLU after the first two. The answer is the digit of the largest
   output, the lowest on a tie. Each vector starts at a multiple of 4, as
   nn.h asks; the sizes are multiples of 4, so no vector has a tail. */

_Alignas(4) static int8_t hidden1[DIGITS_HIDDEN1];
_Alignas(4) static int8_t hidden2[DIGITS_HIDDEN2];
_Alignas(4) static int8_t scores[NN_PAD4(DIGITS_CLASSES)];

static int read_digit(const int8_t *picture)
{
    static const nn_scale_t l1 = { DIGITS_L1_MULT, DIGITS_L1_SHIFT };
    static const nn_scale_t l2 = { DIGITS_L2_MULT, DIGITS_L2_SHIFT };
    static const nn_scale_t l3 = { DIGITS_L3_MULT, DIGITS_L3_SHIFT };

    nn_dense(digits_l1_weights, digits_l1_bias, l1,
             picture, DIGITS_INPUTS, hidden1, DIGITS_HIDDEN1);
    nn_relu(hidden1, DIGITS_HIDDEN1);
    nn_dense(digits_l2_weights, digits_l2_bias, l2,
             hidden1, DIGITS_HIDDEN1, hidden2, DIGITS_HIDDEN2);
    nn_relu(hidden2, DIGITS_HIDDEN2);
    nn_dense(digits_l3_weights, digits_l3_bias, l3,
             hidden2, DIGITS_HIDDEN2, scores, DIGITS_CLASSES);

    return nn_argmax(scores, DIGITS_CLASSES);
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

// The int8 model of the digit recognizer, written by model/train.py: do not edit

#ifndef DIGITS_WEIGHTS_H
#define DIGITS_WEIGHTS_H

#include <stdint.h>

#define DIGITS_SIDE     16  // a picture is DIGITS_SIDE by DIGITS_SIDE bytes, 0 to 127
#define DIGITS_INPUTS   256 // the bytes of a picture, row by row
#define DIGITS_HIDDEN1  64  // the outputs of layer 1
#define DIGITS_HIDDEN2  32  // the outputs of layer 2
#define DIGITS_CLASSES  10  // the outputs of layer 3, one for each digit
#define DIGITS_TESTS    20  // the test pictures

// The scale of each layer: the sum times MULT, shifted right by SHIFT
#define DIGITS_L1_MULT   1172404
#define DIGITS_L1_SHIFT  31
#define DIGITS_L2_MULT   6416281
#define DIGITS_L2_SHIFT  31
#define DIGITS_L3_MULT   8707590
#define DIGITS_L3_SHIFT  31

// The weights of a layer, a row of its inputs for each output, then its biases
extern const int8_t digits_l1_weights[64 * 256];
extern const int32_t digits_l1_bias[64];
extern const int8_t digits_l2_weights[32 * 64];
extern const int32_t digits_l2_bias[32];
extern const int8_t digits_l3_weights[10 * 32];
extern const int32_t digits_l3_bias[10];

// The test pictures and their digits
extern const int8_t digits_tests[DIGITS_TESTS][DIGITS_INPUTS];
extern const uint8_t digits_test_labels[DIGITS_TESTS];

#endif

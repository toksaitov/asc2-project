// The int8 model of the convolutional digit recognizer, written by
// model/train.py --conv: do not edit

#ifndef CONV_WEIGHTS_H
#define CONV_WEIGHTS_H

#include <stdint.h>

#define CONV_K          5   // a window of the convolution is CONV_K by CONV_K
#define CONV_CHANNELS   16  // the channels of the convolution's output
#define CONV_OUT        12  // a channel of it is CONV_OUT by CONV_OUT
#define CONV_POOL       2   // a window of max pooling is CONV_POOL by CONV_POOL
#define CONV_POOLED     6   // a channel after pooling is CONV_POOLED by CONV_POOLED
#define CONV_FEATURES   576 // the inputs of the dense layer, channel by channel
#define CONV_CLASSES    10  // the outputs of the dense layer, one for each digit

// The scale of each layer: the sum times MULT, shifted right by SHIFT
#define CONV_L1_MULT     3758637
#define CONV_L1_SHIFT    31
#define CONV_L2_MULT     1592596
#define CONV_L2_SHIFT    31

// Layer 1, the convolution: a row of CONV_K * CONV_K weights for each
// channel, row by row, padded with zeros to a multiple of 4 as nn.h asks;
// layer 2, the dense layer: a row of CONV_FEATURES for each digit
extern const int8_t conv_l1_weights[16 * 28];
extern const int32_t conv_l1_bias[16];
extern const int8_t conv_l2_weights[10 * 576];
extern const int32_t conv_l2_bias[10];

#endif

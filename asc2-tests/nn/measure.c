/*
    One unit of work of asc2-nn, called by itself for the inference suite
    to count its cost: JOB 1 is the first dense layer of digits, JOB 2 a
    convolution, JOB 3 the whole of digits on one picture and JOB 4 the
    whole of digits_conv on one picture.
    Prints a sum of the output, which the build on this computer must
    print too.
*/

#include <stdint.h>

#include "nn.h"
#include "out.h"
#include "weights.h"
#include "conv_weights.h"

#ifndef JOB
#define JOB 1
#endif

/* The Count

   `measure` prints '[', empties the instruction cache, calls the job and
   prints ']'. The suite counts the job alone, named NAME_job here, from the
   fetch of its first instruction to its `ret`, the last instruction to
   retire before the CPU fetches `measure_return` in start.s: the job's own
   frame of `lr` and `fp` and its return are in the count, the call and the
   marks are not. The job starts with an empty instruction cache, so the
   count holds the fetches that fill the cache once. The marks only frame
   the run on the console. */

#ifdef __alm__
// Empties the instruction cache and calls the job between the marks (start.s)
void measure(void (*job)(void));
#else
static void measure(void (*job)(void))
{
    put_char('[');
    job();
    put_char(']');
}
#endif

/* The Jobs

   Every job reads the first test picture of digits. The convolution of
   JOB 2 takes it as one channel of DIGITS_SIDE by DIGITS_SIDE to
   FILTER_OUT channels by windows of 3 x 3; its weights and bias are drawn
   by a fixed generator, the same on the machine and on this computer. */

#define FILTER_K    3
#define FILTER_OUT  8
#define FILTER_SIDE (DIGITS_SIDE - FILTER_K + 1)
#define FILTER_ROW  NN_PAD4(FILTER_K * FILTER_K)
#define CONV_MAPS   (CONV_CHANNELS * CONV_OUT * CONV_OUT)

_Alignas(4) static int8_t hidden1[DIGITS_HIDDEN1];
_Alignas(4) static int8_t hidden2[DIGITS_HIDDEN2];
_Alignas(4) static int8_t scores[NN_PAD4(DIGITS_CLASSES)];
_Alignas(4) static int8_t conv_weights[FILTER_OUT * FILTER_ROW];
_Alignas(4) static int8_t conv_out[NN_PAD4(FILTER_OUT * FILTER_SIDE * FILTER_SIDE)];
_Alignas(4) static int8_t maps[NN_PAD4(CONV_MAPS)];
_Alignas(4) static int8_t features[NN_PAD4(CONV_FEATURES)];
static int32_t conv_bias[FILTER_OUT];

static const nn_scale_t l1 = { DIGITS_L1_MULT, DIGITS_L1_SHIFT };
static const nn_scale_t l2 = { DIGITS_L2_MULT, DIGITS_L2_SHIFT };
static const nn_scale_t l3 = { DIGITS_L3_MULT, DIGITS_L3_SHIFT };
static const nn_scale_t conv_scale = { 1 << 21, 31 };
static const nn_scale_t conv_l1 = { CONV_L1_MULT, CONV_L1_SHIFT };
static const nn_scale_t conv_l2 = { CONV_L2_MULT, CONV_L2_SHIFT };

static uint32_t seed = 20261130;

// A linear congruential generator: the high byte of the next state
static int8_t draw(void)
{
    seed = seed * 1664525 + 1013904223;
    return (int8_t)(seed >> 24);
}

static void conv_setup(void)
{
    for (int o = 0; o < FILTER_OUT; o++) {
        for (int j = 0; j < FILTER_K * FILTER_K; j++) {
            conv_weights[o * FILTER_ROW + j] = draw();
        }
        conv_bias[o] = draw() * 64;
    }
}

static int answer;

static void dense_job(void)
{
    nn_dense(digits_l1_weights, digits_l1_bias, l1,
             digits_tests[0], DIGITS_INPUTS, hidden1, DIGITS_HIDDEN1);
}

static void conv_job(void)
{
    nn_shape_t in = { 1, DIGITS_SIDE, DIGITS_SIDE };

    nn_conv(conv_weights, conv_bias, conv_scale, FILTER_K,
            digits_tests[0], in, conv_out, FILTER_OUT);
}

// The network of digits/digits.c
static void picture_job(void)
{
    nn_dense(digits_l1_weights, digits_l1_bias, l1,
             digits_tests[0], DIGITS_INPUTS, hidden1, DIGITS_HIDDEN1);
    nn_relu(hidden1, DIGITS_HIDDEN1);
    nn_dense(digits_l2_weights, digits_l2_bias, l2,
             hidden1, DIGITS_HIDDEN1, hidden2, DIGITS_HIDDEN2);
    nn_relu(hidden2, DIGITS_HIDDEN2);
    nn_dense(digits_l3_weights, digits_l3_bias, l3,
             hidden2, DIGITS_HIDDEN2, scores, DIGITS_CLASSES);
    answer = nn_argmax(scores, DIGITS_CLASSES);
}

// The network of digits/digits_conv.c
static void convnet_job(void)
{
    nn_shape_t in = { 1, DIGITS_SIDE, DIGITS_SIDE };
    nn_shape_t out = { CONV_CHANNELS, CONV_OUT, CONV_OUT };

    nn_conv(conv_l1_weights, conv_l1_bias, conv_l1, CONV_K,
            digits_tests[0], in, maps, CONV_CHANNELS);
    nn_relu(maps, CONV_MAPS);
    nn_maxpool(maps, out, CONV_POOL, features);
    nn_dense(conv_l2_weights, conv_l2_bias, conv_l2,
             features, CONV_FEATURES, scores, CONV_CLASSES);
    answer = nn_argmax(scores, CONV_CLASSES);
}

static uint32_t sum_of(const int8_t *x, int n)
{
    uint32_t sum = 0;

    for (int i = 0; i < n; i++) {
        sum = sum * 31 + (uint8_t)x[i];
    }
    return sum;
}

int main(void)
{
    if (JOB == 1) {
        measure(dense_job);
    } else if (JOB == 2) {
        conv_setup();
        measure(conv_job);
    } else if (JOB == 3) {
        measure(picture_job);
    } else {
        measure(convnet_job);
    }
    put_char('\n');

    if (JOB == 1) {
        show("dense", sum_of(hidden1, DIGITS_HIDDEN1));
    } else if (JOB == 2) {
        show("conv", sum_of(conv_out, FILTER_OUT * FILTER_SIDE * FILTER_SIDE));
    } else if (JOB == 3) {
        show("picture", sum_of(scores, DIGITS_CLASSES));
        show("answer", answer);
    } else {
        show("convnet", sum_of(scores, CONV_CLASSES));
        show("answer", answer);
    }
    return 0;
}

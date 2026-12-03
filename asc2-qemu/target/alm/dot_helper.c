/*
 * The dot-product unit of the Alm CPU: mfa, mta, dotv, dotm, learn, xsh,
 * ssat, usat and dot4, as `asc.h` computes them, bit for bit. `test/dot/`
 * compares each helper with the function of `asc.h`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "exec/helper-proto.h"

#define ALM_DOT_REG_X0 4 // `w0` to `w3` are 0 to 3, `x0` to `x3` are 4 to 7

/* Lanes */

/*
 * The sum of the four products of the signed bytes of `a` and of `b`, lane
 * by lane: the step under `dot4` and under every row of the array. It lies
 * from 4 * 127 * -128 to 4 * -128 * -128, far inside an `int32_t`.
 */
static int32_t alm_dot_lanes(uint32_t a, uint32_t b)
{
    int32_t sum = 0;

    for (int i = 0; i < 4; i++) {
        int8_t byte_a = (int8_t)(a >> (8 * i));
        int8_t byte_b = (int8_t)(b >> (8 * i));

        sum += (int32_t)byte_a * (int32_t)byte_b;
    }
    return sum;
}

/* Instructions on the General Registers */

uint32_t HELPER(dot4)(uint32_t src1, uint32_t src2, uint32_t acc)
{
    return acc + (uint32_t)alm_dot_lanes(src1, src2);
}

/* The nearest value from -128 to 127: the sum of a neuron as a byte. */
uint32_t HELPER(ssat)(uint32_t val)
{
    int32_t sval = (int32_t)val;

    if (sval < -128) {
        sval = -128;
    } else if (sval > 127) {
        sval = 127;
    }
    return (uint32_t)sval;
}

/* The nearest value from 0 to 127: the rule of a rectified linear unit. */
uint32_t HELPER(usat)(uint32_t val)
{
    int32_t sval = (int32_t)val;

    if (sval < 0) {
        sval = 0;
    } else if (sval > 127) {
        sval = 127;
    }
    return (uint32_t)sval;
}

/* Instructions on the Array */

/*
 * Each of the six helpers below sets `dot_used`. A kernel of Alm learns
 * that a task uses the array from the privileged exception of its first
 * such instruction (`arch/alm/kernel/array.c`), and from then on saves the
 * registers of the array for it. In user mode QEMU is the kernel and
 * nothing traps, so the mark tells it the same; system mode does not read
 * it. `dot4`, `ssat` and `usat` use no register of the array.
 */

/* The translation lets through only a row that the array has. */
static uint32_t *alm_dot_reg(CPUAlmState *env, uint32_t dot_reg)
{
    assert(dot_reg < 2 * ALM_DOT_REG_X0 &&
           dot_reg % ALM_DOT_REG_X0 < ALM_DOT_ROWS);

    if (dot_reg < ALM_DOT_REG_X0) {
        return &env->dot_w[dot_reg];
    }
    return &env->dot_x[dot_reg - ALM_DOT_REG_X0];
}

static int32_t alm_dot_row(CPUAlmState *env, int row)
{
    return alm_dot_lanes(env->dot_w[row], env->dot_x[row]);
}

uint32_t HELPER(mfa)(CPUAlmState *env, uint32_t dot_reg)
{
    env->dot_used = true;
    return *alm_dot_reg(env, dot_reg);
}

void HELPER(mta)(CPUAlmState *env, uint32_t dot_reg, uint32_t val)
{
    env->dot_used = true;
    *alm_dot_reg(env, dot_reg) = val;
}

/* The translation sets the flags from the sum, as `cpu_dotv` does. */
uint32_t HELPER(dotv)(CPUAlmState *env, uint32_t acc)
{
    uint32_t res = acc;

    env->dot_used = true;
    for (int row = 0; row < ALM_DOT_ROWS; row++) {
        res += (uint32_t)alm_dot_row(env, row);
    }
    return res;
}

/* The translation lets through only a B that leaves the last row an r7. */
void HELPER(dotm)(CPUAlmState *env, uint32_t reg)
{
    assert(reg + ALM_DOT_ROWS <= ARRAY_SIZE(env->r));

    env->dot_used = true;
    for (int row = 0; row < ALM_DOT_ROWS; row++) {
        env->r[reg + row] += (uint32_t)alm_dot_row(env, row);
    }
}

/*
 * The delta rule: byte `row` of `src` is the error of that row, and every
 * weight of the row becomes `weight + error * input / 128`, rounded to the
 * nearest and held in a signed byte. The chip computes `weight * 128 + 64
 * + error * input` and takes the bits above the low seven, which rounds
 * down; the division below rounds a negative sum down too.
 */
void HELPER(learn)(CPUAlmState *env, uint32_t src)
{
    env->dot_used = true;
    for (int row = 0; row < ALM_DOT_ROWS; row++) {
        int8_t error = (int8_t)(src >> (8 * row));
        uint32_t res = 0;

        for (int i = 0; i < 4; i++) {
            int8_t weight = (int8_t)(env->dot_w[row] >> (8 * i));
            int8_t input = (int8_t)(env->dot_x[row] >> (8 * i));
            int32_t sum = (int32_t)weight * 128 + 64 +
                          (int32_t)error * (int32_t)input;

            sum = sum >= 0 ? sum / 128 : -((127 - sum) / 128);
            if (sum < -128) {
                sum = -128;
            } else if (sum > 127) {
                sum = 127;
            }
            res |= (uint32_t)(uint8_t)sum << (8 * i);
        }
        env->dot_w[row] = res;
    }
}

/*
 * The inputs move on by one cell: the low byte of `src` enters the first
 * cell of `x0`, and the byte of the last cell of a row enters the first
 * cell of the next. The byte of the last cell of the last row is dropped.
 */
void HELPER(xsh)(CPUAlmState *env, uint32_t src)
{
    uint8_t in = (uint8_t)src;

    env->dot_used = true;
    for (int row = 0; row < ALM_DOT_ROWS; row++) {
        uint8_t out = (uint8_t)(env->dot_x[row] >> 24);

        env->dot_x[row] = (env->dot_x[row] << 8) | in;
        in = out;
    }
}

/*
 * Compares the helpers of the dot-product unit, `target/alm/dot_helper.c`,
 * with the functions of `asc.h`, the reference that the chip suite proves
 * the chip equal to, on 1000000 random operand sets per instruction.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "asc.h"

#include "qemu/osdep.h"
#include "cpu.h"
#include "exec/helper-proto.h"

#define SETS 1000000 // random operand sets for each instruction

_Static_assert(ALM_DOT_ROWS == CPU_DOT_ROWS, "the array of target/alm/cpu.h has the rows of asc.h");
_Static_assert(CPU_REG_R0 == 0, "the code of rN is N, its index in env.r");

/* Random Operands */

static uint64_t rand_state; // splitmix64, from the seed on the command line

static uint32_t rand32(void)
{
    uint64_t z = (rand_state += 0x9e3779b97f4a7c15);

    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return (uint32_t) ((z ^ (z >> 31)) >> 32);
}

// A value of any size, small as often as large, so that `ssat` and `usat` meet values both inside their ranges and outside
static uint32_t rand_val(void)
{
    int32_t val = (int32_t) rand32();

    return (uint32_t) (val >> (rand32() % 32)); // the shift keeps the sign
}

// A register of the array that the array has
static uint8_t rand_dot_reg(void)
{
    uint8_t row = (uint8_t) (rand32() % CPU_DOT_ROWS);

    return rand32() % 2 ? CPU_DOT_REG_X0 + row : CPU_DOT_REG_W0 + row;
}

static uint8_t rand_reg(void)
{
    return (uint8_t) (rand32() % 8); // `r0` to `r7`
}

/* The Two Machines */

static device_t dev;    // the reference; static, since it holds all of RAM
static CPUAlmState env; // what the helpers work on, as QEMU's CPU state

// Gives both machines the same random registers and array, and clears the use mark
static void rand_machines(void)
{
    for (uint8_t reg = 0; reg < 8; ++reg) {
        env.r[reg] = rand32();
        cpu_set_reg(&dev.cpu, reg, env.r[reg]);
    }
    for (size_t row = 0; row < CPU_DOT_ROWS; ++row) {
        env.dot_w[row] = dev.cpu.dot_w[row] = rand32();
        env.dot_x[row] = dev.cpu.dot_x[row] = rand32();
    }
    env.dot_used = false;
}

static bool same_machines(void)
{
    for (uint8_t reg = 0; reg < 8; ++reg) {
        if (env.r[reg] != cpu_get_reg(&dev.cpu, reg)) {
            return false;
        }
    }

    return memcmp(env.dot_w, dev.cpu.dot_w, sizeof(env.dot_w)) == 0 &&
           memcmp(env.dot_x, dev.cpu.dot_x, sizeof(env.dot_x)) == 0;
}

/* The Instructions */

/*
    Each runs one instruction on both machines with random operands. For
    the helpers it also does the part of the translation: it reads the
    source registers and writes a returned value to the destination.
*/

static void run_mfa(void)
{
    uint8_t dot_reg = rand_dot_reg();
    uint8_t reg = rand_reg();

    cpu_mfa(&dev, dot_reg, reg);
    env.r[reg] = helper_mfa(&env, dot_reg);
}

static void run_mta(void)
{
    uint8_t dot_reg = rand_dot_reg();
    uint32_t val = rand32();

    cpu_mta(&dev, val, dot_reg);
    helper_mta(&env, dot_reg, val);
}

static void run_dotv(void)
{
    uint8_t reg = rand_reg();

    cpu_dotv(&dev, reg);
    env.r[reg] = helper_dotv(&env, env.r[reg]);
}

static void run_dotm(void)
{
    uint8_t reg = (uint8_t) (rand32() % (8 - CPU_DOT_ROWS + 1)); // the decoder lets through only a register that leaves the last row an `r7`

    cpu_dotm(&dev, reg);
    helper_dotm(&env, reg);
}

static void run_learn(void)
{
    uint32_t val = rand32();

    cpu_learn(&dev, val);
    helper_learn(&env, val);
}

static void run_xsh(void)
{
    uint32_t val = rand32();

    cpu_xsh(&dev, val);
    helper_xsh(&env, val);
}

static void run_ssat(void)
{
    uint8_t reg = rand_reg();

    env.r[reg] = rand_val();
    cpu_set_reg(&dev.cpu, reg, env.r[reg]);

    cpu_ssat(&dev, reg);
    env.r[reg] = helper_ssat(env.r[reg]);
}

static void run_usat(void)
{
    uint8_t reg = rand_reg();

    env.r[reg] = rand_val();
    cpu_set_reg(&dev.cpu, reg, env.r[reg]);

    cpu_usat(&dev, reg);
    env.r[reg] = helper_usat(env.r[reg]);
}

// The three registers may be the same: all three are read before the destination is written
static void run_dot4(void)
{
    uint8_t reg_src1 = rand_reg();
    uint8_t reg_src2 = rand_reg();
    uint8_t reg_dst = rand_reg();

    cpu_dot4(&dev, reg_src1, reg_src2, reg_dst);
    env.r[reg_dst] = helper_dot4(env.r[reg_src1], env.r[reg_src2], env.r[reg_dst]);
}

typedef struct check
{
    const char *name;
    void (*run)(void);
    bool marks; // the helper sets the use mark, as an instruction on the registers of the array
} check_t;

static const check_t CHECKS[] = {
    { "mfa",   run_mfa,   true  },
    { "mta",   run_mta,   true  },
    { "dotv",  run_dotv,  true  },
    { "dotm",  run_dotm,  true  },
    { "learn", run_learn, true  },
    { "xsh",   run_xsh,   true  },
    { "ssat",  run_ssat,  false },
    { "usat",  run_usat,  false },
    { "dot4",  run_dot4,  false }
};

int main(int argc, char *argv[])
{
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [seed]\n", argv[0]);
        return EXIT_FAILURE;
    }
    rand_state = argc == 2 ? strtoull(argv[1], NULL, 0) : 1;

    bool passed = true;
    for (size_t i = 0; i < sizeof(CHECKS) / sizeof(CHECKS[0]); ++i) {
        const check_t *check = &CHECKS[i];
        size_t diffs = 0;

        for (size_t set = 0; set < SETS; ++set) {
            rand_machines();
            check->run();
            if (!same_machines() || env.dot_used != check->marks) {
                if (diffs == 0) {
                    printf("%s: set %zu is the first that differs\n", check->name, set);
                }
                ++diffs;
            }
        }

        printf("%s: %d sets, %zu differences\n", check->name, SETS, diffs);
        if (diffs != 0) {
            passed = false;
        }
    }

    printf("dot: %s\n", passed ? "passed" : "failed");

    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}

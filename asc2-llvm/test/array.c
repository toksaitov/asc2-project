/*
    The builtins of the dot-product unit, run on the emulator. `codegen.sh`
    builds the file with clang at -O0 and at -O2 and runs it. Each check
    compares a result with a value of the tests of the instructions in
    asc2-tests/asm (cpu_array.s, cpu_learn.s and cpu_sat.s) or with the same
    sum in plain C. The program prints each check that fails and then
    "passed: array (N checks)" when none has.

    The tables are not `static` and not `const`, so the optimizer of clang
    cannot know their values while it compiles. The firmware runs in kernel
    mode, where the array needs no A bit in `cr0`.
*/

#include <alm_array.h>

#include "out.h"

static int checks;
static int failed;

static void check(const char *name, int index, unsigned int got, unsigned int want)
{
    checks++;
    if (got != want) {
        put_str("FAILED: array ");
        put_str(name);
        put_char(' ');
        put_dec(index);
        put_str(": 0x");
        put_hex(got);
        put_str(", not 0x");
        put_hex(want);
        put_char('\n');
        failed = 1;
    }
}

static void set_rows(const unsigned int *w, const unsigned int *x)
{
    __builtin_alm_array_set(ALM_W0, w[0]);
    __builtin_alm_array_set(ALM_W1, w[1]);
    __builtin_alm_array_set(ALM_W2, w[2]);
    __builtin_alm_array_set(ALM_X0, x[0]);
    __builtin_alm_array_set(ALM_X1, x[1]);
    __builtin_alm_array_set(ALM_X2, x[2]);
}

/* ssat, usat and popcnt: a value and its three results */
unsigned int sat[][4] = {
    {0x00000000, 0x00000000, 0x00000000, 0},
    {0x00000001, 0x00000001, 0x00000001, 1},
    {0xffffffff, 0xffffffff, 0x00000000, 32},
    {0x0000007e, 0x0000007e, 0x0000007e, 6},
    {0x0000007f, 0x0000007f, 0x0000007f, 7},
    {0x00000080, 0x0000007f, 0x0000007f, 1},
    {0x00000081, 0x0000007f, 0x0000007f, 2},
    {0xffffff81, 0xffffff81, 0x00000000, 26},
};

static void test_sat(void)
{
    for (int i = 0; i < (int) (sizeof(sat) / sizeof(sat[0])); i++) {
        check("ssat", i, __builtin_alm_ssat(sat[i][0]), sat[i][1]);
        check("usat", i, __builtin_alm_usat(sat[i][0]), sat[i][2]);
        check("popcnt", i, __builtin_alm_popcnt(sat[i][0]), sat[i][3]);
    }
}

/* dot4: the sum, the two words of bytes, and the result */
unsigned int dot4[][4] = {
    {0x00000000, 0x02fe0380, 0x7f0504ff, 0x00000180},
    {0x00001000, 0x02fe0380, 0x7f0504ff, 0x00001180},
    {0x00000000, 0x80808080, 0x80808080, 0x00010000},
};

static void test_dot4(void)
{
    for (int i = 0; i < (int) (sizeof(dot4) / sizeof(dot4[0])); i++) {
        check("dot4", i, __builtin_alm_dot4(dot4[i][0], dot4[i][1], dot4[i][2]), dot4[i][3]);
    }
}

/* mov to the six registers of the array and back */
unsigned int words[6] = {
    0x11121314, 0x21222324, 0x31323334, 0x41424344, 0x51525354, 0x61626364
};

static void test_registers(void)
{
    set_rows(&words[0], &words[3]);
    check("mov w0", 0, __builtin_alm_array_get(ALM_W0), words[0]);
    check("mov w1", 0, __builtin_alm_array_get(ALM_W1), words[1]);
    check("mov w2", 0, __builtin_alm_array_get(ALM_W2), words[2]);
    check("mov x0", 0, __builtin_alm_array_get(ALM_X0), words[3]);
    check("mov x1", 0, __builtin_alm_array_get(ALM_X1), words[4]);
    check("mov x2", 0, __builtin_alm_array_get(ALM_X2), words[5]);
}

/* dotv: the weights, the inputs, the sum and the result */
unsigned int dotv[][8] = {
    {0x80808080, 0x80808080, 0x80808080, 0x80808080, 0x80808080, 0x80808080, 0x00000000, 0x00030000},
    {0x80808080, 0x80808080, 0x80808080, 0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 0x00000000, 0xfffd0600},
    {0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 0x00000000, 0x0002f40c},
    {0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xffffffff, 0xffffffff},
    {0x01010101, 0x01010101, 0x01010101, 0x01010101, 0x01010101, 0x01010101, 0xfffffff4, 0x00000000},
    {0x04030201, 0x08070605, 0x0c0b0a09, 0x01010101, 0x01010101, 0x01010101, 0x00000000, 0x0000004e},
    {0x3051772f, 0xe58ccc4d, 0x160fa5dd, 0x46135a82, 0x92107540, 0x5794bd10, 0x84f00636, 0x84f042aa},
};

static void test_dotv(void)
{
    for (int i = 0; i < (int) (sizeof(dotv) / sizeof(dotv[0])); i++) {
        set_rows(&dotv[i][0], &dotv[i][3]);
        check("dotv", i, __builtin_alm_dotv(dotv[i][6]), dotv[i][7]);
    }
}

/* dotm: the weights, the inputs, the three sums and the three results */
unsigned int dotm[][12] = {
    {0x04030201, 0x08070605, 0x0c0b0a09, 0x01010101, 0x01010101, 0x01010101,
     0x00000100, 0x00000200, 0x00000300, 0x0000010a, 0x0000021a, 0x0000032a},
    {0x80808080, 0x80808080, 0x80808080, 0x80808080, 0x80808080, 0x80808080,
     0x00000000, 0x00000000, 0x00000000, 0x00010000, 0x00010000, 0x00010000},
    {0x7fc0ff40, 0x0080c000, 0xff008080, 0x4000017f, 0x81810181, 0x81808100,
     0xa3d1165a, 0x9dfba360, 0xbabeab11, 0xa3d155d9, 0x9dfbe2a0, 0xbabeeb10},
};

static void test_dotm(void)
{
    int out[3];

    for (int i = 0; i < (int) (sizeof(dotm) / sizeof(dotm[0])); i++) {
        set_rows(&dotm[i][0], &dotm[i][3]);
        __builtin_alm_dotm((const int *) &dotm[i][6], out);
        for (int row = 0; row < 3; row++) {
            check("dotm", i * 3 + row, out[row], dotm[i][9 + row]);
        }
    }
}

/*
    dotm takes its sums in r0-r2 and leaves its results there, so a value
    that the compiler holds in one of them must move or go to the stack
    first. Eight values live across each dotm here, as many as there are
    registers, so some must be spilled. Each must come back unchanged, and
    the results must be those of test_dotm. `kept` is volatile, so its
    words are read before dotm and not after.
*/
volatile unsigned int kept[8] = {
    0x10000001, 0x20000002, 0x30000003, 0x40000004,
    0x50000005, 0x60000006, 0x70000007, 0x80000008
};

static void test_dotm_spill(void)
{
    int out[3];
    unsigned int got[8];

    for (int i = 0; i < (int) (sizeof(dotm) / sizeof(dotm[0])); i++) {
        set_rows(&dotm[i][0], &dotm[i][3]);
        unsigned int k0 = kept[0] + i, k1 = kept[1] + i, k2 = kept[2] + i, k3 = kept[3] + i;
        unsigned int k4 = kept[4] + i, k5 = kept[5] + i, k6 = kept[6] + i, k7 = kept[7] + i;
        __builtin_alm_dotm((const int *) &dotm[i][6], out);
        got[0] = k0; got[1] = k1; got[2] = k2; got[3] = k3;
        got[4] = k4; got[5] = k5; got[6] = k6; got[7] = k7;
        for (int k = 0; k < 8; k++) {
            check("dotm kept", i * 8 + k, got[k], 0x10000001u * (k + 1) + i);
        }
        for (int row = 0; row < 3; row++) {
            check("dotm spill", i * 3 + row, out[row], dotm[i][9 + row]);
        }
    }
}

/* learn: the weights, the inputs, the error of each row and the new weights */
unsigned int learn[][10] = {
    {0x7f80ff01, 0x12345678, 0x80808080, 0x7f7f7f7f, 0x80808080, 0x01ff01ff,
     0x00000000, 0x7f80ff01, 0x12345678, 0x80808080},
    {0x00000000, 0x00000000, 0x00000000, 0x413f403f, 0xbfc1c0c1, 0x40bf4141,
     0xffff0101, 0x01000100, 0xff000000, 0x0001ffff},
};

static void test_learn(void)
{
    for (int i = 0; i < (int) (sizeof(learn) / sizeof(learn[0])); i++) {
        set_rows(&learn[i][0], &learn[i][3]);
        __builtin_alm_learn(learn[i][6]);
        check("learn w0", i, __builtin_alm_array_get(ALM_W0), learn[i][7]);
        check("learn w1", i, __builtin_alm_array_get(ALM_W1), learn[i][8]);
        check("learn w2", i, __builtin_alm_array_get(ALM_W2), learn[i][9]);
    }
}

/*
    xsh moves the inputs along by a byte: x0 takes the low byte of the
    argument in its first cell, the last cell of x0 goes to the first of x1,
    and so on, and the last byte of x2 is lost. After 5 bytes, and after 10
    more, the inputs are those of cpu_array.s. Then a window of 12 bytes
    slides along a signal, and `dotv` of each window must equal the same sum
    in plain C.
*/
unsigned int zeros[3];
unsigned int weights[3] = {0x03fe02ff, 0x807f01fd, 0x10f0e020};
signed char signal[24] = {
    1, -2, 3, -4, 5, 127, -128, 0, 9, -10, 11, -12,
    13, 100, -100, 50, -50, 25, -25, 7, -7, 64, -64, 2
};

static void test_xsh(void)
{
    set_rows(zeros, zeros);
    for (unsigned int b = 0x01; b <= 0x05; b++) {
        __builtin_alm_xsh(0xabcdef00 | b);
    }
    check("xsh x0", 0, __builtin_alm_array_get(ALM_X0), 0x02030405);
    check("xsh x1", 0, __builtin_alm_array_get(ALM_X1), 0x00000001);
    check("xsh x2", 0, __builtin_alm_array_get(ALM_X2), 0x00000000);
    for (unsigned int b = 0x06; b <= 0x0f; b++) {
        __builtin_alm_xsh(0xabcdef00 | b);
    }
    check("xsh x0", 1, __builtin_alm_array_get(ALM_X0), 0x0c0d0e0f);
    check("xsh x1", 1, __builtin_alm_array_get(ALM_X1), 0x08090a0b);
    check("xsh x2", 1, __builtin_alm_array_get(ALM_X2), 0x04050607);

    // Cell c of the inputs holds the byte that went in c steps ago.
    set_rows(weights, zeros);
    for (int n = 0; n < 24; n++) {
        __builtin_alm_xsh(signal[n]);
        int sum = 0;
        for (int c = 0; c < 12 && c <= n; c++) {
            sum += (signed char) (weights[c / 4] >> (c % 4 * 8)) * signal[n - c];
        }
        check("xsh dotv", n, __builtin_alm_dotv(0), sum);
    }
}

int main(void)
{
    test_sat();
    test_dot4();
    test_registers();
    test_dotv();
    test_dotm();
    test_dotm_spill();
    test_learn();
    test_xsh();
    if (failed) {
        return 1;
    }
    put_str("passed: array (");
    put_dec(checks);
    put_str(" checks)\n");
    return 0;
}

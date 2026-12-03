/*
    `__builtin_setjmp` and `__builtin_longjmp` on the emulator. `codegen.sh`
    builds the file with clang at -O0 and at -O2 and runs it. In each check a
    function calls the setjmp and then `relay`, which calls `jump`. `jump`
    writes over r0-r7 and calls the longjmp, and the setjmp returns a second
    time, past two frames whose epilogues never run. The function then
    compares what it has after the second return with what it had before the
    first: its values, `sp`, its locals and r4-r7 of its caller. The program
    prints each check that fails and then "passed: sjlj (N checks)" when none
    has.

    The inputs are not `static` and not `const`, so the optimizer of clang
    cannot know their values while it compiles.
*/

#include "out.h"

static int checks;
static int failed;

static void check(const char *name, unsigned int got, unsigned int want)
{
    checks++;
    if (got != want) {
        put_str("FAILED: sjlj ");
        put_str(name);
        put_str(": 0x");
        put_hex(got);
        put_str(", not 0x");
        put_hex(want);
        put_char('\n');
        failed = 1;
    }
}

unsigned int inputs[4] = {0x1234, 0x0567, 0x89ab, 0x0cde};
int size = 12;

/* What the functions see between the first return and the second */
volatile unsigned int seen;
volatile int zeros;

/* `sp` where the macro stands */
#define GET_SP(x) __asm__ volatile("mov sp %0" : "=r"(x))

/*
    Writes over r0-r7 and jumps to the setjmp of `buf`. A function keeps
    r4-r7 for its caller by its prologue and its epilogue, and the longjmp
    passes the epilogues of `jump` and `relay`.
*/
__attribute__((noinline)) void jump(void **buf)
{
    __asm__ volatile(
        "li 0x5a50 r0\n\tli 0x5a51 r1\n\tli 0x5a52 r2\n\tli 0x5a53 r3\n\t"
        "li 0x5a54 r4\n\tli 0x5a55 r5\n\tli 0x5a56 r6\n\tli 0x5a57 r7"
        : : : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7");
    __builtin_longjmp(buf, 1);
}

__attribute__((noinline)) void relay(void **buf)
{
    jump(buf);
}

/*
    Values in registers before the setjmp, which the allocator must keep in
    the frame: the setjmp returns the second time with r0-r7 of `jump`.
*/
__attribute__((noinline)) unsigned int values(unsigned int a, unsigned int b)
{
    void *buf[5];
    unsigned int s = a + b, d = a - b, x = a ^ b, m = a * b, o = a | b;

    seen = s + d + x + m + o;
    int result = __builtin_setjmp(buf);
    if (result == 0) {
        zeros++;
        relay(buf);
    }
    check("values: the second result", result, 1);
    return s * 3 + d * 5 + x * 7 + m * 11 + o * 13;
}

static void test_values(void)
{
    unsigned int a = inputs[0], b = inputs[1];
    unsigned int want = (a + b) * 3 + (a - b) * 5 + (a ^ b) * 7 + a * b * 11 + (a | b) * 13;

    zeros = 0;
    check("values", values(a, b), want);
    check("values: the first result", zeros, 1);
}

/*
    r4-r7 of the caller: the function that calls the setjmp saves them in
    its prologue and loads them in its epilogue after the second return.
*/
static void test_saved(void)
{
    unsigned int a = inputs[0] * 3, b = inputs[1] * 5, c = inputs[2] * 7, d = inputs[3] * 11;
    unsigned int sum = 0;

    for (int i = 0; i < 3; i++) {
        sum += values(inputs[i], inputs[i + 1]);
        a += 1;
        b += 2;
        c += 3;
        d += 4;
    }
    check("saved: a", a, inputs[0] * 3 + 3);
    check("saved: b", b, inputs[1] * 5 + 6);
    check("saved: c", c, inputs[2] * 7 + 9);
    check("saved: d", d, inputs[3] * 11 + 12);
    seen = sum;
}

/*
    `sp` after the second return is `sp` at the setjmp, though `alloca` has
    moved it since, and the bytes of an `alloca` before the setjmp are kept.
*/
__attribute__((noinline)) void stack(int n)
{
    void *buf[5];
    unsigned char *p = __builtin_alloca(n);
    unsigned int before, after;
    int sum = 0;

    for (int i = 0; i < n; i++) {
        p[i] = i;
    }
    GET_SP(before);
    if (__builtin_setjmp(buf) == 0) {
        volatile unsigned char *q = __builtin_alloca(n);
        q[0] = 0xff;
        relay(buf);
    }
    GET_SP(after);
    check("stack: sp", after, before);
    for (int i = 0; i < n; i++) {
        sum += p[i];
    }
    check("stack: the alloca", sum, n * (n - 1) / 2);
}

/*
    A function with a local aligned to 8 bytes and an array of variable
    length reaches its locals from `r7` (asc2-llvm/Readme.md), which the
    setjmp sets again after the second return.
*/
__attribute__((noinline)) void aligned(int n)
{
    void *buf[5];
    volatile long long wide = 0x0123456789abcdefLL;
    int array[n];
    int sum = 0;

    for (int i = 0; i < n; i++) {
        array[i] = i * 7;
    }
    if (__builtin_setjmp(buf) == 0) {
        relay(buf);
    }
    check("aligned: the address of the long long", (unsigned int) &wide & 7, 0);
    check("aligned: the low word", (unsigned int) wide, 0x89abcdef);
    check("aligned: the high word", (unsigned int) (wide >> 32), 0x01234567);
    for (int i = 0; i < n; i++) {
        sum += array[i];
    }
    check("aligned: the array", sum, 7 * n * (n - 1) / 2);
}

/*
    The longjmp reads a copy of the buffer in the frame of its own function,
    below the `sp` that it loads, after the buffer itself is cleared. The
    copy takes all five words: the setjmp writes the first three, and the
    other two keep the zeros of the caller.
*/
__attribute__((noinline)) void jump_copy(void **buf)
{
    void *copy[5];

    check("copied: the unused words",
          (unsigned int) buf[3] | (unsigned int) buf[4], 0);
    for (int i = 0; i < 5; i++) {
        copy[i] = buf[i];
        buf[i] = 0;
    }
    __builtin_longjmp(copy, 1);
}

__attribute__((noinline)) void copied(void)
{
    void *buf[5] = {0};
    volatile int result = __builtin_setjmp(buf);

    if (result == 0) {
        jump_copy(buf);
    }
    check("copied: the second result", result, 1);
}

/* A hundred setjmps in a loop, each with its longjmp, leave `sp` as it was. */
__attribute__((noinline)) void repeat(void)
{
    void *buf[5];
    unsigned int first, now;
    volatile int ones = 0;

    zeros = 0;
    GET_SP(first);
    for (int i = 0; i < 100; i++) {
        if (__builtin_setjmp(buf) == 0) {
            zeros++;
            relay(buf);
        }
        ones++;
    }
    GET_SP(now);
    check("repeat: the first results", zeros, 100);
    check("repeat: the second results", ones, 100);
    check("repeat: sp", now, first);
}

int main(void)
{
    test_values();
    test_saved();
    stack(size);
    aligned(size);
    copied();
    repeat();
    if (failed) {
        return 1;
    }
    put_str("passed: sjlj (");
    put_dec(checks);
    put_str(" checks)\n");
    return 0;
}

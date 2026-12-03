/*
    The atomic part of the runtime library, called through the builtins
    `__sync_*` and `__atomic_*` and through the `_Atomic` objects of C11.

    The machine has no atomic instruction, so clang turns each operation
    into a call to a function of `lib/atomic.c`: `__sync_fetch_and_add` on
    an `int` calls `__atomic_fetch_add_4`, a load of an `_Atomic` structure
    calls `__atomic_load`. An operation that the library lacks, as `*=` on an
    `_Atomic int`, is a loop of `__atomic_compare_exchange_4`. `lib.sh`
    builds the program with clang at -O0 and at -O2 for the machine, and
    with the compiler of the computer that runs the tests. The outputs must
    be equal.
*/

#include <stdatomic.h>

#include "out.h"

/*
    The objects are not `static`, so the optimizer of clang cannot know
    their values while it compiles. The structure has 12 bytes, a size with
    no function of its own, so its operations call the functions of any
    size.
*/

int counter;

unsigned char byte = 0x5a;
unsigned short half = 0x1234;
unsigned int word = 0x89abcdef;
unsigned long long dword = 0x0123456789abcdefULL;

struct triple
{
    unsigned int a, b, c;
};

_Atomic struct triple triple;
_Atomic int product = 7;
_Atomic float sum = 1.5f;

/* The case that stopped the compiler before the runtime had atomics */
static void test_sync(void)
{
    show("sync fetch_and_add", __sync_fetch_and_add(&counter, 1));
    show("sync counter", counter);
    show("sync add_and_fetch", __sync_add_and_fetch(&counter, 41));
    show("sync sub_and_fetch", __sync_sub_and_fetch(&counter, 2));
    show("sync val_cas", __sync_val_compare_and_swap(&counter, 40, 100));
    show("sync bool_cas", __sync_bool_compare_and_swap(&counter, 40, 200));
    show("sync lock_test_and_set", __sync_lock_test_and_set(&counter, 5));
    __sync_synchronize();
    __sync_lock_release(&counter);
    show("sync counter", counter);
}

/*
    Each operation of one size on `object`, a variable of `type`; the
    results are shown as 64-bit numbers, so one macro serves every size.
*/
#define TEST_SIZED(name, type, object, operand)                                         \
    static void test_##name(void)                                                       \
    {                                                                                   \
        type expected;                                                                  \
                                                                                        \
        show64(#name " load", __atomic_load_n(&object, __ATOMIC_ACQUIRE));              \
        __atomic_store_n(&object, (type) operand, __ATOMIC_RELEASE);                   \
        show64(#name " store", object);                                                 \
        show64(#name " exchange", __atomic_exchange_n(&object, (type) ~operand,         \
                                                      __ATOMIC_ACQ_REL));               \
        show64(#name " add", __atomic_fetch_add(&object, (type) operand,                \
                                                __ATOMIC_SEQ_CST));                     \
        show64(#name " sub", __atomic_fetch_sub(&object, (type) 3, __ATOMIC_SEQ_CST));  \
        show64(#name " and", __atomic_fetch_and(&object, (type) operand,                \
                                                __ATOMIC_SEQ_CST));                     \
        show64(#name " or", __atomic_fetch_or(&object, (type) 0x81, __ATOMIC_SEQ_CST)); \
        show64(#name " xor", __atomic_fetch_xor(&object, (type) operand,                \
                                                __ATOMIC_SEQ_CST));                     \
        show64(#name " nand", __atomic_fetch_nand(&object, (type) operand,              \
                                                  __ATOMIC_SEQ_CST));                   \
        show64(#name " value", object);                                                 \
                                                                                        \
        expected = object;                                                              \
        show64(#name " cas equal", __atomic_compare_exchange_n(&object, &expected,      \
            (type) operand, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));                    \
        show64(#name " value", object);                                                 \
        expected = (type) ~operand;                                                     \
        show64(#name " cas other", __atomic_compare_exchange_n(&object, &expected,      \
            (type) 0, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));                          \
        show64(#name " expected", expected);                                            \
        show64(#name " value", object);                                                 \
    }

TEST_SIZED(byte, unsigned char, byte, 0xc3)
TEST_SIZED(half, unsigned short, half, 0xf00d)
TEST_SIZED(word, unsigned int, word, 0xdeadbeef)
TEST_SIZED(dword, unsigned long long, dword, 0xfedcba9876543210ULL)

static void show_triple(const char *name, struct triple t)
{
    put_str(name);
    put_str(" = 0x");
    put_hex(t.a);
    put_str(" 0x");
    put_hex(t.b);
    put_str(" 0x");
    put_hex(t.c);
    put_char('\n');
}

/* The functions of any size */
static void test_triple(void)
{
    struct triple t = { 4, 5, 6 };
    struct triple expected = { 7, 8, 9 };

    show_triple("triple load", atomic_load(&triple));
    atomic_store(&triple, t);
    show_triple("triple store", atomic_load(&triple));
    t.c = 0x10;
    show_triple("triple exchange", atomic_exchange(&triple, t));
    show("triple cas other", atomic_compare_exchange_strong(&triple, &expected, t));
    show_triple("triple expected", expected);
    t.a = 0x20;
    show("triple cas equal", atomic_compare_exchange_strong(&triple, &expected, t));
    show_triple("triple value", atomic_load(&triple));
}

/* The loops of compare-exchange that clang writes around an operation */
static void test_loops(void)
{
    union
    {
        float f;
        unsigned int bits;
    } u;

    product *= 3;
    product *= -5;
    show("loop product", product);

    sum += 2.25f;
    u.f = sum;
    show("loop sum", u.bits);
}

int main(void)
{
    test_sync();
    test_byte();
    test_half();
    test_word();
    test_dword();
    test_triple();
    test_loops();

    return 0;
}

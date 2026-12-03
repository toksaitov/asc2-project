/*
    The atomic operations for clang on Alm, called by the code generator for
    `_Atomic` objects and the builtins `__atomic_*` and `__sync_*`.

    The processor has no atomic instruction, and one processor runs one
    instruction at a time: an operation is atomic when no interrupt comes
    in its middle. In kernel mode with interrupts on, each function turns
    them off with `cli` and back on with `sti`. In kernel mode with
    interrupts off, as in an interrupt handler, nothing can come between.
    In user mode `cli` is privileged, and the functions run their accesses
    as they are: they are atomic in a process with one thread and no signal
    handler that touches the object, as each process of rach2 is. A system
    with threads in user mode links its own `__atomic_*` before this library,
    the way musl makes its atomics with a system call of the kernel.

    The memory order is not used: the processor runs the accesses of memory
    in the order of the program.
*/

typedef unsigned int size_t;
typedef unsigned char u8_t;
typedef unsigned short u16_t;
typedef unsigned int u32_t;
typedef unsigned long long u64_t;

/* The bits of `flags`, as in `asc.h` */
#define CPU_FLAG_I 0x10
#define CPU_FLAG_U 0x20

/* Interrupts */

/* True if interrupts are on in kernel mode and must be turned off */
#define MUST_DISABLE(flags) (((flags) & (CPU_FLAG_U | CPU_FLAG_I)) == CPU_FLAG_I)

/* Turns interrupts off in kernel mode and returns the flags before. */
static u32_t lock(void)
{
    u32_t flags;

    __asm__ volatile ("mov flags %0" : "=r" (flags));
    if (MUST_DISABLE(flags)) {
        __asm__ volatile ("cli" ::: "memory");
    }

    return flags;
}

/* Turns interrupts back on if `lock` turned them off. */
static void unlock(u32_t flags)
{
    if (MUST_DISABLE(flags)) {
        __asm__ volatile ("sti" ::: "memory");
    }
}

/* Objects of 1, 2, 4 and 8 bytes */

#define LOAD(n, type)                                                       \
    type __atomic_load_##n(const volatile void *ptr, int order)            \
    {                                                                       \
        u32_t flags = lock();                                               \
        type val = *(const volatile type *) ptr;                            \
        unlock(flags);                                                      \
        return val;                                                         \
    }

#define STORE(n, type)                                                      \
    void __atomic_store_##n(volatile void *ptr, type val, int order)       \
    {                                                                       \
        u32_t flags = lock();                                               \
        *(volatile type *) ptr = val;                                       \
        unlock(flags);                                                      \
    }

#define EXCHANGE(n, type)                                                   \
    type __atomic_exchange_##n(volatile void *ptr, type val, int order)    \
    {                                                                       \
        u32_t flags = lock();                                               \
        type old = *(volatile type *) ptr;                                  \
        *(volatile type *) ptr = val;                                       \
        unlock(flags);                                                      \
        return old;                                                         \
    }

/* Stores `desired` if the object holds `*expected`; otherwise copies the
   object into `*expected`. */
#define COMPARE_EXCHANGE(n, type)                                           \
    _Bool __atomic_compare_exchange_##n(volatile void *ptr, void *expected, \
                                        type desired, int success,          \
                                        int failure)                        \
    {                                                                       \
        u32_t flags = lock();                                               \
        type old = *(volatile type *) ptr;                                  \
        _Bool equal = old == *(type *) expected;                            \
        if (equal) {                                                        \
            *(volatile type *) ptr = desired;                               \
        } else {                                                            \
            *(type *) expected = old;                                       \
        }                                                                   \
        unlock(flags);                                                      \
        return equal;                                                       \
    }

/* Stores the result of `expr` of `old` and `val`, and returns `old`. */
#define FETCH(name, expr, n, type)                                          \
    type __atomic_fetch_##name##_##n(volatile void *ptr, type val,          \
                                     int order)                             \
    {                                                                       \
        u32_t flags = lock();                                               \
        type old = *(volatile type *) ptr;                                  \
        *(volatile type *) ptr = expr;                                      \
        unlock(flags);                                                      \
        return old;                                                         \
    }

#define SIZED(n, type)                                                      \
    LOAD(n, type)                                                           \
    STORE(n, type)                                                          \
    EXCHANGE(n, type)                                                       \
    COMPARE_EXCHANGE(n, type)                                               \
    FETCH(add, old + val, n, type)                                          \
    FETCH(sub, old - val, n, type)                                          \
    FETCH(and, old & val, n, type)                                          \
    FETCH(or, old | val, n, type)                                           \
    FETCH(xor, old ^ val, n, type)                                          \
    FETCH(nand, ~(old & val), n, type)

SIZED(1, u8_t)
SIZED(2, u16_t)
SIZED(4, u32_t)
SIZED(8, u64_t)

/* Objects of any size */

/* The names of these five are builtins of clang, so the functions are
   written under other names and renamed in the object. */
#pragma redefine_extname atomic_load __atomic_load
#pragma redefine_extname atomic_store __atomic_store
#pragma redefine_extname atomic_exchange __atomic_exchange
#pragma redefine_extname atomic_compare_exchange __atomic_compare_exchange
#pragma redefine_extname atomic_is_lock_free __atomic_is_lock_free

static void copy(void *dst, const volatile void *src, size_t size)
{
    unsigned char *byte_dst = dst;
    const volatile unsigned char *byte_src = src;

    while (size > 0) {
        *byte_dst++ = *byte_src++;
        --size;
    }
}

static _Bool equal(const volatile void *a, const void *b, size_t size)
{
    const volatile unsigned char *byte_a = a;
    const unsigned char *byte_b = b;

    while (size > 0) {
        if (*byte_a++ != *byte_b++) {
            return 0;
        }
        --size;
    }

    return 1;
}

void atomic_load(size_t size, const volatile void *ptr, void *ret, int order)
{
    u32_t flags = lock();
    copy(ret, ptr, size);
    unlock(flags);
}

void atomic_store(size_t size, volatile void *ptr, void *val, int order)
{
    u32_t flags = lock();
    copy((void *) ptr, val, size);
    unlock(flags);
}

void atomic_exchange(size_t size, volatile void *ptr, void *val, void *ret,
                     int order)
{
    u32_t flags = lock();
    copy(ret, ptr, size);
    copy((void *) ptr, val, size);
    unlock(flags);
}

_Bool atomic_compare_exchange(size_t size, volatile void *ptr, void *expected,
                              void *desired, int success, int failure)
{
    u32_t flags = lock();
    _Bool same = equal(ptr, expected, size);
    if (same) {
        copy((void *) ptr, desired, size);
    } else {
        copy(expected, ptr, size);
    }
    unlock(flags);
    return same;
}

/* No size is lock-free: each operation runs with interrupts off. */
_Bool atomic_is_lock_free(size_t size, const volatile void *ptr)
{
    return 0;
}

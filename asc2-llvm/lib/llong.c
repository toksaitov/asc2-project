/*
    64-bit numbers for clang on Alm.

    A 64-bit number is two words of the machine. The code generator adds,
    subtracts, and compares such numbers by itself and calls these functions
    for the rest: division, the remainder, multiplication, and a shift by a
    count that is not a constant. A C program never names them.

    Division by zero gives a quotient of all ones and the dividend as the
    remainder, as for 32-bit numbers.

    No function here multiplies two 64-bit numbers or shifts one by a count
    that is not a constant, so none calls itself.
*/

typedef unsigned int u32_t;
typedef unsigned long long u64_t;

/* The two halves of a 64-bit number as the machine stores them: the low one first. */
typedef union llong_parts
{
    u64_t whole;
    struct
    {
        u32_t low;
        u32_t high;
    } half;
} llong_parts_t;

/* Division */

/* Long division in base 2, as `division.c` explains it, on 64-bit numbers. */
static u64_t udivmod64(u64_t num, u64_t den, u64_t *rem)
{
    u64_t quot = 0;
    u64_t bit = 1;

    if (den == 0) {
        *rem = num;
        return 0xffffffffffffffffULL;
    }

    while (den < num && !(den & 0x8000000000000000ULL)) {
        den <<= 1;
        bit <<= 1;
    }
    while (bit) {
        if (num >= den) {
            num -= den;
            quot |= bit;
        }
        den >>= 1;
        bit >>= 1;
    }

    *rem = num;
    return quot;
}

/* The signs of a signed division are those of `division.c`. */
static long long divmod64(long long num, long long den, long long *rem)
{
    u64_t size_rem;
    u64_t quot;

    quot = udivmod64(num < 0 ? -(u64_t) num : (u64_t) num, den < 0 ? -(u64_t) den : (u64_t) den, &size_rem);

    *rem = num < 0 ? -size_rem : size_rem;
    return (num < 0) != (den < 0) ? -quot : quot;
}

unsigned long long __udivdi3(unsigned long long num, unsigned long long den)
{
    u64_t rem;

    return udivmod64(num, den, &rem);
}

unsigned long long __umoddi3(unsigned long long num, unsigned long long den)
{
    u64_t rem;

    udivmod64(num, den, &rem);
    return rem;
}

long long __divdi3(long long num, long long den)
{
    long long rem;

    return divmod64(num, den, &rem);
}

long long __moddi3(long long num, long long den)
{
    long long rem;

    divmod64(num, den, &rem);
    return rem;
}

unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, unsigned long long *rem)
{
    return udivmod64(num, den, rem);
}

long long __divmoddi4(long long num, long long den, long long *rem)
{
    return divmod64(num, den, rem);
}

/* Multiplication */

/*
    The 64-bit product of two 32-bit numbers. `mul` gives the low 32 bits
    of a product, so each number is split into two 16-bit halves, whose
    four products fit into 32 bits each:

        a * b = (ah * bh << 32) + ((ah * bl + al * bh) << 16) + al * bl
*/
static u64_t mul_words(u32_t a, u32_t b)
{
    u32_t al = a & 0xffff;
    u32_t ah = a >> 16;
    u32_t bl = b & 0xffff;
    u32_t bh = b >> 16;

    u32_t low = al * bl;
    u32_t mid1 = ah * bl;
    u32_t mid2 = al * bh;
    u32_t high = ah * bh;

    /* the middle column of the sum and what it carries into the high half */
    u32_t mid = (low >> 16) + (mid1 & 0xffff) + (mid2 & 0xffff);

    llong_parts_t res;
    res.half.low = (low & 0xffff) | (mid << 16);
    res.half.high = high + (mid1 >> 16) + (mid2 >> 16) + (mid >> 16);
    return res.whole;
}

/*
    The low 64 bits of the product of two 64-bit numbers, which are the same
    for numbers with a sign and without one. With each number split into two
    words,

        a * b = (ah * bh << 64) + ((ah * bl + al * bh) << 32) + al * bl

    the first product lies above the 64 bits, and of the two in the middle
    only the low words stay, which `mul` gives.
*/
long long __muldi3(long long a, long long b)
{
    llong_parts_t x;
    llong_parts_t y;
    llong_parts_t res;

    x.whole = a;
    y.whole = b;

    res.whole = mul_words(x.half.low, y.half.low);
    res.half.high += x.half.high * y.half.low + x.half.low * y.half.high;
    return res.whole;
}

/* Shifts */

/* A 64-bit shift by a count that the compiler does not know: the bits that
   leave one half enter the other. The count is from 0 to 63. */

long long __ashldi3(long long a, int count)
{
    llong_parts_t val;
    val.whole = a;

    if (count >= 32) {
        val.half.high = val.half.low << (count - 32);
        val.half.low = 0;
    } else if (count != 0) {
        val.half.high = (val.half.high << count) | (val.half.low >> (32 - count));
        val.half.low <<= count;
    }

    return val.whole;
}

unsigned long long __lshrdi3(unsigned long long a, int count)
{
    llong_parts_t val;
    val.whole = a;

    if (count >= 32) {
        val.half.low = val.half.high >> (count - 32);
        val.half.high = 0;
    } else if (count != 0) {
        val.half.low = (val.half.low >> count) | (val.half.high << (32 - count));
        val.half.high >>= count;
    }

    return val.whole;
}

long long __ashrdi3(long long a, int count)
{
    llong_parts_t val;
    val.whole = a;

    if (count >= 32) {
        val.half.low = (int) val.half.high >> (count - 32);
        val.half.high = (int) val.half.high >> 31;
    } else if (count != 0) {
        val.half.low = (val.half.low >> count) | (val.half.high << (32 - count));
        val.half.high = (int) val.half.high >> count;
    }

    return val.whole;
}

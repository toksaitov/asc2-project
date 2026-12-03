/*
    Division for clang on Alm.

    The machine has no instruction that divides. The code generator calls
    these functions for a division and for a remainder of 32-bit numbers. A
    C program never names them.

    Division by zero gives a quotient of all ones and the dividend as the
    remainder; the machine has no exception for it. A signed division gives
    that quotient the sign of C, so a negative dividend gets 1, as in TinyCC.
*/

typedef unsigned int u32_t;

/*
    Long division in base 2, as on paper. The divisor is first shifted left
    until it lines up with the dividend. Then, one bit of the quotient at a
    time, the divisor is subtracted where it fits and shifted back right.
    What is left of the dividend is the remainder.
*/
static u32_t udivmod32(u32_t num, u32_t den, u32_t *rem)
{
    u32_t quot = 0;
    u32_t bit = 1;

    if (den == 0) {
        *rem = num;
        return 0xffffffff;
    }

    while (den < num && !(den & 0x80000000)) {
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

/* A signed division divides the sizes of the numbers and then gives the
   results the signs of C: the quotient is negative if the signs of the
   operands differ, and the remainder has the sign of the dividend. */
static int divmod32(int num, int den, int *rem)
{
    u32_t size_rem;
    u32_t quot;

    quot = udivmod32(num < 0 ? -(u32_t) num : (u32_t) num, den < 0 ? -(u32_t) den : (u32_t) den, &size_rem);

    *rem = num < 0 ? -size_rem : size_rem;
    return (num < 0) != (den < 0) ? -quot : quot;
}

unsigned __udivsi3(unsigned num, unsigned den)
{
    u32_t rem;

    return udivmod32(num, den, &rem);
}

unsigned __umodsi3(unsigned num, unsigned den)
{
    u32_t rem;

    udivmod32(num, den, &rem);
    return rem;
}

int __divsi3(int num, int den)
{
    int rem;

    return divmod32(num, den, &rem);
}

int __modsi3(int num, int den)
{
    int rem;

    divmod32(num, den, &rem);
    return rem;
}

/* The code generator calls the next two where a program needs both the
   quotient and the remainder of the same numbers. */

unsigned __udivmodsi4(unsigned num, unsigned den, unsigned *rem)
{
    return udivmod32(num, den, rem);
}

int __divmodsi4(int num, int den, int *rem)
{
    return divmod32(num, den, rem);
}

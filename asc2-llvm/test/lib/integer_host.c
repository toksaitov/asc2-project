/*
    The functions of the runtime library for the build of `integer.c` on the
    computer that runs the tests: each one is the operator of C that the
    function of `lib/` stands for. The memory functions are those of the C
    library of the computer.

    The two cases that C leaves undefined are written out. A division by
    zero gives a quotient of all ones and the dividend as the remainder; a
    signed quotient takes the sign of C, so a negative dividend gets 1. The
    smallest number divided by -1 has no place for its quotient, which stays
    the smallest number, with a remainder of zero.
*/

#include "integer.h"

unsigned __udivsi3(unsigned num, unsigned den)
{
    return den == 0 ? 0xffffffff : num / den;
}

unsigned __umodsi3(unsigned num, unsigned den)
{
    return den == 0 ? num : num % den;
}

int __divsi3(int num, int den)
{
    if (den == 0) {
        return num < 0 ? 1 : -1;
    }
    if (den == -1) {
        return -(unsigned) num;
    }
    return num / den;
}

int __modsi3(int num, int den)
{
    if (den == 0) {
        return num;
    }
    if (den == -1) {
        return 0;
    }
    return num % den;
}

unsigned __udivmodsi4(unsigned num, unsigned den, unsigned *rem)
{
    *rem = __umodsi3(num, den);
    return __udivsi3(num, den);
}

int __divmodsi4(int num, int den, int *rem)
{
    *rem = __modsi3(num, den);
    return __divsi3(num, den);
}

unsigned long long __udivdi3(unsigned long long num, unsigned long long den)
{
    return den == 0 ? 0xffffffffffffffffULL : num / den;
}

unsigned long long __umoddi3(unsigned long long num, unsigned long long den)
{
    return den == 0 ? num : num % den;
}

long long __divdi3(long long num, long long den)
{
    if (den == 0) {
        return num < 0 ? 1 : -1;
    }
    if (den == -1) {
        return -(unsigned long long) num;
    }
    return num / den;
}

long long __moddi3(long long num, long long den)
{
    if (den == 0) {
        return num;
    }
    if (den == -1) {
        return 0;
    }
    return num % den;
}

unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, unsigned long long *rem)
{
    *rem = __umoddi3(num, den);
    return __udivdi3(num, den);
}

long long __divmoddi4(long long num, long long den, long long *rem)
{
    *rem = __moddi3(num, den);
    return __divdi3(num, den);
}

long long __muldi3(long long a, long long b)
{
    return (unsigned long long) a * (unsigned long long) b;
}

long long __ashldi3(long long a, int count)
{
    return (unsigned long long) a << count;
}

unsigned long long __lshrdi3(unsigned long long a, int count)
{
    return a >> count;
}

long long __ashrdi3(long long a, int count)
{
    return a >> count;
}

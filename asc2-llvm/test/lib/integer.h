/*
    The functions of the runtime library that `integer.c` calls by their
    names. On the machine they are those of `lib/`; on the computer that
    runs the tests `integer_host.c` computes the same results with the
    operators of C.
*/

#ifndef INTEGER_H
#define INTEGER_H

unsigned __udivsi3(unsigned num, unsigned den);
unsigned __umodsi3(unsigned num, unsigned den);
int __divsi3(int num, int den);
int __modsi3(int num, int den);
unsigned __udivmodsi4(unsigned num, unsigned den, unsigned *rem);
int __divmodsi4(int num, int den, int *rem);

unsigned long long __udivdi3(unsigned long long num, unsigned long long den);
unsigned long long __umoddi3(unsigned long long num, unsigned long long den);
long long __divdi3(long long num, long long den);
long long __moddi3(long long num, long long den);
unsigned long long __udivmoddi4(unsigned long long num, unsigned long long den, unsigned long long *rem);
long long __divmoddi4(long long num, long long den, long long *rem);

long long __muldi3(long long a, long long b);

long long __ashldi3(long long a, int count);
unsigned long long __lshrdi3(unsigned long long a, int count);
long long __ashrdi3(long long a, int count);

void *memcpy(void *dst, const void *src, __SIZE_TYPE__ size);
void *memmove(void *dst, const void *src, __SIZE_TYPE__ size);
void *memset(void *dst, int val, __SIZE_TYPE__ size);
int memcmp(const void *a, const void *b, __SIZE_TYPE__ size);

#endif

/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    The type of size_t. On a machine whose long is 32 bits the kernel's
    include/uapi/asm-generic/posix_types.h makes __kernel_size_t an unsigned
    int and __kernel_ptrdiff_t an int, as TinyCC has them. Clang had
    unsigned long and long, and warned "incompatible redeclaration of
    library function" for every string function of include/linux/string.h,
    about 300 times in kernel/, mm/, fs/ and lib/ alone; such a function is
    no longer a builtin, and %zu in printk does not match its argument.
*/

// RUN: clang --target=alm -fsyntax-only -Werror %s

typedef unsigned int size_t;
typedef int ptrdiff_t;

size_t strlen(const char *s);
void *memcpy(void *dst, const void *src, size_t n);
int printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

_Static_assert(__builtin_types_compatible_p(__SIZE_TYPE__, size_t),
               "size_t is unsigned int");
_Static_assert(__builtin_types_compatible_p(__PTRDIFF_TYPE__, ptrdiff_t),
               "ptrdiff_t is int");

int f(const char *s, char *d, const char *e)
{
    memcpy(d, s, strlen(s));
    return printf("%zu %td", strlen(s), e - s);
}

/*
    The C types and the macros of Alm in clang.

    The file is only checked, with `clang -fsyntax-only`: every line is an
    assertion that the compiler tests. The sizes are those of TinyCC for the
    same machine, in `asc2-tcc/Readme.md`.
*/

#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#if !defined(__alm__) || !defined(__asc2__)
#error "The macros of the machine are not defined"
#endif

#if !defined(__ELF__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The object files are not ELF with the low byte first"
#endif

/* There is no C library. */
#if __STDC_HOSTED__ != 0
#error "The compiler expects a C library"
#endif

/* The header of this computer's C library must not be found. */
#if __has_include(<stdio.h>)
#error "The headers of this computer are searched"
#endif

_Static_assert(CHAR_MIN < 0, "char has a sign");

_Static_assert(sizeof(char) == 1 && _Alignof(char) == 1, "char");
_Static_assert(sizeof(short) == 2 && _Alignof(short) == 2, "short");
_Static_assert(sizeof(int) == 4 && _Alignof(int) == 4, "int");
_Static_assert(sizeof(long) == 4 && _Alignof(long) == 4, "long");
_Static_assert(sizeof(void *) == 4 && _Alignof(void *) == 4, "pointer");
_Static_assert(sizeof(long long) == 8 && _Alignof(long long) == 8, "long long");

_Static_assert(sizeof(float) == 4 && _Alignof(float) == 4, "float");
_Static_assert(sizeof(double) == 8 && _Alignof(double) == 8, "double");
_Static_assert(sizeof(long double) == 8, "long double");

/* `size_t` is `unsigned int`, and the difference of two pointers is `int`. */
_Static_assert(_Generic(sizeof(int), unsigned int: 1, default: 0), "size_t");
_Static_assert(_Generic((char *) 0 - (char *) 0, int: 1, default: 0), "ptrdiff_t");
_Static_assert(_Generic((intptr_t) 0, int: 1, default: 0), "intptr_t");
_Static_assert(_Generic((int64_t) 0, long long: 1, default: 0), "int64_t");

_Static_assert(sizeof(va_list) == 4, "va_list is a pointer");

/* A structure is aligned to its widest member and padded to a multiple of it. */
struct mixed
{
    char c;
    long long ll;
    short s;
};

_Static_assert(offsetof(struct mixed, ll) == 8, "offset of long long");
_Static_assert(offsetof(struct mixed, s) == 16, "offset of short");
_Static_assert(sizeof(struct mixed) == 24 && _Alignof(struct mixed) == 8, "structure");

/* The stack is aligned to 4 bytes, and so is the widest alignment that
   `__attribute__((aligned))` with no argument gives. */
struct biggest
{
    int i __attribute__((aligned));
};

_Static_assert(__BIGGEST_ALIGNMENT__ == 4 && _Alignof(struct biggest) == 4, "biggest alignment");

/* The registers have their names in C. */
void registers(void)
{
    register int kept __asm__("r4") = 0;

    __asm__("" : : "r"(kept) : "r0", "r1", "r2", "r3", "r5", "r6", "r7", "fp", "sp", "lr", "cc", "memory");
}

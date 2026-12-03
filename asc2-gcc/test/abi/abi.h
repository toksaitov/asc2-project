/* The types and the functions that the files of the ABI test share. Each
   of gcc.c, clang.c and tcc.c defines the functions of callee.h under its
   own prefix, g_, c_ or t_, and calls those of the others with caller.h.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include <stdarg.h>

struct pair
{
    int a;
    int b;
};

// Larger than a register pair, so that it is copied in memory
struct big
{
    int v[9];
};

// Three bytes, which take one slot of 4 bytes on the stack
struct bytes
{
    char c[3];
};

// A long long aligns the structure to 8 bytes and makes it 16 long
struct wide
{
    long long x;
    int y;
};

// __attribute__((aligned)) with no number aligns x to 4, the alignment of
// the stack, in each compiler, so the structure is 8 long with x at 4
struct biggest
{
    char c;
    int x __attribute__((aligned));
};

#define LL1 0x123456789abcdef0LL
#define LL2 0x0fedcba987654321LL
#define LL3 -2LL

// The arguments that a_params_g and a_params_c of asm.s pass, each half
// small enough for one li
#define PARAM_X 0x0000100200003004LL
#define PARAM_Y 0x55
#define PARAM_V 0x0000200800004006LL

#define CALLEES(P)							\
    int P##eight(int, int, int, int, int, int, int, int);		\
    int P##vsum(int, ...);						\
    long long P##vpick(int, ...);					\
    int P##vmix(int, ...);						\
    struct pair P##swap(struct pair);					\
    struct big P##rev(int, struct big);					\
    struct bytes P##turn(struct bytes);					\
    struct wide P##widen(int, struct wide, int);			\
    struct biggest P##bump(int, struct biggest, int);			\
    long long P##pick(long long, int, long long);			\
    signed char P##sbyte(const signed char *);				\
    unsigned char P##ubyte(const unsigned char *);			\
    short P##shalf(const short *);					\
    unsigned short P##uhalf(const unsigned short *);			\
    int P##calls_g(void);

CALLEES(g_)
CALLEES(c_)
CALLEES(t_)

/* The functions of complex numbers, which TinyCC lacks: gcc.c and clang.c
   define those of complex_callee.h and call each other's with
   complex_caller.h. */
#ifndef __TINYC__
#define COMPLEX_CALLEES(P)						\
    _Complex float P##cflip(int, _Complex float, int);			\
    _Complex double P##dflip(int, _Complex double, int);

COMPLEX_CALLEES(g_)
COMPLEX_CALLEES(c_)

int g_complex_g(void);
int g_complex_c(void);
int c_complex_g(void);
#endif

// The functions of gcc.c that only GCC defines
extern int fp, sp, lr, r0;
int g_calls_c(void);
int g_calls_t(void);
int g_far(int);
void *g_ra(void);
int g_aligned(void);
int g_aligned_params(struct wide, long long);

// The functions of clang.c that only clang defines
void c_touch(int *);
int c_regs(void);
int c_aligned(void);
int c_aligned_params(struct wide, long long);

// The functions of asm.s
int a_sub(int, int);
int a_calls_g(void);
int a_ra(void);
int a_and(void *, int);
int a_skewed(int (*)(void));
int a_params_g(void);
int a_params_c(void);

/* The part of the ABI test that GCC compiles: its own functions, its calls
   to itself, to clang, to TinyCC and to asa, and main.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "abi.h"

#define SELF(f) g_##f
#include "callee.h"
#include "complex_callee.h"

#define CHECK g_calls_g
#define PEER(f) g_##f
#include "caller.h"
#undef CHECK
#undef PEER

#define CHECK g_calls_c
#define PEER(f) c_##f
#include "caller.h"
#undef CHECK
#undef PEER

#define CHECK g_calls_t
#define PEER(f) t_##f
#include "caller.h"
#undef CHECK
#undef PEER

#define CHECK g_complex_g
#define PEER(f) g_##f
#include "complex_caller.h"
#undef CHECK
#undef PEER

#define CHECK g_complex_c
#define PEER(f) c_##f
#include "complex_caller.h"
#undef CHECK
#undef PEER

// Variables named like the registers
int fp = 1;
int sp = 2;
int lr = 3;
int r0 = 4;

/* A frame of 64 KB, whose far words lie beyond the reach of the 16-bit
   offset of a load. clang adds 5 to the last word. */
int g_far(int k)
{
    int v[16384];

    v[0] = k;
    v[8192] = k + 2;
    v[16383] = k + 1;
    c_touch(v);
    return v[16383] - v[0] + v[8192] - k;
}

void *g_ra(void)
{
    return __builtin_return_address(0);
}

/* The low bits of the addresses of two locals that ask for 8 and for 16
   bytes, 0 when both are aligned. sp is aligned to 4 bytes on entry, and
   a_skewed calls the function with sp at 4 and at 0 modulo 8. a_and of
   asm.s reads the bits, since GCC would compute them from the alignment
   that it believes. */
int g_aligned(void)
{
    _Alignas(8) char v[8];
    _Alignas(16) int w[4];

    return a_and(v, 7) | a_and(w, 15);
}

/* The low bits of the addresses of a structure and a long long passed by
   value, 0 when both are aligned to 8, as their types ask, and 8 more when
   a word of them is wrong. Each lies in a slot of 4 bytes, and a_skewed
   calls a_params_g of asm.s, which passes them, with sp at 4 and at 0
   modulo 8. */
int g_aligned_params(struct wide w, long long v)
{
    int e;

    e = w.x != PARAM_X || w.y != PARAM_Y || v != PARAM_V;
    return a_and(&w, 7) | a_and(&v, 7) | e << 3;
}

int main(void)
{
    int e;

    if ((e = g_calls_g()) != 0)
        return 100 + e;
    if ((e = g_calls_c()) != 0)
        return 200 + e;
    if ((e = g_calls_t()) != 0)
        return 300 + e;
    if ((e = c_calls_g()) != 0)
        return 400 + e;
    if ((e = t_calls_g()) != 0)
        return 500 + e;
    if ((e = g_complex_g()) != 0)
        return 600 + e;
    if ((e = g_complex_c()) != 0)
        return 700 + e;
    if ((e = c_complex_g()) != 0)
        return 800 + e;
    if (fp + sp + lr + r0 != 10 || c_regs() != 10)
        return 1;
    if (g_far(7) != 8)
        return 2;
    if (a_sub(50, 8) != 42 || a_calls_g() != 42)
        return 3;
    if (a_ra() != 1)
        return 4;
    if (a_skewed(g_aligned) != 0 || a_skewed(c_aligned) != 0)
        return 5;
    if (a_skewed(a_params_g) != 0 || a_skewed(a_params_c) != 0)
        return 6;
    return 0;
}

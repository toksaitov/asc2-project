/* The part of the ABI test that clang compiles: its own functions, and
   its calls to GCC.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "abi.h"

#define SELF(f) c_##f
#include "callee.h"
#include "complex_callee.h"

#define CHECK c_calls_g
#define PEER(f) g_##f
#include "caller.h"
#undef CHECK

#define CHECK c_complex_g
#include "complex_caller.h"

// The words that g_far reads back
void c_touch(int *v)
{
    v[16383] += 5;
}

// The sum of the variables of gcc.c named like the registers
int c_regs(void)
{
    return fp + sp + lr + r0;
}

// As g_aligned of gcc.c, for a_skewed to call
int c_aligned(void)
{
    _Alignas(8) char v[8];
    _Alignas(16) int w[4];

    return a_and(v, 7) | a_and(w, 15);
}

// As g_aligned_params of gcc.c, for a_params_c of asm.s to call
int c_aligned_params(struct wide w, long long v)
{
    int e;

    e = w.x != PARAM_X || w.y != PARAM_Y || v != PARAM_V;
    return a_and(&w, 7) | a_and(&v, 7) | e << 3;
}

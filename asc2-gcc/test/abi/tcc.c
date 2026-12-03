/* The part of the ABI test that TinyCC compiles: its own functions, and
   its calls to GCC.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "abi.h"

#define SELF(f) t_##f
#include "callee.h"

#define CHECK t_calls_g
#define PEER(f) g_##f
#include "caller.h"

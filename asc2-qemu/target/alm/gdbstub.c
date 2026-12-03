/*
 * The registers of the Alm CPU for gdb, in the order of `gdb-xml/alm-*.xml`:
 * the core registers 0-12, the system registers 16-25 and the rows of the
 * dot-product unit 32-38.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "gdbstub/helpers.h"

/* Core Registers: r0-r7, fp, sp, lr, ip, flags */

int alm_cpu_gdb_read_register(CPUState *cs, GByteArray *mem_buf, int n)
{
    CPUAlmState *env = cpu_env(cs);

    if (n < ALM_FP) {
        return gdb_get_reg32(mem_buf, env->r[n]);
    }
    switch (n) {
    case ALM_FP:
        return gdb_get_reg32(mem_buf, env->fp);
    case ALM_SP:
        return gdb_get_reg32(mem_buf, *alm_cpu_sp(env));
    case ALM_LR:
        return gdb_get_reg32(mem_buf, env->lr);
    case ALM_IP:
        return gdb_get_reg32(mem_buf, env->ip);
    case ALM_FLAGS:
        return gdb_get_reg32(mem_buf, env->flags);
    default:
        return 0;
    }
}

int alm_cpu_gdb_write_register(CPUState *cs, uint8_t *mem_buf, int n)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t value = ldl_le_p(mem_buf);

    if (n < ALM_FP) {
        env->r[n] = value;
        return 4;
    }
    switch (n) {
    case ALM_FP:
        env->fp = value;
        break;
    case ALM_SP:
        *alm_cpu_sp(env) = value;
        break;
    case ALM_LR:
        env->lr = value;
        break;
    case ALM_IP:
        env->ip = value;
        break;
    case ALM_FLAGS:
        alm_cpu_set_flags(env, value);
        break;
    default:
        return 0;
    }
    return 4;
}

/*
 * System Registers: cr0-cr8, then ksp, as `alm-sys.xml` numbers them from
 * 16. cr6 is `usp`. cr7 loads the TLB and cr8 locks the debug port; neither
 * is saved and restored, so a write of either is refused. A control
 * register whose stored value would not change is not written, as in
 * `asc_gdb`, so a debugger that gives back what it read empties neither
 * the TLB nor the instruction cache.
 */

#define ALM_GDB_KSP ALM_CRS

int alm_cpu_gdb_read_sys(CPUState *cs, GByteArray *mem_buf, int n)
{
    CPUAlmState *env = cpu_env(cs);

    if (n < ALM_CRS) {
        return gdb_get_reg32(mem_buf, alm_cpu_read_cr(env, n));
    }
    if (n == ALM_GDB_KSP) {
        return gdb_get_reg32(mem_buf, env->ksp);
    }
    return 0;
}

/* The value a write of `value` would store, as `alm_cpu_write_cr` masks it. */
static uint32_t alm_stored_cr(int cr, uint32_t value)
{
    switch (cr) {
    case ALM_CR_CTRL:
        return value & ALM_CTRL_ALL;
    case ALM_CR_PT_ROOT:
        return value & 0xfffff000;
    case ALM_CR_SAVED_FLAGS:
        return value & ALM_FLAGS_ALL;
    case ALM_CR_CAUSE:
        return value & ALM_CAUSE_ALL;
    default:
        return value;
    }
}

int alm_cpu_gdb_write_sys(CPUState *cs, uint8_t *mem_buf, int n)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t value = ldl_le_p(mem_buf);

    if (n == ALM_CR_TLB_LOAD || n == ALM_CR_DBG_LOCK) {
        return 0;
    }
    if (n < ALM_CRS) {
        if (alm_stored_cr(n, value) == alm_cpu_read_cr(env, n)) {
            return 4;
        }
        return alm_cpu_write_cr(env, n, value) ? 4 : 0;
    }
    if (n == ALM_GDB_KSP) {
        env->ksp = value;
        return 4;
    }
    return 0;
}

/*
 * Dot-Product Unit: w0-w2 from 32 and x0-x2 from 36. The numbers 35 and 39
 * are kept for a fourth row and have no register.
 */

#define ALM_GDB_DOT_X 4

static uint32_t *alm_gdb_dot(CPUAlmState *env, int n)
{
    if (n >= 0 && n < ALM_DOT_ROWS) {
        return &env->dot_w[n];
    }
    if (n >= ALM_GDB_DOT_X && n < ALM_GDB_DOT_X + ALM_DOT_ROWS) {
        return &env->dot_x[n - ALM_GDB_DOT_X];
    }
    return NULL;
}

int alm_cpu_gdb_read_dot(CPUState *cs, GByteArray *mem_buf, int n)
{
    uint32_t *reg = alm_gdb_dot(cpu_env(cs), n);

    return reg ? gdb_get_reg32(mem_buf, *reg) : 0;
}

int alm_cpu_gdb_write_dot(CPUState *cs, uint8_t *mem_buf, int n)
{
    uint32_t *reg = alm_gdb_dot(cpu_env(cs), n);

    if (!reg) {
        return 0;
    }
    *reg = ldl_le_p(mem_buf);
    return 4;
}

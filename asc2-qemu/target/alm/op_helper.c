/*
 * The helpers of the translator of Alm: the count of retired instructions,
 * the bound of a run, the rows of the end file, the fetch from an address
 * that is not a multiple of 4, and in lockstep the fetch through the
 * instruction cache.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "exec/helper-proto.h"
#include "exec/translation-block.h"
#include "accel/tcg/cpu-loop.h"

/*
 * A jump to such an address raises the exception at the fetch, before the
 * address is translated, as `cpu_translate` of `asc.h` checks it.
 */
void HELPER(misaligned_fetch)(CPUAlmState *env)
{
    alm_raise_mem_exception(env, ALM_EXCP_MISALIGNED, env->ip,
                            MMU_INST_FETCH, 0, 0);
}

/*
 * In lockstep, before each instruction at an address that is a multiple of
 * 4: its fetch through the instruction cache (`alm_cpu_fetch`).
 */
void HELPER(fetch)(CPUAlmState *env, uint32_t addr)
{
#ifndef CONFIG_USER_ONLY
    alm_cpu_fetch(env, addr, GETPC());
#endif
}

/*
 * In lockstep, after each instruction but `int` and `hlt`, with `ip` at the
 * next one: the row of the trace, the devices' turn and the bound.
 */
void HELPER(retire)(CPUAlmState *env, uint32_t ip, uint32_t inst)
{
    env->inst = inst;
    alm_cpu_retire(env, ip, inst);
}

/*
 * Outside lockstep, at the start of a block that holds more instructions
 * than remain before the bound of `max-retired`: the block is left before
 * its first instruction, and the main loop translates it again at once,
 * with no interrupt between (CF_NOIRQ), holding only the instructions that
 * remain (the count of CF_COUNT_MASK). So the run ends at the bound with
 * the registers of the bound's instruction, as `asc_reftrace` ends it.
 */
void HELPER(bound_block)(CPUAlmState *env)
{
    CPUState *cs = env_cpu(env);

    cs->cflags_next_tb = cs->tcg_cflags | CF_NOIRQ |
                         (uint32_t)(env->max_retired - env->retired);
    cpu_loop_exit_restore(cs, GETPC());
}

/*
 * Outside lockstep, when the machine keeps the rows for `end-file`, after
 * each instruction but `int` and `hlt`, with `ip` at the next one. A block
 * adds the count of its instructions to `retired` where it ends, so an
 * instruction before that is `retired` plus its place in the block, and
 * the last one, after it, `retired` - 1.
 */
void HELPER(keep_row)(CPUAlmState *env, uint32_t ip, uint32_t inst,
                      int32_t offset)
{
    env->inst = inst;
    if (env->hooks && env->hooks->row) {
        env->hooks->row(env->opaque, env, env->retired + offset, ip);
    }
}

/*
 * Outside lockstep the translator counts the instructions of a block and
 * calls this at its end, with `ip` at the next instruction, when the count
 * has reached `check_at`. The block's last instruction retires to the
 * machine, which ends the run once the console has printed the text of
 * `until`; then the run ends at the bound of `max-retired`, which no block
 * passes, or the machine's check runs.
 */
void HELPER(retire_check)(CPUAlmState *env, uint32_t ip, uint32_t inst)
{
    const AlmHooks *hooks = env->hooks;

    env->inst = inst;
    if (hooks && hooks->retired) {
        hooks->retired(env->opaque, env, ip, inst);
    }
    if (!alm_cpu_at_bound(env) && hooks && hooks->check) {
        hooks->check(env->opaque, env);
    }
}

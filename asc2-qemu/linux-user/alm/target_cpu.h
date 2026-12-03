/*
 * The CPU state of a new thread, its thread pointer, and the stack pointer
 * of a process, as `copy_thread` and `sys_alm.c` of the kernel keep them.
 * User code runs in user mode, so its sp is usp.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_TARGET_CPU_H
#define ALM_TARGET_CPU_H

/*
 * A program has the addresses below the kernel's TASK_SIZE, 0x70000000;
 * the kernel keeps the rest. This is the last address of the program.
 */
#define MAX_RESERVED_VA(cpu) 0x6ffffffful

/*
 * A child gets a copy of its parent's registers, with 0 in r0, the result
 * of the call that made it, and its own stack if the parent gave one.
 */
static inline void cpu_clone_regs_child(CPUAlmState *env, target_ulong newsp,
                                        unsigned flags)
{
    if (newsp) {
        env->usp = newsp;
    }
    env->r[0] = 0;
}

static inline void cpu_clone_regs_parent(CPUAlmState *env, unsigned flags)
{
}

/*
 * Alm has no register for the thread pointer, so it is kept for each thread
 * beside the CPU, as on m68k. `clone` with CLONE_SETTLS sets it for a new
 * thread; `set_thread_area` and `get_thread_area` in cpu_loop.c write and
 * read it.
 */
static inline void cpu_set_tls(CPUAlmState *env, target_ulong newtls)
{
    TaskState *ts = get_task_state(env_cpu(env));

    ts->tp_value = newtls;
}

static inline abi_ulong get_sp_from_cpustate(CPUAlmState *state)
{
    return state->usp;
}

#endif /* ALM_TARGET_CPU_H */

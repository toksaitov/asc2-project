/*
 * The exceptions and interrupts of the Alm CPU: how an instruction raises
 * an exception, the trap entry, `int`, `iret` and the delivery of an
 * interrupt, as `cpu_raise_excpt`, `cpu_raise_mem_excpt`, `cpu_enter_trap`,
 * `cpu_int`, `cpu_iret` and `pic_deliver_irq` of `asc.h` do them.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "exec/helper-proto.h"
#include "accel/tcg/cpu-loop.h"
#ifndef CONFIG_USER_ONLY
#include "system/memory.h"
#endif

/* Raising */

/*
 * Leaves the instruction at `ip` and enters the trap. `retaddr` is the host
 * address in the code of a translation block, which gives back `ip`; 0
 * when `ip` is right already.
 */
static G_NORETURN void alm_exit(CPUAlmState *env, int excp, uintptr_t retaddr)
{
    CPUState *cs = env_cpu(env);

    cs->exception_index = excp;
    if (retaddr) {
        cpu_loop_exit_restore(cs, retaddr);
    }
    cpu_loop_exit(cs);
}

/* An exception with no cause bits: an invalid or a privileged instruction. */
G_NORETURN void alm_raise_exception(CPUAlmState *env, int excp,
                                    uintptr_t retaddr)
{
    env->excp_cause = 0;
    alm_exit(env, excp, retaddr);
}

/*
 * An exception of a memory access at `addr`: the cause gains W for a
 * write, F for a fetch and U in user mode, and `fault_addr` takes `addr`
 * unless the trap record is protected.
 */
G_NORETURN void alm_raise_mem_exception(CPUAlmState *env, int excp,
                                        uint32_t addr, MMUAccessType access,
                                        uint32_t cause, uintptr_t retaddr)
{
    if (access == MMU_DATA_STORE) {
        cause |= ALM_CAUSE_W;
    } else if (access == MMU_INST_FETCH) {
        cause |= ALM_CAUSE_F;
    }
    if (env->flags & ALM_FLAG_U) {
        cause |= ALM_CAUSE_U;
    }
    if (!(env->ctrl & ALM_CTRL_T)) {
        env->fault_addr = addr;
    }
    env->excp_cause = cause;
    alm_exit(env, excp, retaddr);
}

/* The translator calls this with `ip` on the instruction that raises. */
void HELPER(exception)(CPUAlmState *env, uint32_t excp)
{
    alm_raise_exception(env, excp, 0);
}

#ifndef CONFIG_USER_ONLY
/*
 * An access that no device answered, or that the device refused: a bus
 * error with the answer ERROR in the cause, as `cpu_access_mem` raises it.
 */
void alm_cpu_do_transaction_failed(CPUState *cs, hwaddr physaddr, vaddr addr,
                                   unsigned size, MMUAccessType access,
                                   int mmu_idx, MemTxAttrs attrs,
                                   MemTxResult response, uintptr_t retaddr)
{
    alm_raise_mem_exception(cpu_env(cs), ALM_EXCP_BUS_ERROR, addr, access,
                            ALM_BUS_STAT_ERROR << ALM_CAUSE_STAT_SHIFT,
                            retaddr);
}

/* A load or a store at an address that is not a multiple of its size. */
G_NORETURN void alm_cpu_do_unaligned_access(CPUState *cs, vaddr addr,
                                            MMUAccessType access, int mmu_idx,
                                            uintptr_t retaddr)
{
    alm_raise_mem_exception(cpu_env(cs), ALM_EXCP_MISALIGNED, addr, access, 0,
                            retaddr);
}

/* The Trap Entry */

/*
 * Enters the handler of `vec`: `resume_ip` and the flags are saved, the
 * cause takes `cause` and the vector, and the handler runs in kernel mode
 * with interrupts off and the trap record protected, from the address in
 * the vector table at physical 0. A trap while the record is protected is
 * a double fault, as is a vector table that no device answers; the CPU
 * then stops for good, the machine learns it, and the answer is false.
 */
static bool alm_enter_trap(CPUAlmState *env, uint32_t vec, uint32_t resume_ip,
                           uint32_t cause)
{
    CPUState *cs = env_cpu(env);
    uint32_t handler;
    MemTxResult res;

    env->fetch_run = false;
    memset(env->ic_valid, 0, sizeof(env->ic_valid));
    if (env->ctrl & ALM_CTRL_T) {
        env->double_fault = true;
    } else {
        env->saved_ip = resume_ip;
        env->saved_flags = env->flags;
        env->cause = cause | vec;
        alm_cpu_set_flags(env, env->flags & ~(ALM_FLAG_U | ALM_FLAG_I));
        env->ctrl |= ALM_CTRL_T;
        env->halted = false;
        cs->halted = 0;
        handler = address_space_ldl_le(cs->as, vec * 4,
                                       MEMTXATTRS_UNSPECIFIED, &res);
        if (res != MEMTX_OK) {
            env->double_fault = true;
        } else {
            env->ip = handler;
        }
    }
    if (!env->double_fault) {
        return true;
    }
    cs->halted = 1;
    if (!env->ended && env->hooks && env->hooks->stopped) {
        env->hooks->stopped(env->opaque, env);
    }
    return false;
}

/*
 * Takes the exception in `exception_index`, with `ip` on the instruction
 * that raised it, which runs again when the handler returns. The step
 * retires nothing; in lockstep it is a turn, and the devices step.
 */
void alm_cpu_do_interrupt(CPUState *cs)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t vec = cs->exception_index;
    uint32_t cause = env->excp_cause;

    cs->exception_index = -1;
    env->excp_cause = 0;
    if (!alm_enter_trap(env, vec, env->ip, cause)) {
        return;
    }
    if (env->lockstep && env->hooks && env->hooks->turn) {
        env->hooks->turn(env->opaque, env);
    }
}

/*
 * Takes an interrupt of the PIC at an instruction boundary, when I is set
 * and the trap record is free. The machine names the vector that the PIC
 * delivers and acknowledges it. A halted CPU resumes after its `hlt`.
 * The devices have had their turn already, so this is none.
 */
bool alm_cpu_exec_interrupt(CPUState *cs, int interrupt_request)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t resume_ip;
    int vec;

    if (!(interrupt_request & CPU_INTERRUPT_HARD) || env->double_fault ||
        env->ended || !(env->flags & ALM_FLAG_I) ||
        (env->ctrl & ALM_CTRL_T) || !env->hooks || !env->hooks->interrupt) {
        return false;
    }
    vec = env->hooks->interrupt(env->opaque, env);
    if (vec < 0) {
        return false;
    }
    resume_ip = env->halted ? env->ip + 4 : env->ip;
    alm_enter_trap(env, vec & 0xff, resume_ip, 0);
    return true;
}
#endif

/* Instructions */

#define ALM_INST_INT 0x85 // the opcode of `int`, of the immediate form

/*
 * `int N` enters the trap of vector 6 with N in the cause and the next
 * instruction as the resume address. It is done once the handler is
 * entered, so it retires with the handler as its jump target. In user
 * mode the trap is the system call of `cpu_loop`.
 */
void HELPER(do_int)(CPUAlmState *env, uint32_t num)
{
    uint32_t cause = num << ALM_CAUSE_INT_SHIFT;
#ifdef CONFIG_USER_ONLY
    env->excp_cause = cause;
    alm_exit(env, ALM_EXCP_INT, 0);
#else
    CPUState *cs = env_cpu(env);
    uint32_t inst = num << 16 | ALM_INST_INT;
    uint32_t ip = env->ip;

    if (alm_enter_trap(env, ALM_EXCP_INT, ip + 4, cause)) {
        env->inst = inst;
        alm_cpu_retire(env, ip, inst);
    }
    cpu_loop_exit(cs);
#endif
}

/*
 * `iret` returns from the trap: `ip` and all the flags, I and U among
 * them, from the record, which is free again. `sp` may name the other
 * stack pointer from now on.
 */
void HELPER(iret)(CPUAlmState *env)
{
    env->ip = env->saved_ip;
    alm_cpu_set_flags(env, env->saved_flags);
    env->ctrl &= ~ALM_CTRL_T;
    env->fetch_run = false;
    memset(env->ic_valid, 0, sizeof(env->ic_valid));
}

/*
 * The Alm CPU as a QEMU CPU: its reset, its type, the state that `info
 * registers` prints, and the end of a run that the machine reports.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qapi/error.h"
#include "qemu/qemu-print.h"
#include "cpu.h"
#include "exec/translation-block.h"
#include "exec/gdbstub.h"
#include "accel/tcg/cpu-ops.h"
#include "tcg/tcg.h"
#ifndef CONFIG_USER_ONLY
#include "hw/core/sysemu-cpu-ops.h"
#include "system/runstate.h"
#endif

/* Translation */

static void alm_cpu_set_pc(CPUState *cs, vaddr value)
{
    cpu_env(cs)->ip = value;
}

static vaddr alm_cpu_get_pc(CPUState *cs)
{
    return cpu_env(cs)->ip;
}

/*
 * The mode and the paging bit choose how an address translates and which
 * stack pointer `sp` names; lockstep makes one instruction a block, and
 * the rows of `end-file` a call after each instruction outside lockstep.
 */
static TCGTBCPUState alm_get_tb_cpu_state(CPUState *cs)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t flags = 0;

    if (env->flags & ALM_FLAG_U) {
        flags |= ALM_TB_USER;
    }
    if (env->ctrl & ALM_CTRL_P) {
        flags |= ALM_TB_PAGING;
    }
    if (env->lockstep) {
        flags |= ALM_TB_LOCKSTEP;
    }
    if (env->rows) {
        flags |= ALM_TB_ROWS;
    }
    return (TCGTBCPUState){ .pc = env->ip, .flags = flags };
}

static void alm_cpu_synchronize_from_tb(CPUState *cs,
                                        const TranslationBlock *tb)
{
    tcg_debug_assert(!tcg_cflags_has(cs, CF_PCREL));
    cpu_env(cs)->ip = tb->pc;
}

/*
 * Back to the instruction that faulted: its address, and the count of the
 * instructions of its block that completed before it, which the block
 * would have added to `retired` at its end.
 */
static void alm_restore_state_to_opc(CPUState *cs, const TranslationBlock *tb,
                                     const uint64_t *data)
{
    cpu_env(cs)->ip = data[0];
    cpu_env(cs)->retired += data[1];
}

static int alm_cpu_mmu_index(CPUState *cs, bool ifetch)
{
    return cpu_env(cs)->flags & ALM_FLAG_U ? MMU_USER_IDX
                                           : MMU_KERNEL_IDX;
}

/* The End of a Run */

/*
 * Counts one retired instruction, as `cpu.retired` of `asc.h` marks it,
 * gives the machine its row and, in lockstep, the devices their turn, and
 * ends the run at the bound of `max-retired`. A `hlt` that parks the CPU
 * at the bound ends the run as a park, since `asc_reftrace` checks the
 * bound before the next turn, which never comes.
 */
void alm_cpu_retire(CPUAlmState *env, uint32_t ip, uint32_t inst)
{
    const AlmHooks *hooks = env->hooks;

    ++env->retired;
    env->wait_steps = 0;
    if (hooks && hooks->retired) {
        hooks->retired(env->opaque, env, ip, inst);
    }
    if (env->lockstep && hooks && hooks->turn) {
        hooks->turn(env->opaque, env);
    }
    if (!(env->halted && (!(env->flags & ALM_FLAG_I) ||
                          (env->ctrl & ALM_CTRL_T)))) {
        alm_cpu_at_bound(env);
    }
}

/*
 * Ends the run with 4 when the count has reached the bound of
 * `max-retired`; true when the run has ended. `asc_reftrace` checks the
 * bound before each turn. QEMU checks it after each retirement in
 * lockstep, and outside lockstep at the end of a block, which holds no
 * more instructions than remain before the bound (`alm_tr_tb_start`): no
 * instruction after the bound runs, nor faults.
 */
bool alm_cpu_at_bound(CPUAlmState *env)
{
    if (!env->ended && env->max_retired &&
        env->retired >= env->max_retired) {
        fprintf(stderr, "The retirement limit was reached "
                        "before the program parked the CPU\n");
        alm_cpu_end(env, ALM_EXIT_NO_END);
    }
    return env->ended;
}

#ifndef CONFIG_USER_ONLY
/*
 * Reports the end of the run: with no debugger attached, QEMU exits with
 * the run's status when the current block returns; with one, the machine
 * stops for it instead, so that it can read the state the run ended in.
 */
static void alm_cpu_report_end(CPUAlmState *env)
{
    if (gdb_attached()) {
        qemu_system_debug_request();
    } else {
        qemu_system_shutdown_request_with_code(SHUTDOWN_CAUSE_GUEST_SHUTDOWN,
                                               env->end_status);
    }
}

/*
 * The machine resumes, by a debugger's continue or step, or as it
 * detaches. A run that has ended does nothing more, so its end is
 * reported again: the stop to a debugger still attached, and the saved
 * status once none is.
 */
static void alm_cpu_vm_state_change(void *opaque, bool running,
                                    RunState state)
{
    CPUAlmState *env = opaque;

    if (running && env->ended) {
        alm_cpu_report_end(env);
    }
}
#endif

/*
 * Ends the run once with the exit status of `asc_reftrace`, which is kept
 * until a system reset starts a new run. The CPU stops where it is.
 */
void alm_cpu_end(CPUAlmState *env, int status)
{
    if (env->ended) {
        return;
    }
    env->ended = true;
    if (env->hooks && env->hooks->end) {
        status = env->hooks->end(env->opaque, env, status);
    }
    env->end_status = status;
#ifdef CONFIG_USER_ONLY
    exit(status);
#else
    alm_cpu_report_end(env);
    env_cpu(env)->halted = 1;
    cpu_exit(env_cpu(env));
#endif
}

/*
 * Writes `flags`. A change of U changes the stack pointer that `sp` names;
 * the translator ends the block after every instruction that can do it.
 */
void alm_cpu_set_flags(CPUAlmState *env, uint32_t flags)
{
    env->flags = flags & ALM_FLAGS_ALL;
}

#ifndef CONFIG_USER_ONLY
/* Halting */

/*
 * An interrupt wakes a halted CPU only when it can be delivered: with I set
 * and the trap record free, as `pic_deliver_irq` of `asc.h` has it.
 */
static bool alm_cpu_can_wake(CPUState *cs)
{
    CPUAlmState *env = cpu_env(cs);

    return !env->double_fault && (env->flags & ALM_FLAG_I) &&
           !(env->ctrl & ALM_CTRL_T) &&
           cpu_test_interrupt(cs, CPU_INTERRUPT_HARD);
}

/*
 * In lockstep the devices take a turn at each step of a halted CPU, as in
 * `asc_reftrace`, so the CPU has work until the run ends. Otherwise it has
 * work when an interrupt can wake it.
 */
static bool alm_cpu_has_work(CPUState *cs)
{
    CPUAlmState *env = cpu_env(cs);

    if (env->ended) {
        return false;
    }
    if (env->lockstep && env->halted) {
        return true;
    }
    return alm_cpu_can_wake(cs);
}

/* One step of a halted CPU; true wakes it. */
static bool alm_cpu_exec_halt(CPUState *cs)
{
    CPUAlmState *env = cpu_env(cs);

    if (env->ended) {
        return false;
    }
    if (env->lockstep) {
        // the turn of the last step, the retiring hlt's among them, has
        // delivered: the CPU takes the interrupt now, with no turn between
        if (alm_cpu_can_wake(cs)) {
            return true;
        }
        if (++env->wait_steps > ALM_MAX_WAIT_STEPS) {
            fprintf(stderr,
                    "The CPU is halted and no interrupt wakes it\n");
            alm_cpu_end(env, ALM_EXIT_NO_END);
            return false;
        }
        if (env->hooks && env->hooks->turn) {
            env->hooks->turn(env->opaque, env);
        }
        if (env->ended) {
            return false;
        }
    }
    return alm_cpu_can_wake(cs);
}

/* The output of the PIC, INTR: the one interrupt input of the CPU. */
static void alm_cpu_set_irq(void *opaque, int n, int level)
{
    CPUState *cs = opaque;

    if (level) {
        cpu_interrupt(cs, CPU_INTERRUPT_HARD);
    } else {
        cpu_reset_interrupt(cs, CPU_INTERRUPT_HARD);
    }
}
#endif

/* Reset */

/*
 * The reset state of `cpu_init` in `asc.h`, which starts a new run: the
 * count, the waits and the end are cleared; the machine's choices are kept.
 */
static void alm_cpu_reset_hold(Object *obj, ResetType type)
{
    CPUState *cs = CPU(obj);
    CPUAlmState *env = cpu_env(cs);
    AlmCPUClass *acc = ALM_CPU_GET_CLASS(obj);

    if (acc->parent_phases.hold) {
        acc->parent_phases.hold(obj, type);
    }

    memset(env, 0, offsetof(CPUAlmState, end_reset_fields));
    env->ip = ALM_RESET_IP;
    env->flags = ALM_RESET_FLAGS;
    env->ctrl = ALM_RESET_CTRL;
    cs->exception_index = -1;
}

/* State */

/* `info registers`, in the layout of `cpu_to_string` of `asc.h`. */
void alm_cpu_dump_state(CPUState *cs, FILE *f, int flags)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t fl = env->flags;
    uint32_t ctrl = env->ctrl;
    const char *state = env->double_fault ? " (double fault)" :
                        env->halted ? " (halted)" : "";

    qemu_fprintf(f, "CPU State:\n");
    qemu_fprintf(f, " General-Purpose Registers:\n");
    for (int i = 0; i < 4; ++i) {
        qemu_fprintf(f, "  r%d: 0x%08x  r%d: 0x%08x\n",
                     i, env->r[i], i + 4, env->r[i + 4]);
    }
    qemu_fprintf(f, " Special-Purpose Registers:\n");
    qemu_fprintf(f, "  fp: 0x%08x  lr: 0x%08x\n", env->fp, env->lr);
    qemu_fprintf(f, "  sp: 0x%08x (kernel mode)\n", env->ksp);
    qemu_fprintf(f, "  sp: 0x%08x (user mode)\n", env->usp);
    qemu_fprintf(f, "  ip: 0x%08x%s\n", env->ip, state);
    qemu_fprintf(f, "  flags: %u%u%u%u%u%u, 0x%02x\n",
                 !!(fl & ALM_FLAG_U), !!(fl & ALM_FLAG_I),
                 !!(fl & ALM_FLAG_O), !!(fl & ALM_FLAG_S),
                 !!(fl & ALM_FLAG_Z), !!(fl & ALM_FLAG_C), fl);
    qemu_fprintf(f, "         UIOSZC\n");
    qemu_fprintf(f, " Control Registers:\n");
    qemu_fprintf(f, "  cr0: %u%u%u%u%u%u, 0x%02x (control)\n",
                 !!(ctrl & ALM_CTRL_A), !!(ctrl & ALM_CTRL_C),
                 !!(ctrl & ALM_CTRL_T), !!(ctrl & ALM_CTRL_F),
                 !!(ctrl & ALM_CTRL_S), !!(ctrl & ALM_CTRL_P), ctrl);
    qemu_fprintf(f, "       ACTFSP\n");
    qemu_fprintf(f, "  cr1: 0x%08x (saved ip)\n", env->saved_ip);
    qemu_fprintf(f, "  cr2: 0x%08x (fault address)\n", env->fault_addr);
    qemu_fprintf(f, "  cr3: 0x%08x (top page table)\n", env->pt_root);
    qemu_fprintf(f, "  cr4: 0x%08x (saved flags)\n", env->saved_flags);
    qemu_fprintf(f, "  cr5: 0x%08x (cause)\n", env->cause);
    qemu_fprintf(f, "  cr8: %u (debug lock)\n", env->dbg_locked);
    qemu_fprintf(f, " Dot-Product Unit:\n");
    for (int i = 0; i < ALM_DOT_ROWS; ++i) {
        qemu_fprintf(f, "  w%d: 0x%08x  x%d: 0x%08x\n",
                     i, env->dot_w[i], i, env->dot_x[i]);
    }
    qemu_fprintf(f, " Translation Lookaside Buffer:");
    for (int i = 0; i < ALM_TLB_SIZE; ++i) {
        const AlmTLBEntry *e = &env->tlb[i];
        char next = i == env->tlb_next ? '>' : ' ';

        if (e->valid) {
            qemu_fprintf(f, "\n  %c%d: 0x%08x -> 0x%08x %c%c", next, i,
                         e->vpn << 12, e->pfn << 12,
                         e->user ? 'U' : '-', e->writable ? 'W' : '-');
        } else {
            qemu_fprintf(f, "\n  %c%d: empty", next, i);
        }
    }
    qemu_fprintf(f, "\n Internal Data:\n  retired: %" PRIu64 "\n",
                 env->retired);
}

/* Type */

static void alm_cpu_realizefn(DeviceState *dev, Error **errp)
{
    CPUState *cs = CPU(dev);
    AlmCPUClass *acc = ALM_CPU_GET_CLASS(dev);
    Error *local_err = NULL;

    cpu_exec_realizefn(cs, &local_err);
    if (local_err != NULL) {
        error_propagate(errp, local_err);
        return;
    }

    gdb_register_coprocessor(cs, alm_cpu_gdb_read_sys, alm_cpu_gdb_write_sys,
                             gdb_find_static_feature("alm-sys.xml"));
    gdb_register_coprocessor(cs, alm_cpu_gdb_read_dot, alm_cpu_gdb_write_dot,
                             gdb_find_static_feature("alm-dot.xml"));
#ifndef CONFIG_USER_ONLY
    qemu_add_vm_change_state_handler(alm_cpu_vm_state_change, cpu_env(cs));
#endif

    qemu_init_vcpu(cs);
    cpu_reset(cs);

    acc->parent_realize(dev, errp);
}

static void alm_cpu_initfn(Object *obj)
{
#ifndef CONFIG_USER_ONLY
    qdev_init_gpio_in(DEVICE(obj), alm_cpu_set_irq, 1);
#endif
}

static ObjectClass *alm_cpu_class_by_name(const char *cpu_model)
{
    ObjectClass *oc;
    char *typename;

    typename = g_strdup_printf(ALM_CPU_TYPE_NAME("%s"), cpu_model);
    oc = object_class_by_name(typename);
    g_free(typename);
    return oc;
}

#ifndef CONFIG_USER_ONLY
static const struct SysemuCPUOps alm_sysemu_ops = {
    .has_work = alm_cpu_has_work,
    .get_phys_addr_debug = alm_cpu_get_phys_addr_debug,
};
#endif

static const TCGCPUOps alm_tcg_ops = {
    .guest_default_memory_order = 0,
    .mttcg_supported = true,

    .initialize = alm_translate_init,
    .translate_code = alm_translate_code,
    .get_tb_cpu_state = alm_get_tb_cpu_state,
    .synchronize_from_tb = alm_cpu_synchronize_from_tb,
    .restore_state_to_opc = alm_restore_state_to_opc,
    .mmu_index = alm_cpu_mmu_index,

#ifndef CONFIG_USER_ONLY
    .tlb_fill = alm_cpu_tlb_fill,
    .pointer_wrap = cpu_pointer_wrap_uint32,
    .cpu_exec_interrupt = alm_cpu_exec_interrupt,
    .cpu_exec_halt = alm_cpu_exec_halt,
    .cpu_exec_reset = cpu_reset,
    .do_interrupt = alm_cpu_do_interrupt,
    .do_transaction_failed = alm_cpu_do_transaction_failed,
    .do_unaligned_access = alm_cpu_do_unaligned_access,
#endif
};

/* The `<architecture>` of the served `target.xml`, as in `asc_gdb`'s. */
static const char *alm_gdb_arch_name(CPUState *cs)
{
    return "alm";
}

static void alm_cpu_class_init(ObjectClass *oc, const void *data)
{
    AlmCPUClass *acc = ALM_CPU_CLASS(oc);
    CPUClass *cc = CPU_CLASS(acc);
    DeviceClass *dc = DEVICE_CLASS(oc);
    ResettableClass *rc = RESETTABLE_CLASS(oc);

    device_class_set_parent_realize(dc, alm_cpu_realizefn,
                                    &acc->parent_realize);
    resettable_class_set_parent_phases(rc, NULL, alm_cpu_reset_hold, NULL,
                                       &acc->parent_phases);

    cc->class_by_name = alm_cpu_class_by_name;
    cc->dump_state = alm_cpu_dump_state;
    cc->set_pc = alm_cpu_set_pc;
    cc->get_pc = alm_cpu_get_pc;
    cc->gdb_read_register = alm_cpu_gdb_read_register;
    cc->gdb_write_register = alm_cpu_gdb_write_register;
    cc->gdb_core_xml_file = "alm-core.xml";
    cc->gdb_arch_name = alm_gdb_arch_name;
#ifndef CONFIG_USER_ONLY
    cc->memory_rw_debug = alm_cpu_memory_rw_debug;
    cc->sysemu_ops = &alm_sysemu_ops;
#endif
    cc->tcg_ops = &alm_tcg_ops;
}

static const TypeInfo alm_cpu_type_infos[] = {
    {
        .name = TYPE_ALM_CPU,
        .parent = TYPE_CPU,
        .instance_size = sizeof(AlmCPU),
        .instance_align = __alignof(AlmCPU),
        .instance_init = alm_cpu_initfn,
        .abstract = true,
        .class_size = sizeof(AlmCPUClass),
        .class_init = alm_cpu_class_init,
    },
    {
        .parent = TYPE_ALM_CPU,
        .name = ALM_CPU_TYPE_NAME("asc2"),
    },
};

DEFINE_TYPES(alm_cpu_type_infos)

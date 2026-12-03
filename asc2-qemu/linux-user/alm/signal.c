/*
 * The signal frames of an Alm process, as `arch/alm/kernel/signal.c` of the
 * kernel lays them out, with the array of the dot-product unit as
 * `array.c` keeps it in a frame.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu.h"
#include "user-internals.h"
#include "signal-common.h"
#include "linux-user/trace.h"
#include "target_ptrace.h"

/* `li NR r7` and `int 0x80`, as the assembler encodes them. */
#define INSN_LI_R7(imm) (((uint32_t)(imm) << 16) | (7 << 8) | 0x90)
#define INSN_INT(imm)   (((uint32_t)(imm) << 16) | 0x85)

struct target_sigcontext {
    struct target_user_regs_struct regs;
};

/* The ucontext of asm-generic, which the kernel and musl use. */
struct target_ucontext {
    abi_ulong uc_flags;
    abi_ulong uc_link;
    target_stack_t uc_stack;
    struct target_sigcontext uc_mcontext;
    target_sigset_t uc_sigmask;
};

/* The mark of first use and w0, w1, w2, x0, x1 and x2 of the array. */
struct target_array_context {
    abi_ulong used;
    abi_ulong regs[2 * ALM_DOT_ROWS];
};

/*
 * The frame of a signal. A handler is a C function, handler(sig, info, uc),
 * which takes its arguments from the stack, so the frame starts with them,
 * as if a caller had pushed them. `lr` holds the address of `retcode`, the
 * two instructions of the system call `rt_sigreturn`, so the handler
 * returns into them with the stack pointer at the frame again.
 */
struct target_rt_sigframe {
    abi_ulong sig;
    abi_ulong pinfo;
    abi_ulong puc;
    target_siginfo_t info;
    struct target_ucontext uc;
    struct target_array_context array;
    uint32_t retcode[2];
};

static void setup_sigcontext(struct target_sigcontext *sc, CPUAlmState *env)
{
    int i;

    for (i = 0; i < 8; ++i) {
        __put_user(env->r[i], &sc->regs.r[i]);
    }
    __put_user(env->fp, &sc->regs.fp);
    __put_user(env->usp, &sc->regs.sp);
    __put_user(env->lr, &sc->regs.lr);
    __put_user(env->ip, &sc->regs.ip);
    __put_user(env->flags, &sc->regs.flags);
}

/* Of the flags a program owns the four of arithmetic; the rest stay. */
static void restore_sigcontext(CPUAlmState *env, struct target_sigcontext *sc)
{
    uint32_t flags;
    int i;

    for (i = 0; i < 8; ++i) {
        __get_user(env->r[i], &sc->regs.r[i]);
    }
    __get_user(env->fp, &sc->regs.fp);
    __get_user(env->usp, &sc->regs.sp);
    __get_user(env->lr, &sc->regs.lr);
    __get_user(env->ip, &sc->regs.ip);
    __get_user(flags, &sc->regs.flags);
    alm_cpu_set_flags(env, (flags & ALM_FLAG_ARITH) |
                           (env->flags & ~ALM_FLAG_ARITH));
}

/* The handler runs with the array it finds; the frame keeps the program's. */
static void setup_array(struct target_array_context *ac, CPUAlmState *env)
{
    int i;

    __put_user(env->dot_used, &ac->used);
    for (i = 0; i < ALM_DOT_ROWS; ++i) {
        __put_user(env->dot_w[i], &ac->regs[i]);
        __put_user(env->dot_x[i], &ac->regs[ALM_DOT_ROWS + i]);
    }
}

/*
 * Puts back the array of the frame. A program that was not marked before
 * the handler is not marked after it, and its registers are zero again, as
 * a program that has not used the array has them.
 */
static void restore_array(CPUAlmState *env, struct target_array_context *ac)
{
    abi_ulong used;
    int i;

    __get_user(used, &ac->used);
    for (i = 0; i < ALM_DOT_ROWS; ++i) {
        __get_user(env->dot_w[i], &ac->regs[i]);
        __get_user(env->dot_x[i], &ac->regs[ALM_DOT_ROWS + i]);
        if (!used) {
            env->dot_w[i] = 0;
            env->dot_x[i] = 0;
        }
    }
    env->dot_used = used != 0;
}

void setup_rt_frame(int sig, struct target_sigaction *ka,
                    target_siginfo_t *info, target_sigset_t *set,
                    CPUAlmState *env)
{
    struct target_rt_sigframe *frame;
    abi_ulong frame_addr;
    int i;

    frame_addr = target_sigsp(get_sp_from_cpustate(env), ka);
    frame_addr = (frame_addr - sizeof(*frame)) & ~7u;
    trace_user_setup_rt_frame(env, frame_addr);
    if (!lock_user_struct(VERIFY_WRITE, frame, frame_addr, 0)) {
        force_sigsegv(sig);
        return;
    }

    __put_user(sig, &frame->sig);
    __put_user(frame_addr + offsetof(struct target_rt_sigframe, info),
               &frame->pinfo);
    __put_user(frame_addr + offsetof(struct target_rt_sigframe, uc),
               &frame->puc);
    frame->info = *info;

    __put_user(0, &frame->uc.uc_flags);
    __put_user(0, &frame->uc.uc_link);
    target_save_altstack(&frame->uc.uc_stack, env);
    setup_sigcontext(&frame->uc.uc_mcontext, env);
    for (i = 0; i < TARGET_NSIG_WORDS; ++i) {
        __put_user(set->sig[i], &frame->uc.uc_sigmask.sig[i]);
    }
    setup_array(&frame->array, env);

    __put_user(INSN_LI_R7(TARGET_NR_rt_sigreturn), &frame->retcode[0]);
    __put_user(INSN_INT(0x80), &frame->retcode[1]);
    unlock_user_struct(frame, frame_addr, 1);

    env->ip = ka->_sa_handler;
    env->usp = frame_addr;
    env->lr = frame_addr + offsetof(struct target_rt_sigframe, retcode);
}

long do_rt_sigreturn(CPUAlmState *env)
{
    struct target_rt_sigframe *frame;
    target_sigset_t target_set;
    abi_ulong frame_addr;
    sigset_t blocked;
    int i;

    frame_addr = env->usp;
    trace_user_do_rt_sigreturn(env, frame_addr);
    if (!lock_user_struct(VERIFY_READ, frame, frame_addr, 1)) {
        goto badframe;
    }

    for (i = 0; i < TARGET_NSIG_WORDS; ++i) {
        __get_user(target_set.sig[i], &frame->uc.uc_sigmask.sig[i]);
    }
    target_to_host_sigset_internal(&blocked, &target_set);
    set_sigmask(&blocked);

    restore_sigcontext(env, &frame->uc.uc_mcontext);
    if (target_restore_altstack(&frame->uc.uc_stack, env)) {
        unlock_user_struct(frame, frame_addr, 0);
        goto badframe;
    }
    restore_array(env, &frame->array);

    unlock_user_struct(frame, frame_addr, 0);
    return -QEMU_ESIGRETURN;

badframe:
    // the kernel answers a bad frame with SIGSEGV and 0 in r0
    force_sig(TARGET_SIGSEGV);
    return 0;
}

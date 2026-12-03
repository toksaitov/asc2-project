/*
 * The loop that runs an Alm process: it runs the CPU until an exception and
 * turns the exception into a system call or a signal, as `traps.c` of the
 * kernel with the MMU does.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu.h"
#include "user-internals.h"
#include "user/cpu_loop.h"
#include "signal-common.h"
#include "host-signal.h"
#include "exec/mmap-lock.h"

/* The operands of `int`: the system call, and the breakpoint, as on x86. */
#define SYSCALL_INT    0x80
#define BREAKPOINT_INT 3

/*
 * The host's SIGBUS of an exchange: where alm_atomic_cmpxchg_32 goes on
 * while this thread makes one, NULL at other times; the host's address of
 * the word that it exchanges; and the action of QEMU that alm_sigbus passes
 * every other SIGBUS to.
 */
static __thread sigjmp_buf *cmpxchg_fault;
static __thread void *cmpxchg_word;
static struct sigaction qemu_sigbus;

/*
 * QEMU ends itself on a SIGBUS of the host that no translated code caused,
 * so the exchange, which runs here, has this handler before QEMU's. The
 * exchange faults with BUS_ADRERR at its word when the host has no page to
 * bring in there, and the fault goes back to it with the signal mask of
 * the moment of the fault, as QEMU's handler restores it. Every other
 * SIGBUS goes on to QEMU, even while an exchange runs: one that another
 * process sent with kill(), whose si_code is not above 0, and
 * BUS_MCEERR_AO, which the host may send at any moment with the address
 * of a page whose memory has failed.
 */
static void alm_sigbus(int sig, siginfo_t *info, void *context)
{
    if (cmpxchg_fault && info->si_code == BUS_ADRERR &&
        info->si_addr == cmpxchg_word) {
        sigprocmask(SIG_SETMASK, host_signal_mask(context), NULL);
        siglongjmp(*cmpxchg_fault, 1);
    }
    qemu_sigbus.sa_sigaction(sig, info, context);
}

/*
 * If the word at `addr` holds `old`, stores `new` there, and returns what
 * the word held, as `sys_atomic_cmpxchg_32` of the kernel does. The host's
 * own compare-and-exchange does both in one step, so no other thread and
 * no other process that shares the page can change the word in between.
 * mmap_lock keeps the rights of the page as they were checked until the
 * exchange is done. The word must be one that the program may write,
 * whether it holds `old` or not, as for `lock cmpxchg` on x86: a misaligned
 * word, or one that the program may not write, gives SIGSEGV. Every value
 * is a result, so a bad word is answered with the signal; the result,
 * -EFAULT, means nothing.
 *
 * A page may pass the check and still fault: one that the program may
 * write but that lies wholly past the end of its file has nothing for the
 * host to bring in, and the host gives SIGBUS. The kernel finds that it
 * cannot bring the page in, and gives SIGSEGV with SEGV_ACCERR, so the
 * exchange does the same once alm_sigbus has brought it back here.
 */
static uint32_t alm_atomic_cmpxchg_32(CPUState *cs, abi_ulong addr,
                                      uint32_t old, uint32_t new)
{
    sigjmp_buf fault;
    uint32_t value;

    if (addr & 3) {
        goto bad;
    }

    mmap_lock();
    if (!access_ok(cs, VERIFY_WRITE, addr, 4)) {
        mmap_unlock();
        goto bad;
    }
    if (sigsetjmp(fault, 0)) {
        cmpxchg_fault = NULL;
        mmap_unlock();
        goto bad;
    }
    cmpxchg_word = g2h(cs, addr);
    cmpxchg_fault = &fault;
    // alm_sigbus must see both before the exchange can fault
    signal_barrier();
    // the word is little-endian in the program's memory, as Alm keeps it
    value = qatomic_cmpxchg((uint32_t *)cmpxchg_word, tswap32(old),
                            tswap32(new));
    cmpxchg_fault = NULL;
    mmap_unlock();
    return tswap32(value);
bad:
    force_sig_fault(TARGET_SIGSEGV, TARGET_SEGV_ACCERR, addr);
    return -TARGET_EFAULT;
}

/*
 * A system call: the number in r7, the arguments in r0 to r5, the result in
 * r0. The three calls that only Alm has are done here, those of `sys_alm.c`,
 * and their results go to r0 as they are: the word that cmpxchg finds may
 * have any value, that of a code below among them, and the kernel forgets
 * the call so that it is never made again. QEMU does the rest, and only its
 * result may be a code that asks for the call to be made again or for r0
 * to be left alone.
 */
static void alm_syscall(CPUAlmState *env, abi_ulong int_ip)
{
    TaskState *ts = get_task_state(env_cpu(env));
    abi_long ret;

    switch (env->r[7]) {
    case TARGET_NR_set_thread_area:
        ts->tp_value = env->r[0];
        env->r[0] = 0;
        break;
    case TARGET_NR_get_thread_area:
        env->r[0] = ts->tp_value;
        break;
    case TARGET_NR_atomic_cmpxchg_32:
        env->r[0] = alm_atomic_cmpxchg_32(env_cpu(env), env->r[0],
                                          env->r[1], env->r[2]);
        break;
    default:
        ret = do_syscall(env, env->r[7], env->r[0], env->r[1], env->r[2],
                         env->r[3], env->r[4], env->r[5], 0, 0);
        if (ret == -QEMU_ERESTARTSYS) {
            env->ip = int_ip;
        } else if (ret != -QEMU_ESIGRETURN && ret != -QEMU_ESETPC) {
            env->r[0] = ret;
        }
        break;
    }
}

/*
 * A load or a store that faults raises no exception of the CPU here: the
 * user mode has no address translation and no bus of its own. The access
 * faults on the host, and QEMU's common code gives the program the signal,
 * as `traps.c` and `fault.c` of the kernel give it: SIGSEGV for an address
 * with no page, every one from the kernel's TASK_SIZE, 0x70000000, on
 * among them, SIGBUS with BUS_ADRALN for a misaligned load or store, and
 * SIGBUS with BUS_ADRERR for a page past the end of its file.
 */
void cpu_loop(CPUAlmState *env)
{
    CPUState *cs = env_cpu(env);
    abi_ulong int_ip;
    int trapnr;

    for (;;) {
        cpu_exec_start(cs);
        trapnr = cpu_exec(cs);
        cpu_exec_end(cs);
        qemu_process_cpu_events(cs);

        switch (trapnr) {
        case ALM_EXCP_INT:
            /*
             * `int N` arrives with ip on the int and N in the cause, where
             * the kernel finds it too, and the program goes on after the
             * int. The word of the int is not read again: another thread
             * may have changed it, or unmapped its page, since it ran.
             */
            int_ip = env->ip;
            env->ip = int_ip + 4;
            switch ((env->excp_cause >> ALM_CAUSE_INT_SHIFT) & 0xff) {
            case SYSCALL_INT:
                alm_syscall(env, int_ip);
                if (cpu_single_stepping(cs)) {
                    force_sig_fault(TARGET_SIGTRAP, TARGET_TRAP_BRKPT,
                                    env->ip);
                }
                break;
            case BREAKPOINT_INT:
                force_sig_fault(TARGET_SIGTRAP, TARGET_TRAP_BRKPT, int_ip);
                break;
            default:
                force_sig_fault(TARGET_SIGILL, TARGET_ILL_ILLTRP, int_ip);
                break;
            }
            break;
        case ALM_EXCP_INVALID_INSTR:
            force_sig_fault(TARGET_SIGILL, TARGET_ILL_ILLOPC, env->ip);
            break;
        case ALM_EXCP_PRIVILEGED:
            // a system instruction: the kernel answers it with SIGILL
            force_sig_fault(TARGET_SIGILL, TARGET_ILL_PRVOPC, env->ip);
            break;
        case ALM_EXCP_MISALIGNED:
            // a jump to an address that is not a multiple of 4
            force_sig_fault(TARGET_SIGBUS, TARGET_BUS_ADRALN, env->fault_addr);
            break;
        case EXCP_INTERRUPT:
            // a signal waits; it is delivered below
            break;
        case EXCP_DEBUG:
            force_sig_fault(TARGET_SIGTRAP, TARGET_TRAP_BRKPT, env->ip);
            break;
        case EXCP_ATOMIC:
            cpu_exec_step_atomic(cs);
            break;
        default:
            EXCP_DUMP(env, "\nqemu: unhandled CPU exception %#x - aborting\n",
                      trapnr);
            exit(EXIT_FAILURE);
        }
        process_pending_signals(env);
    }
}

/*
 * The process starts as `start_thread` of the kernel starts it: in user
 * mode with interrupts on, at the ELF entry, with the stack given and every
 * other register zero. A of `cr0` is set, since the kernel gives a program
 * the array on its first use: here nothing traps, and the helpers of the
 * array set the mark on that use.
 *
 * alm_sigbus is put before the handler that QEMU has given SIGBUS by now,
 * once for the process: QEMU never changes that handler again, and the
 * threads and the children of fork share it.
 */
void init_main_thread(CPUState *cs, struct image_info *info)
{
    CPUArchState *env = cpu_env(cs);
    struct sigaction act;

    env->ip = info->entry;
    env->usp = info->start_stack;
    env->ctrl |= ALM_CTRL_A;
    alm_cpu_set_flags(env, ALM_FLAG_U | ALM_FLAG_I);

    sigaction(SIGBUS, NULL, &qemu_sigbus);
    act = qemu_sigbus;
    act.sa_sigaction = alm_sigbus;
    sigaction(SIGBUS, &act, NULL);
}

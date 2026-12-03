/*
 * The system side of the Alm CPU: the TLB as `cpu_find_tlb_entry`,
 * `cpu_load_tlb_entry` and `cpu_flush_tlb` of `asc.h` keep it, the control
 * registers as `cpu_get_ctrl_reg` and `cpu_set_ctrl_reg` read and write
 * them, and `mfc`, `mtc`, `inb`, `outb` and `hlt`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "exec/helper-proto.h"
#include "accel/tcg/cpu-loop.h"
#ifndef CONFIG_USER_ONLY
#include "exec/cputlb.h"
#include "exec/target_page.h"
#include "system/address-spaces.h"
#include "system/memory.h"
#endif

/* Translation Lookaside Buffer */

/*
 * Drops the page `vpn` from QEMU's TLB in both modes, and its blocks from
 * the cache of jumps, so that the next fetch there translates again: QEMU
 * holds only what the CPU's TLB holds.
 */
static void alm_tlb_flush_page(CPUAlmState *env, uint32_t vpn)
{
#ifndef CONFIG_USER_ONLY
    tlb_flush_page_by_mmuidx(env_cpu(env), vpn << 12,
                             1 << MMU_KERNEL_IDX | 1 << MMU_USER_IDX);
#endif
}

/* Empties the CPU's TLB and QEMU's. */
static void alm_tlb_flush(CPUAlmState *env)
{
    int i;

    for (i = 0; i < ALM_TLB_SIZE; ++i) {
        env->tlb[i].valid = false;
    }
    env->tlb_next = 0;
#ifndef CONFIG_USER_ONLY
    tlb_flush(env_cpu(env));
#endif
}

/* The entry of the page `vpn`, or NULL: the CPU compares all at once. */
AlmTLBEntry *alm_tlb_find(CPUAlmState *env, uint32_t vpn)
{
    int i;

    for (i = 0; i < ALM_TLB_SIZE; ++i) {
        if (env->tlb[i].valid && env->tlb[i].vpn == vpn) {
            return &env->tlb[i];
        }
    }
    return NULL;
}

/*
 * Loads the translation of a present PTE for the page `vpn`: over the
 * entry that holds the page already, so a page never has two, or else
 * over the next one in turn. The page it replaces and the page it loads
 * leave QEMU's TLB. A PTE that is not present loads nothing.
 */
void alm_tlb_load(CPUAlmState *env, uint32_t vpn, uint32_t pte)
{
    AlmTLBEntry *entry;

    if (!(pte & ALM_PTE_P)) {
        return;
    }
    entry = alm_tlb_find(env, vpn);
    if (!entry) {
        entry = &env->tlb[env->tlb_next];
        env->tlb_next = (env->tlb_next + 1) % ALM_TLB_SIZE;
        if (entry->valid) {
            alm_tlb_flush_page(env, entry->vpn);
        }
    }
    alm_tlb_flush_page(env, vpn);
    entry->valid = true;
    entry->vpn = vpn;
    entry->pfn = pte >> 12;
    entry->writable = pte & ALM_PTE_W;
    entry->user = pte & ALM_PTE_U;
}

/*
 * Whether the rights of an entry refuse an access: user mode needs U, and
 * a write needs W.
 */
bool alm_tlb_refused(MMUAccessType access, bool user, bool writable,
                     bool user_page)
{
    return (user && !user_page) || (access == MMU_DATA_STORE && !writable);
}

/* Control Registers */

uint32_t alm_cpu_read_cr(CPUAlmState *env, int cr)
{
    switch (cr) {
    case ALM_CR_CTRL:
        return env->ctrl;
    case ALM_CR_SAVED_IP:
        return env->saved_ip;
    case ALM_CR_FAULT_ADDR:
        return env->fault_addr;
    case ALM_CR_PT_ROOT:
        return env->pt_root;
    case ALM_CR_SAVED_FLAGS:
        return env->saved_flags;
    case ALM_CR_CAUSE:
        return env->cause;
    case ALM_CR_USP:
        return env->usp;
    case ALM_CR_DBG_LOCK:
        return env->dbg_locked;
    default:
        return 0; // cr7 reads 0
    }
}

/*
 * Writes a control register; false for a number with no register. A write
 * ends the fetch run and empties the instruction cache, as in `asc.h`.
 * One that changes the TLB, or the paging bits of `cr0`, ends the chain of
 * translated blocks: the next block is looked up, and its page translated,
 * under the new state.
 */
bool alm_cpu_write_cr(CPUAlmState *env, int cr, uint32_t value)
{
    bool exit = false;

    switch (cr) {
    case ALM_CR_CTRL:
        if ((env->ctrl ^ value) & (ALM_CTRL_P | ALM_CTRL_S)) {
            alm_tlb_flush(env);
            exit = true;
        }
        env->ctrl = value & ALM_CTRL_ALL;
        break;
    case ALM_CR_SAVED_IP:
        env->saved_ip = value;
        break;
    case ALM_CR_FAULT_ADDR:
        env->fault_addr = value;
        break;
    case ALM_CR_PT_ROOT:
        // flushed even when the same value is written again
        env->pt_root = value & 0xfffff000;
        alm_tlb_flush(env);
        exit = true;
        break;
    case ALM_CR_SAVED_FLAGS:
        env->saved_flags = value & ALM_FLAGS_ALL;
        break;
    case ALM_CR_CAUSE:
        env->cause = value & ALM_CAUSE_ALL;
        break;
    case ALM_CR_USP:
        env->usp = value;
        break;
    case ALM_CR_TLB_LOAD:
        // the page of `fault_addr` takes the PTE written; only the lower
        // half of the addresses is translated
        if (env->fault_addr < ALM_KERNEL_BASE) {
            alm_tlb_load(env, env->fault_addr >> 12, value);
            exit = true;
        }
        break;
    case ALM_CR_DBG_LOCK:
        // the key locks the debug port; no value unlocks it
        if (value == ALM_DBG_KEY) {
            env->dbg_locked = true;
        }
        break;
    default:
        return false;
    }
    env->fetch_run = false;
    memset(env->ic_valid, 0, sizeof(env->ic_valid));
    if (exit) {
        cpu_exit(env_cpu(env));
    }
    return true;
}

/* Instructions */

uint32_t HELPER(mfc)(CPUAlmState *env, uint32_t cr)
{
    return alm_cpu_read_cr(env, cr);
}

void HELPER(mtc)(CPUAlmState *env, uint32_t cr, uint32_t value)
{
    alm_cpu_write_cr(env, cr, value);
}

/*
 * `inb` reads a port of the I/O space, where the PIC, the PIT and the
 * keyboard controller are. A port that no device holds reads zero, as the
 * hardware's read mux gives it; QEMU finds the I/O space itself there,
 * whose reads give all ones.
 */
uint32_t HELPER(inb)(CPUAlmState *env, uint32_t port)
{
#ifdef CONFIG_USER_ONLY
    return 0;
#else
    MemoryRegionSection section;
    uint32_t value = 0;

    section = memory_region_find(get_system_io(), port & 0xff, 1);
    if (section.mr) {
        if (section.mr != get_system_io()) {
            value = address_space_ldub(&address_space_io, port & 0xff,
                                       MEMTXATTRS_UNSPECIFIED, NULL);
        }
        memory_region_unref(section.mr);
    }
    return value;
#endif
}

/* `outb` writes the low byte of `value` to a port; no device, no effect. */
void HELPER(outb)(CPUAlmState *env, uint32_t value, uint32_t port)
{
#ifndef CONFIG_USER_ONLY
    address_space_stb(&address_space_io, port & 0xff, value,
                      MEMTXATTRS_UNSPECIFIED, NULL);
#endif
}

/* Halting */

/*
 * hlt, the all-zero word, in kernel mode: the CPU halts with `ip` on the hlt
 * and the hlt retires. An interrupt wakes the CPU; with I clear, or with
 * the trap record protected, none can, and outside lockstep the machine
 * learns at once that the CPU is parked.
 */
void HELPER(hlt)(CPUAlmState *env)
{
    CPUState *cs = env_cpu(env);

    env->halted = true;
    env->inst = 0;
    alm_cpu_retire(env, env->ip, 0);
    if (!env->lockstep && !env->ended && env->hooks && env->hooks->stopped &&
        (!(env->flags & ALM_FLAG_I) || (env->ctrl & ALM_CTRL_T))) {
        env->hooks->stopped(env->opaque, env);
    }
    cs->halted = 1;
    cs->exception_index = EXCP_HLT;
    cpu_loop_exit(cs);
}

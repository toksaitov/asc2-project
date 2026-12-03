/*
 * The address translation of the Alm CPU, as `cpu_translate` and
 * `cpu_read_pte` of `asc.h` do it, for the softmmu TLB of QEMU: the kernel
 * window, the CPU's TLB with its refill by hardware or by software, and the
 * debug translation.
 *
 * QEMU's TLB holds only pages that the CPU's TLB holds, so that QEMU never
 * hides a miss that the machine would take. Every change of the CPU's TLB
 * flushes the pages it affects from QEMU's TLB (`sys_helper.c`). In
 * lockstep a page whose code the instruction cache serves may stay there
 * for fetches alone, since every fetch goes through the cache's tags
 * first (`alm_cpu_fetch`).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "accel/tcg/cpu-mmu-index.h"
#include "exec/cputlb.h"
#include "exec/page-protection.h"
#include "exec/target_page.h"
#include "exec/translation-block.h"
#include "accel/tcg/cpu-loop.h"
#include "system/address-spaces.h"
#include "system/memory.h"
#include "tcg/tcg.h"

/* The physical addresses of `asc.h` that the bus treats apart. */
#define ALM_ROM_BASE     0x00800000 // the boot ROM, which refuses a write
#define ALM_ROM_SIZE     0x40000
#define ALM_RP_BASE      0x00ff0000 // the device registers of the RP2040
#define ALM_RP_SIZE      0x10000
#define ALM_RP_USER_BASE 0x00ff1000 // the screen and the button: the one
#define ALM_RP_USER_SIZE 0x1000     // device page that user mode reaches
#define ALM_PT_ADDR_END  0x00800000 // the end of where a page table may lie

/* The Bus */

/*
 * The answer that `rp_access` of `asc.h` gives to an access of `phys` by
 * its range alone, before a device sees it, and the rights of the page
 * in QEMU's TLB, so that every access that the bus refuses comes here: a
 * write to the boot ROM is an error; the device registers hold no
 * instructions, and user mode reaches one page of them. An address that
 * nothing answers fails in QEMU's bus, `alm_cpu_do_transaction_failed`.
 */
static uint32_t alm_bus_stat(hwaddr phys, MMUAccessType access, bool user,
                             int *prot)
{
    if (phys >= ALM_ROM_BASE && phys - ALM_ROM_BASE < ALM_ROM_SIZE) {
        *prot &= ~PAGE_WRITE;
        if (access == MMU_DATA_STORE) {
            return ALM_BUS_STAT_ERROR;
        }
    } else if (phys >= ALM_RP_BASE && phys - ALM_RP_BASE < ALM_RP_SIZE) {
        *prot &= ~PAGE_EXEC;
        if (user && (phys < ALM_RP_USER_BASE ||
                     phys - ALM_RP_USER_BASE >= ALM_RP_USER_SIZE)) {
            *prot = 0;
            return ALM_BUS_STAT_PROTECTION;
        }
        if (access == MMU_INST_FETCH) {
            return ALM_BUS_STAT_PROTECTION;
        }
    }
    return ALM_BUS_STAT_OK;
}

/* The Page Table */

/*
 * Reads the entry `index` of the table at `table` for the access of
 * `addr` at `level`, 1 for the top, as the chip's own lookup does it in
 * kernel mode. On a fault it answers false with the exception and its
 * cause bits.
 */
static bool alm_read_pte(CPUAlmState *env, uint32_t table, uint32_t index,
                         uint32_t level, MMUAccessType access, bool user,
                         uint32_t *pte, uint32_t *cause)
{
    CPUState *cs = env_cpu(env);
    uint32_t lvl = level << ALM_CAUSE_LVL_SHIFT;
    MemTxResult res;

    // a table lies in RAM: a read of a device in its place could change it
    if (table >= ALM_PT_ADDR_END) {
        *cause = lvl | ALM_CAUSE_M;
        return false;
    }
    *pte = address_space_ldl_le(cs->as, table + index * 4,
                                MEMTXATTRS_UNSPECIFIED, &res);
    if (res != MEMTX_OK) {
        *cause = lvl | ALM_BUS_STAT_ERROR << ALM_CAUSE_STAT_SHIFT;
        return false;
    }
    if (!(*pte & ALM_PTE_P)) {
        *cause = lvl;
        return false;
    }
    if (alm_tlb_refused(access, user, *pte & ALM_PTE_W, *pte & ALM_PTE_U)) {
        *cause = lvl | ALM_CAUSE_P;
        return false;
    }
    return true;
}

/*
 * Walks the two levels for `addr`: the PTE of its page, with only the
 * rights that both levels give, or false with the cause of the page fault.
 */
static bool alm_walk(CPUAlmState *env, uint32_t addr, MMUAccessType access,
                     bool user, uint32_t *pte, uint32_t *cause)
{
    uint32_t top;

    if (!alm_read_pte(env, env->pt_root, addr >> 22, 1, access, user, &top,
                      cause) ||
        !alm_read_pte(env, top & 0xfffff000, (addr >> 12) & 0x3ff, 2, access,
                      user, pte, cause)) {
        return false;
    }
    *pte &= top | ~(uint32_t)(ALM_PTE_W | ALM_PTE_U);
    return true;
}

/* The Refill */

/*
 * A data access at `retaddr` is about to refill the CPU's TLB over the
 * entry of `victim`. When that is the page of the instruction that makes
 * the access, the machine translates the next fetch again, and misses; so
 * the block must end after this instruction. If more instructions follow
 * it in the block, it runs again, alone: QEMU's TLB and the CPU's are as
 * they were, and its fetch is served as before.
 */
static void alm_end_block_at(CPUState *cs, uint32_t victim, uintptr_t retaddr)
{
    uint64_t data[INSN_START_WORDS];
    TranslationBlock *tb;
    uint32_t ip;

    if (!retaddr || !cpu_unwind_state_data(cs, retaddr, data)) {
        return;
    }
    ip = data[0];
    if (ip >> 12 != victim) {
        return;
    }
    tb = tcg_tb_lookup(retaddr);
    if (tb && ip + 4 < tb->pc + tb->size) {
        cpu_restore_state(cs, retaddr);
        cs->cflags_next_tb = cs->tcg_cflags | CF_NOIRQ | 1;
        cpu_loop_exit_noexc(cs);
    }
    // a block chained to this one would run on without a fetch
    cpu_exit(cs);
}

/* The Instruction Cache */

/*
 * Whether the instruction cache serves the fetch at `addr` with no
 * translation, as `cpu_access_mem` of `asc.h` finds it: C of `cr0` is set
 * and a line holds the word. Lockstep alone keeps the cache's tags.
 */
static bool alm_ic_serves(CPUAlmState *env, uint32_t addr)
{
    uint32_t line = addr / 32 % ALM_IC_LINES;

    return env->lockstep && (env->ctrl & ALM_CTRL_C) && !env->safe &&
           env->ic_tag[line] == addr / 32 &&
           (env->ic_valid[line] & 1u << (addr / 4 % 8));
}

/* Translation */

/*
 * The physical address of `addr` for an access of the mode of `mmu_idx`,
 * with the rights of its page in QEMU's TLB, or false with the exception
 * and its cause bits. The kernel window, 0x80000000 and up, is the
 * kernel's alone and maps onto physical memory from 0; below it, with
 * paging off, an address is physical, and with paging on it goes through
 * the CPU's TLB. A miss is refilled by the chip's lookup, or raises
 * `TLB_MISS` with the S bit of `cr0`. A probe changes nothing, so it
 * fails where a refill would be needed. A fetch that the instruction
 * cache serves misses nothing: it runs from the page that its line was
 * filled from.
 */
static bool alm_translate(CPUAlmState *env, uint32_t addr,
                          MMUAccessType access, int mmu_idx, bool probe,
                          uintptr_t retaddr, hwaddr *phys, int *prot,
                          int *excp, uint32_t *cause)
{
    bool user = mmu_idx == MMU_USER_IDX;
    AlmTLBEntry *entry;
    uint32_t pte;

    *prot = PAGE_READ | PAGE_WRITE | PAGE_EXEC;
    *cause = 0;
    if (access == MMU_INST_FETCH && addr % 4 != 0) {
        *excp = ALM_EXCP_MISALIGNED;
        return false;
    }
    if (addr >= ALM_KERNEL_BASE) {
        if (user) {
            *excp = ALM_EXCP_BUS_ERROR;
            return false;
        }
        *phys = addr - ALM_KERNEL_BASE;
        return true;
    }
    if (!(env->ctrl & ALM_CTRL_P)) {
        *phys = addr;
        return true;
    }

    entry = alm_tlb_find(env, addr >> 12);
    if (!entry) {
        if (access == MMU_INST_FETCH && alm_ic_serves(env, addr)) {
            *phys = env->ic_phys[addr / 32 % ALM_IC_LINES] | (addr & 0xfff);
            *prot = PAGE_EXEC;
            return true;
        }
        if (probe) {
            *excp = ALM_EXCP_TLB_MISS;
            return false;
        }
        if (env->ctrl & ALM_CTRL_S) {
            *excp = ALM_EXCP_TLB_MISS;
            return false;
        }
        if (!alm_walk(env, addr, access, user, &pte, cause)) {
            *excp = ALM_EXCP_PAGE_FAULT;
            return false;
        }
        if (access != MMU_INST_FETCH && env->tlb[env->tlb_next].valid) {
            alm_end_block_at(env_cpu(env), env->tlb[env->tlb_next].vpn,
                             retaddr);
        }
        alm_tlb_load(env, addr >> 12, pte);
        // the new entry may have taken the place of the one of the fetch
        env->fetch_run = false;
        entry = alm_tlb_find(env, addr >> 12);
    }
    if (alm_tlb_refused(access, user, entry->writable, entry->user)) {
        *excp = ALM_EXCP_PAGE_FAULT;
        *cause = ALM_CAUSE_P;
        return false;
    }
    if (!entry->writable) {
        *prot &= ~PAGE_WRITE;
    }
    *phys = (hwaddr)entry->pfn << 12 | (addr & 0xfff);
    return true;
}

/*
 * Fills QEMU's TLB with the page of `addr`, or raises the exception of the
 * access. A probe raises nothing and answers false.
 */
bool alm_cpu_tlb_fill(CPUState *cs, vaddr addr, int size,
                      MMUAccessType access_type, int mmu_idx,
                      bool probe, uintptr_t retaddr)
{
    CPUAlmState *env = cpu_env(cs);
    uint32_t cause, stat;
    hwaddr phys;
    int prot, excp;

    if (!alm_translate(env, addr, access_type, mmu_idx, probe, retaddr,
                       &phys, &prot, &excp, &cause)) {
        if (probe) {
            return false;
        }
        alm_raise_mem_exception(env, excp, addr, access_type, cause, retaddr);
    }
    stat = alm_bus_stat(phys, access_type, mmu_idx == MMU_USER_IDX, &prot);
    if (stat != ALM_BUS_STAT_OK) {
        if (probe) {
            return false;
        }
        alm_raise_mem_exception(env, ALM_EXCP_BUS_ERROR, addr, access_type,
                                stat << ALM_CAUSE_STAT_SHIFT, retaddr);
    }
    tlb_set_page(cs, addr & TARGET_PAGE_MASK, phys & TARGET_PAGE_MASK, prot,
                 mmu_idx, TARGET_PAGE_SIZE);
    return true;
}

/*
 * The fetch of the instruction at `addr` in lockstep, as `cpu_access_mem`
 * of `asc.h` makes it: a word that the instruction cache holds asks
 * nothing of the TLB; any other is translated, which may refill the TLB or
 * raise the exception of the fetch, and with C of `cr0` set takes its
 * place in a line of the cache. QEMU has the instruction already, so only
 * the TLB and the cache's tags change here.
 */
void alm_cpu_fetch(CPUAlmState *env, uint32_t addr, uintptr_t retaddr)
{
    uint32_t line = addr / 32 % ALM_IC_LINES;
    uint32_t cause;
    hwaddr phys;
    int prot, excp;

    if (alm_ic_serves(env, addr)) {
        return;
    }
    if (!alm_translate(env, addr, MMU_INST_FETCH,
                       cpu_mmu_index(env_cpu(env), true), false, retaddr,
                       &phys, &prot, &excp, &cause)) {
        alm_raise_mem_exception(env, excp, addr, MMU_INST_FETCH, cause,
                                retaddr);
    }
    if ((env->ctrl & ALM_CTRL_C) && !env->safe) {
        // a word of another block takes the line over
        if (env->ic_tag[line] != addr / 32) {
            env->ic_tag[line] = addr / 32;
            env->ic_valid[line] = 0;
        }
        env->ic_valid[line] |= 1u << (addr / 4 % 8);
        env->ic_phys[line] = phys & TARGET_PAGE_MASK;
    }
}

/*
 * `phys` when a debugger may read it, or write it when `is_write`, -1 when
 * not. RAM, the boot ROM and the high page are read; a device's registers
 * never are, since a read may change them, as a read of the console's data
 * takes a byte of its input. The boot ROM is never written, as no store of
 * the CPU writes it, although QEMU lets a debugger's access write a ROM.
 */
static hwaddr alm_debug_phys(hwaddr phys, bool is_write)
{
    MemoryRegionSection section;
    bool allowed;

    section = memory_region_find(get_system_memory(), phys, 1);
    allowed = section.mr && memory_region_is_ram(section.mr) &&
              !(is_write && memory_region_is_rom(section.mr));
    if (section.mr) {
        memory_region_unref(section.mr);
    }
    return allowed ? phys : -1;
}

/*
 * The debug translation, for QEMU's monitor and gdbstub: the CPU's TLB
 * first, then the page table as the chip's lookup reads it, with the
 * rights of a read in the CPU's mode. It changes nothing; -1 when the
 * address has no translation, when it leads to a device, or when a write
 * would reach the boot ROM.
 */
static hwaddr alm_debug_translate(CPUState *cs, vaddr addr, bool is_write)
{
    CPUAlmState *env = cpu_env(cs);
    bool user = env->flags & ALM_FLAG_U;
    AlmTLBEntry *entry;
    uint32_t pte, cause;

    if (addr >= ALM_KERNEL_BASE) {
        return user ? -1 : alm_debug_phys(addr - ALM_KERNEL_BASE, is_write);
    }
    if (!(env->ctrl & ALM_CTRL_P)) {
        return alm_debug_phys(addr, is_write);
    }
    entry = alm_tlb_find(env, addr >> 12);
    if (entry) {
        if (alm_tlb_refused(MMU_DATA_LOAD, user, entry->writable,
                            entry->user)) {
            return -1;
        }
        return alm_debug_phys((hwaddr)entry->pfn << 12 | (addr & 0xfff),
                              is_write);
    }
    if (!alm_walk(env, addr, MMU_DATA_LOAD, user, &pte, &cause)) {
        return -1;
    }
    return alm_debug_phys((hwaddr)(pte & 0xfffff000) | (addr & 0xfff),
                          is_write);
}

hwaddr alm_cpu_get_phys_addr_debug(CPUState *cs, vaddr addr)
{
    return alm_debug_translate(cs, addr, false);
}

/*
 * A debugger's access at a virtual address, for the gdbstub. QEMU's own
 * loop reads. Every byte of a write is translated before any is written,
 * and the write is refused whole when one has no translation, leads to a
 * device or lies in the boot ROM, as `asc_gdb` refuses it. The bytes are
 * then written through those translations, each run of consecutive
 * physical addresses at once, so a write whose first bytes change a page
 * table moves no later byte of the same write.
 */
int alm_cpu_memory_rw_debug(CPUState *cs, vaddr addr, uint8_t *buf,
                            size_t len, bool is_write)
{
    MemTxAttrs attrs = MEMTXATTRS_UNSPECIFIED;
    g_autofree hwaddr *phys = NULL;
    size_t i, end;

    if (!is_write) {
        return cpu_memory_rw_debug(cs, addr, buf, len, is_write);
    }
    /* A debugger's access, as cpu_translate_for_debug() marks one */
    attrs.debug = 1;
    phys = g_new(hwaddr, len);
    for (i = 0; i < len; i++) {
        phys[i] = alm_debug_translate(cs, addr + i, true);
        if (phys[i] == -1) {
            return -1;
        }
    }
    for (i = 0; i < len; i = end) {
        end = i + 1;
        while (end < len && phys[end] == phys[end - 1] + 1) {
            end++;
        }
        if (address_space_rw(cs->as, phys[i], attrs, buf + i, end - i,
                             true) != MEMTX_OK) {
            return -1;
        }
    }
    return 0;
}

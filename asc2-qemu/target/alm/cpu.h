/*
 * The state of the Alm CPU of the Almurut II SoC, as `asc2-emulated/asc.h`
 * defines it, and the functions of the target that other files call.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_CPU_H
#define ALM_CPU_H

#include "cpu-qom.h"
#include "exec/cpu-common.h"
#include "exec/cpu-interrupt.h"

/* Registers */

/*
 * The numbers of the registers in an instruction. `sp` names `ksp` in
 * kernel mode and `usp` in user mode; the translator picks one by the mode
 * that the translation block was made for.
 */
#define ALM_R0    0
#define ALM_FP    8
#define ALM_SP    9
#define ALM_LR    10
#define ALM_IP    11
#define ALM_FLAGS 12
#define ALM_REGS  13

#define ALM_FLAG_C 0x01 // carry
#define ALM_FLAG_Z 0x02 // zero
#define ALM_FLAG_S 0x04 // sign
#define ALM_FLAG_O 0x08 // overflow
#define ALM_FLAG_I 0x10 // interrupts enabled
#define ALM_FLAG_U 0x20 // user mode
#define ALM_FLAG_ARITH (ALM_FLAG_C | ALM_FLAG_Z | ALM_FLAG_S | ALM_FLAG_O)
#define ALM_FLAGS_ALL  (ALM_FLAG_ARITH | ALM_FLAG_I | ALM_FLAG_U)

/* Control Registers */

#define ALM_CR_CTRL        0
#define ALM_CR_SAVED_IP    1
#define ALM_CR_FAULT_ADDR  2
#define ALM_CR_PT_ROOT     3
#define ALM_CR_SAVED_FLAGS 4
#define ALM_CR_CAUSE       5
#define ALM_CR_USP         6
#define ALM_CR_TLB_LOAD    7
#define ALM_CR_DBG_LOCK    8
#define ALM_CRS            9

#define ALM_CTRL_P   0x01 // paging on
#define ALM_CTRL_S   0x02 // the chip's own page table lookup is off
#define ALM_CTRL_F   0x04 // every fetch carries its address
#define ALM_CTRL_T   0x08 // the trap record is protected
#define ALM_CTRL_C   0x10 // the instruction cache is on
#define ALM_CTRL_A   0x20 // the accelerator is on
#define ALM_CTRL_ALL 0x3f

#define ALM_CAUSE_VEC_MASK   0xff
#define ALM_CAUSE_INT_SHIFT  8
#define ALM_CAUSE_P          0x10000    // the page was present
#define ALM_CAUSE_W          0x20000    // the access was a write
#define ALM_CAUSE_U          0x40000    // the access was made in user mode
#define ALM_CAUSE_F          0x80000    // the access was a fetch
#define ALM_CAUSE_LVL_SHIFT  20
#define ALM_CAUSE_M          0x400000   // the page table lookup failed
#define ALM_CAUSE_STAT_SHIFT 24
#define ALM_CAUSE_STAT_MASK  0x07000000
#define ALM_CAUSE_ALL        0x077fffff // the bits that a write keeps

/* The answers of the bus in the STAT field of the cause, as in `asc.h` */

#define ALM_BUS_STAT_OK         0
#define ALM_BUS_STAT_ERROR      1 // nothing answers, or the device refuses
#define ALM_BUS_STAT_PROTECTION 2 // kernel mode only, or a fetch of no code

/* Page Table Entries: the frame in bits 31:12 */

#define ALM_PTE_P 0x01 // present
#define ALM_PTE_W 0x02 // writable
#define ALM_PTE_U 0x04 // user

#define ALM_DBG_KEY 0x4c4f434b // "LOCK": the value that locks the debug port

/* Exceptions */

#define ALM_EXCP_INVALID_INSTR 0
#define ALM_EXCP_PRIVILEGED    1
#define ALM_EXCP_MISALIGNED    2
#define ALM_EXCP_PAGE_FAULT    3
#define ALM_EXCP_TLB_MISS      4
#define ALM_EXCP_BUS_ERROR     5
#define ALM_EXCP_INT           6
#define ALM_EXCPS              8

/* Reset */

#define ALM_RESET_IP    0x80800000
#define ALM_RESET_FLAGS ALM_FLAG_Z
#define ALM_RESET_CTRL  ALM_CTRL_F

/* Sizes */

#define ALM_DOT_ROWS 3
#define ALM_TLB_SIZE 8
#define ALM_IC_LINES 4

/*
 * The kernel window: in kernel mode, 0x80000000 and up maps onto physical
 * memory from 0; in user mode it is a bus error.
 */
#define ALM_KERNEL_BASE 0x80000000u

/* Execution */

/*
 * The softmmu index of a translation, by the mode of the CPU. The kernel
 * and the user see different pages above 0x80000000.
 */
#define MMU_KERNEL_IDX 0
#define MMU_USER_IDX   1

/*
 * The flags of a translation block: what the translator must know to make
 * the code of one instruction. A change of any of them starts a new block.
 */
#define ALM_TB_USER     0x01 // the block runs in user mode
#define ALM_TB_PAGING   0x02 // `ctrl.P` is set
#define ALM_TB_LOCKSTEP 0x04 // one instruction per block, a turn after each
#define ALM_TB_ROWS     0x08 // outside lockstep, each instruction's row is kept

/* The halted waits after which a lockstep run that nothing wakes ends. */
#define ALM_MAX_WAIT_STEPS 70000

/* The exit statuses of a run, as `asc_reftrace` has them. */
#define ALM_EXIT_PASSED       0
#define ALM_EXIT_FAILED       1
#define ALM_EXIT_ERROR        2
#define ALM_EXIT_DOUBLE_FAULT 3
#define ALM_EXIT_NO_END       4

typedef struct AlmTLBEntry {
    bool valid;
    uint32_t vpn; // bits 30:12 of the virtual address
    uint32_t pfn; // bits 31:12 of the physical address
    bool writable;
    bool user;
} AlmTLBEntry;

typedef struct CPUArchState CPUAlmState;

/*
 * What the machine does at the points of a run that `asc_reftrace` has:
 * after each retired instruction, at each turn of the devices in lockstep,
 * when the CPU stops for good outside lockstep (parked or double-faulted),
 * and at the end, where it returns the exit status, which a failure of its
 * own makes ALM_EXIT_ERROR. Outside lockstep, `retired` is called for a
 * `hlt`, an `int` and the last instruction of the first block that brings
 * `retired` to `check_at`, which the machine sets; `check` follows it there
 * unless the run has ended. `row` is called outside lockstep, when `rows`
 * is set, after each instruction but `hlt` and `int`, with its place in
 * the count. `interrupt` answers the vector of the interrupt that the PIC
 * delivers to the CPU now, and acknowledges it, or -1 for none. A hook
 * that is NULL is not called.
 */
typedef struct AlmHooks {
    void (*retired)(void *opaque, CPUAlmState *env, uint32_t ip, uint32_t inst);
    void (*row)(void *opaque, CPUAlmState *env, uint64_t order, uint32_t ip);
    void (*turn)(void *opaque, CPUAlmState *env);
    void (*check)(void *opaque, CPUAlmState *env);
    void (*stopped)(void *opaque, CPUAlmState *env);
    int (*end)(void *opaque, CPUAlmState *env, int status);
    int (*interrupt)(void *opaque, CPUAlmState *env);
} AlmHooks;

typedef struct CPUArchState {
    /* Registers, as `cpu_t` of `asc.h` holds them */

    uint32_t r[8];
    uint32_t fp;
    uint32_t ksp;
    uint32_t usp;
    uint32_t lr;
    uint32_t ip;
    uint32_t flags;

    /* Control Registers */

    uint32_t ctrl;        // cr0
    uint32_t saved_ip;    // cr1
    uint32_t fault_addr;  // cr2
    uint32_t pt_root;     // cr3, bits 31:12
    uint32_t saved_flags; // cr4
    uint32_t cause;       // cr5
    bool dbg_locked;      // cr8

    /* Dot-Product Unit */

    uint32_t dot_w[ALM_DOT_ROWS]; // `w0`, `w1`, ...: the weights of a row
    uint32_t dot_x[ALM_DOT_ROWS]; // `x0`, `x1`, ...: the inputs of a row
    bool dot_used;                // set by `mfa`, `mta`, `dotv`, `dotm`, `learn` and `xsh`; read in user mode alone

    /* Translation Lookaside Buffer */

    AlmTLBEntry tlb[ALM_TLB_SIZE];
    uint8_t tlb_next;

    /* Execution State */

    bool halted;
    bool fetch_run;
    bool safe;
    bool double_fault;
    uint32_t inst;       // the last instruction word fetched
    uint32_t excp_cause; // the cause bits of the exception being raised

    /*
     * Instruction Cache. Lockstep keeps its tags, so that a fetch that the
     * cache serves is not translated (`alm_cpu_fetch`), and the physical
     * page of the block of each line, from which QEMU runs such a fetch.
     * `ic_data` is not filled: QEMU runs what memory holds.
     */

    uint32_t ic_tag[ALM_IC_LINES];
    uint8_t ic_valid[ALM_IC_LINES];
    uint32_t ic_phys[ALM_IC_LINES];
    uint32_t ic_data[ALM_IC_LINES * 8];

    /* The Run; a reset starts a new one */

    uint64_t retired;    // the instructions retired since the reset
    uint32_t wait_steps; // the halted turns since the last retirement
    bool ended;          // the run has ended; the CPU does nothing more
    int end_status;      // the exit status of the run that has ended

    /* The fields up to here are cleared by a reset. */
    struct {} end_reset_fields;

    /* The Machine's Choices, kept over a reset */

    uint64_t max_retired; // the bound of a run, 0 for none
    uint64_t check_at;    // outside lockstep, the count that calls `check`
    bool lockstep;        // one instruction per translation block
    bool rows;            // outside lockstep, `row` after each instruction
    const AlmHooks *hooks;
    void *opaque;
} CPUAlmState;

struct ArchCPU {
    CPUState parent_obj;

    CPUAlmState env;
};

struct AlmCPUClass {
    CPUClass parent_class;

    DeviceRealize parent_realize;
    ResettablePhases parent_phases;
};

/* cpu.c */

void alm_cpu_dump_state(CPUState *cs, FILE *f, int flags);
void alm_cpu_retire(CPUAlmState *env, uint32_t ip, uint32_t inst);
bool alm_cpu_at_bound(CPUAlmState *env);
void alm_cpu_end(CPUAlmState *env, int status);
void alm_cpu_set_flags(CPUAlmState *env, uint32_t flags);

/* gdbstub.c */

int alm_cpu_gdb_read_register(CPUState *cs, GByteArray *buf, int reg);
int alm_cpu_gdb_write_register(CPUState *cs, uint8_t *buf, int reg);
int alm_cpu_gdb_read_sys(CPUState *cs, GByteArray *buf, int n);
int alm_cpu_gdb_write_sys(CPUState *cs, uint8_t *buf, int n);
int alm_cpu_gdb_read_dot(CPUState *cs, GByteArray *buf, int n);
int alm_cpu_gdb_write_dot(CPUState *cs, uint8_t *buf, int n);

/* translate.c */

void alm_translate_init(void);
void alm_translate_code(CPUState *cs, TranslationBlock *tb,
                        int *max_insns, vaddr pc, void *host_pc);

/* excp_helper.c */

G_NORETURN void alm_raise_exception(CPUAlmState *env, int excp,
                                    uintptr_t retaddr);
G_NORETURN void alm_raise_mem_exception(CPUAlmState *env, int excp,
                                        uint32_t addr, MMUAccessType access,
                                        uint32_t cause, uintptr_t retaddr);

/* retire_trace.c */

typedef struct AlmTrace {
    FILE *file;
    char *path;
    char *buf;
    bool failed;
} AlmTrace;

void alm_trace_print_row(FILE *file, uint64_t order, uint32_t ret_ip,
                         CPUAlmState *env);
bool alm_trace_open(AlmTrace *trace, const char *path);
bool alm_trace_write_row(AlmTrace *trace, uint64_t order, uint32_t ret_ip,
                         CPUAlmState *env);
bool alm_trace_close(AlmTrace *trace, uint64_t retired, bool print_count);

/* sys_helper.c */

AlmTLBEntry *alm_tlb_find(CPUAlmState *env, uint32_t vpn);
void alm_tlb_load(CPUAlmState *env, uint32_t vpn, uint32_t pte);
bool alm_tlb_refused(MMUAccessType access, bool user, bool writable,
                     bool user_page);
uint32_t alm_cpu_read_cr(CPUAlmState *env, int cr);
bool alm_cpu_write_cr(CPUAlmState *env, int cr, uint32_t value);

#ifndef CONFIG_USER_ONLY
/* excp_helper.c */

void alm_cpu_do_interrupt(CPUState *cs);
bool alm_cpu_exec_interrupt(CPUState *cs, int interrupt_request);
void alm_cpu_do_transaction_failed(CPUState *cs, hwaddr physaddr, vaddr addr,
                                   unsigned size, MMUAccessType access,
                                   int mmu_idx, MemTxAttrs attrs,
                                   MemTxResult response, uintptr_t retaddr);
G_NORETURN void alm_cpu_do_unaligned_access(CPUState *cs, vaddr addr,
                                            MMUAccessType access, int mmu_idx,
                                            uintptr_t retaddr);

/* mmu_helper.c */

hwaddr alm_cpu_get_phys_addr_debug(CPUState *cs, vaddr addr);
int alm_cpu_memory_rw_debug(CPUState *cs, vaddr addr, uint8_t *buf,
                            size_t len, bool is_write);
bool alm_cpu_tlb_fill(CPUState *cs, vaddr addr, int size,
                      MMUAccessType access_type, int mmu_idx,
                      bool probe, uintptr_t retaddr);
void alm_cpu_fetch(CPUAlmState *env, uint32_t addr, uintptr_t retaddr);
#endif

/* The stack pointer of the mode that the CPU is in. */
static inline uint32_t *alm_cpu_sp(CPUAlmState *env)
{
    return env->flags & ALM_FLAG_U ? &env->usp : &env->ksp;
}

#define CPU_RESOLVING_TYPE TYPE_ALM_CPU

#endif /* ALM_CPU_H */

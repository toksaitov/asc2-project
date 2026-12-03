/*
 * The translator of Alm: each instruction of `asc2-emulated/asc.h` into
 * TCG code, as `cpu_step` runs it. The user-level instructions are TCG;
 * the system instructions and those of the dot-product unit call the
 * helpers of `sys_helper.c` and `dot_helper.c`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include "accel/tcg/cpu-mmu-index.h"
#include "tcg/tcg-op.h"
#include "qemu/log.h"
#include "exec/translator.h"
#include "exec/translation-block.h"
#include "exec/target_page.h"
#include "exec/helper-proto.h"
#include "exec/helper-gen.h"
#include "exec/log.h"

#define HELPER_H "helper.h"
#include "exec/helper-info.c.inc"
#undef  HELPER_H

/*
 * How a block ends, beside the endings of `translator.h`:
 *
 *   DISAS_EXIT    `ip` is set; the block returns to the main loop, which
 *                 takes an interrupt or a change of mode
 *   DISAS_JUMP    `ip` is set to an address known only when the block runs
 *   DISAS_DIRECT  to `jmp_dest`, or, with `jmp_cond`, to `jmp_dest` when
 *                 the condition is 1 and to the next instruction when 0
 */
#define DISAS_EXIT   DISAS_TARGET_0
#define DISAS_JUMP   DISAS_TARGET_1
#define DISAS_DIRECT DISAS_TARGET_2

typedef struct DisasContext {
    DisasContextBase base;
    uint32_t tb_flags;
    int mem_idx;

    uint32_t pc;   // the address of the instruction being translated
    uint32_t insn; // its word

    /*
     * The instructions of the block that have completed before this one.
     * Outside lockstep the block adds them to `retired` where it ends, and
     * a fault adds those before the faulting one (`insn_start` keeps the
     * count for `alm_restore_state_to_opc`).
     */
    int done;

    uint32_t jmp_dest;
    TCGv_i32 jmp_cond;
} DisasContext;

/* The decoder of `insn.decode`, which calls the `trans_` functions below */
#include "decode-insn.c.inc"

/* Registers */

static TCGv_i32 cpu_r[8];
static TCGv_i32 cpu_fp;
static TCGv_i32 cpu_ksp;
static TCGv_i32 cpu_usp;
static TCGv_i32 cpu_lr;
static TCGv_i32 cpu_ip;
static TCGv_i32 cpu_flags;

void alm_translate_init(void)
{
    static const char * const r_names[8] = {
        "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
    };
    int i;

    for (i = 0; i < 8; i++) {
        cpu_r[i] = tcg_global_mem_new_i32(tcg_env,
                                          offsetof(CPUAlmState, r[i]),
                                          r_names[i]);
    }
    cpu_fp = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, fp), "fp");
    cpu_ksp = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, ksp),
                                     "ksp");
    cpu_usp = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, usp),
                                     "usp");
    cpu_lr = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, lr), "lr");
    cpu_ip = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, ip), "ip");
    cpu_flags = tcg_global_mem_new_i32(tcg_env, offsetof(CPUAlmState, flags),
                                       "flags");
}

/* The registers that the fields of an instruction can name */

static inline bool is_reg(int n)
{
    return n < ALM_REGS;
}

static inline bool is_ctrl_reg(int n)
{
    return n < ALM_CRS;
}

// `w0`-`w2` are 0 to 2 and `x0`-`x2` 4 to 6; the array has no fourth row
static inline bool is_dot_reg(int n)
{
    return n < 8 && (n & 3) < ALM_DOT_ROWS;
}

/*
 * The value of a register, as `cpu_get_reg` reads it: `ip` is the address
 * of the instruction itself and `sp` the stack pointer of the block's
 * mode. The value is a copy, so the instruction may write the register
 * before it is done with the value.
 */
static TCGv_i32 load_reg(DisasContext *dc, int n)
{
    TCGv_i32 val = tcg_temp_new_i32();

    switch (n) {
    case ALM_FP:
        tcg_gen_mov_i32(val, cpu_fp);
        break;
    case ALM_SP:
        tcg_gen_mov_i32(val, dc->tb_flags & ALM_TB_USER ? cpu_usp : cpu_ksp);
        break;
    case ALM_LR:
        tcg_gen_mov_i32(val, cpu_lr);
        break;
    case ALM_IP:
        tcg_gen_movi_i32(val, dc->pc);
        break;
    case ALM_FLAGS:
        tcg_gen_mov_i32(val, cpu_flags);
        break;
    default:
        tcg_gen_mov_i32(val, cpu_r[n]);
        break;
    }
    return val;
}

/*
 * Writes a register, as `cpu_set_reg` does: a write to `ip` is a jump, and
 * a write to `flags` changes C, Z, S and O alone.
 */
static void store_reg(DisasContext *dc, int n, TCGv_i32 val)
{
    switch (n) {
    case ALM_FP:
        tcg_gen_mov_i32(cpu_fp, val);
        break;
    case ALM_SP:
        tcg_gen_mov_i32(dc->tb_flags & ALM_TB_USER ? cpu_usp : cpu_ksp, val);
        break;
    case ALM_LR:
        tcg_gen_mov_i32(cpu_lr, val);
        break;
    case ALM_IP:
        tcg_gen_mov_i32(cpu_ip, val);
        dc->base.is_jmp = DISAS_JUMP;
        break;
    case ALM_FLAGS:
        tcg_gen_deposit_i32(cpu_flags, cpu_flags, val, 0, 4);
        break;
    default:
        tcg_gen_mov_i32(cpu_r[n], val);
        break;
    }
}

/* The first operand: register A, or the sign-extended immediate. */
static TCGv_i32 load_imm(int32_t imm)
{
    return tcg_constant_i32(imm);
}

/* Retirement */

/*
 * Adds the instructions that have completed in the block to `retired`,
 * with `extra` more for the one that ends it. The count stays in the
 * block's context, since the block may go on past a branch that skips
 * this code.
 */
static void gen_add_retired(DisasContext *dc, int extra)
{
    TCGv_i64 count;

    if (dc->done + extra == 0) {
        return;
    }
    count = tcg_temp_new_i64();
    tcg_gen_ld_i64(count, tcg_env, offsetof(CPUAlmState, retired));
    tcg_gen_addi_i64(count, count, dc->done + extra);
    tcg_gen_st_i64(count, tcg_env, offsetof(CPUAlmState, retired));
}

/*
 * Outside lockstep, when the machine keeps the rows for `end-file`: the
 * row of the instruction at `dc->pc`, with `ip` already at the next, as
 * `retired` plus `offset`.
 */
static void gen_keep_row(DisasContext *dc, int offset)
{
    if (dc->tb_flags & ALM_TB_ROWS) {
        gen_helper_keep_row(tcg_env, tcg_constant_i32(dc->pc),
                            tcg_constant_i32(dc->insn),
                            tcg_constant_i32(offset));
    }
}

/*
 * The retirement of the block's last instruction, with `ip` already at
 * the next. In lockstep it is the block's one instruction, and it retires
 * to the machine: the row of the trace and the devices' turn. Outside
 * lockstep the block has counted its instructions, and the last one
 * retires to the machine only when the count has reached `check_at`,
 * which the machine sets: at the bound of `max-retired`, which no block
 * passes (`alm_tr_tb_start`); at the retirement after the next event,
 * which a run may pass by one block; and at once after a store that
 * completes the text of `until`. QEMU makes every access to a device the
 * last instruction of its block, so the store's block ends with it. With
 * the rows of `end-file`, a jump keeps its row here; every other
 * instruction has kept it as it was translated.
 */
static void gen_retire(DisasContext *dc)
{
    TCGv_i32 ip = tcg_constant_i32(dc->pc);
    TCGv_i32 inst = tcg_constant_i32(dc->insn);
    TCGLabel *below;
    TCGv_i64 count, at;

    if (dc->tb_flags & ALM_TB_LOCKSTEP) {
        gen_helper_retire(tcg_env, ip, inst);
        return;
    }
    if (dc->base.is_jmp != DISAS_NEXT && dc->base.is_jmp != DISAS_TOO_MANY) {
        gen_keep_row(dc, -1); // a jump's row, now that `ip` holds its target
    }
    below = gen_new_label();
    count = tcg_temp_new_i64();
    at = tcg_temp_new_i64();
    tcg_gen_ld_i64(count, tcg_env, offsetof(CPUAlmState, retired));
    tcg_gen_ld_i64(at, tcg_env, offsetof(CPUAlmState, check_at));
    tcg_gen_brcondi_i64(TCG_COND_EQ, at, 0, below);
    tcg_gen_brcond_i64(TCG_COND_LTU, count, at, below);
    gen_helper_retire_check(tcg_env, ip, inst);
    gen_set_label(below);
}

/* Exceptions */

/*
 * Raises `excp` at the current instruction, which has changed nothing.
 * The code may sit on a branch, so the block goes on after it.
 */
static void gen_raise(DisasContext *dc, int excp)
{
    gen_add_retired(dc, 0);
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_exception(tcg_env, tcg_constant_i32(excp));
}

static bool gen_exception(DisasContext *dc, int excp)
{
    gen_raise(dc, excp);
    dc->base.is_jmp = DISAS_NORETURN;
    return true;
}

/* A privileged instruction raises its exception in user mode. */
static bool is_refused(DisasContext *dc)
{
    if (dc->tb_flags & ALM_TB_USER) {
        gen_exception(dc, ALM_EXCP_PRIVILEGED);
        return true;
    }
    return false;
}

/*
 * The six instructions on the registers of the array, `mfa` to `xsh`, are
 * the kernel's in user mode until it sets A of `cr0`.
 */
static void gen_check_array(DisasContext *dc)
{
    TCGLabel *allowed;
    TCGv_i32 ctrl;

    if (!(dc->tb_flags & ALM_TB_USER)) {
        return;
    }
    allowed = gen_new_label();
    ctrl = tcg_temp_new_i32();
    tcg_gen_ld_i32(ctrl, tcg_env, offsetof(CPUAlmState, ctrl));
    tcg_gen_andi_i32(ctrl, ctrl, ALM_CTRL_A);
    tcg_gen_brcondi_i32(TCG_COND_NE, ctrl, 0, allowed);
    gen_raise(dc, ALM_EXCP_PRIVILEGED);
    gen_set_label(allowed);
}

/* Flags */

/*
 * Sets C, Z, S and O: C and O from `c` and `o`, each 0 or 1, Z and S from
 * the result. I and U stay.
 */
static void gen_flags(TCGv_i32 res, TCGv_i32 c, TCGv_i32 o)
{
    TCGv_i32 f = tcg_temp_new_i32();
    TCGv_i32 t = tcg_temp_new_i32();

    tcg_gen_mov_i32(f, c);
    tcg_gen_setcondi_i32(TCG_COND_EQ, t, res, 0);
    tcg_gen_deposit_i32(f, f, t, 1, 1);
    tcg_gen_shri_i32(t, res, 31);
    tcg_gen_deposit_i32(f, f, t, 2, 1);
    tcg_gen_deposit_i32(f, f, o, 3, 1);
    tcg_gen_deposit_i32(cpu_flags, cpu_flags, f, 0, 4);
}

// The flags of a logic result: C and O clear
static void gen_logic_flags(TCGv_i32 res)
{
    gen_flags(res, tcg_constant_i32(0), tcg_constant_i32(0));
}

/* The value of the flag at bit `bit` of `flags`, 0 or 1. */
static TCGv_i32 get_flag(int bit)
{
    TCGv_i32 t = tcg_temp_new_i32();

    tcg_gen_extract_i32(t, cpu_flags, bit, 1);
    return t;
}

/*
 * The condition of a conditional jump or `setcc`, 1 when it holds and 0
 * when not, as `cpu_is_cond_true` has it. The conditions come in pairs,
 * each the other's negation.
 */
static TCGv_i32 gen_cond(int cond)
{
    TCGv_i32 c = get_flag(0);
    TCGv_i32 z = get_flag(1);
    TCGv_i32 s = get_flag(2);
    TCGv_i32 o = get_flag(3);
    TCGv_i32 res = tcg_temp_new_i32();

    switch (cond >> 1) {
    case 0: // e, ne
        tcg_gen_mov_i32(res, z);
        break;
    case 1: // l, ge
        tcg_gen_xor_i32(res, s, o);
        break;
    case 2: // le, g
        tcg_gen_xor_i32(res, s, o);
        tcg_gen_or_i32(res, res, z);
        break;
    case 3: // b, ae
        tcg_gen_mov_i32(res, c);
        break;
    default: // be, a
        tcg_gen_or_i32(res, c, z);
        break;
    }
    if (cond & 1) {
        tcg_gen_xori_i32(res, res, 1);
    }
    return res;
}

/* Arithmetic */

/*
 * `add`, `adc`, `sub`, `sbb` and `cmp`: the sum or the difference in 64
 * bits, as `cpu_add` and `cpu_sub` take it. C is the bits above bit 31,
 * a carry or a borrow, and O the signed overflow. `cmp` keeps no result.
 */
static bool gen_add_sub(DisasContext *dc, TCGv_i32 src, int b, bool sub,
                        bool with_carry, bool store)
{
    TCGv_i32 dst, res, c, o, t;
    TCGv_i64 wide, wide_src;

    if (!is_reg(b)) {
        return false;
    }
    dst = load_reg(dc, b);
    res = tcg_temp_new_i32();
    c = tcg_temp_new_i32();
    o = tcg_temp_new_i32();
    t = tcg_temp_new_i32();
    wide = tcg_temp_new_i64();
    wide_src = tcg_temp_new_i64();

    tcg_gen_extu_i32_i64(wide, dst);
    tcg_gen_extu_i32_i64(wide_src, src);
    if (sub) {
        tcg_gen_sub_i64(wide, wide, wide_src);
    } else {
        tcg_gen_add_i64(wide, wide, wide_src);
    }
    if (with_carry) {
        tcg_gen_extu_i32_i64(wide_src, get_flag(0));
        if (sub) {
            tcg_gen_sub_i64(wide, wide, wide_src);
        } else {
            tcg_gen_add_i64(wide, wide, wide_src);
        }
    }
    tcg_gen_extrl_i64_i32(res, wide);
    tcg_gen_extrh_i64_i32(c, wide);
    tcg_gen_setcondi_i32(TCG_COND_NE, c, c, 0);

    // A sum overflows when both operands have the same sign and the result
    // the other one; a difference when they have different signs and the
    // result has the sign of the subtrahend
    tcg_gen_xor_i32(o, dst, res);
    tcg_gen_xor_i32(t, dst, src);
    if (sub) {
        tcg_gen_and_i32(o, o, t);
    } else {
        tcg_gen_andc_i32(o, o, t);
    }
    tcg_gen_shri_i32(o, o, 31);

    gen_flags(res, c, o);
    if (store) {
        store_reg(dc, b, res); // last, so that a `flags` destination keeps it
    }
    return true;
}

/* Logic */

typedef void gen_logic_fn(TCGv_i32, TCGv_i32, TCGv_i32);

/* `and`, `test`, `or` and `xor`: C and O clear. `test` keeps no result. */
static bool gen_logic(DisasContext *dc, TCGv_i32 src, int b,
                      gen_logic_fn *fn, bool store)
{
    TCGv_i32 res;

    if (!is_reg(b)) {
        return false;
    }
    res = tcg_temp_new_i32();
    fn(res, load_reg(dc, b), src);
    gen_logic_flags(res);
    if (store) {
        store_reg(dc, b, res);
    }
    return true;
}

/* Shifts */

typedef enum AlmShift {
    ALM_SHL,
    ALM_SHR,
    ALM_SAR,
} AlmShift;

/*
 * Shifts by `n`, 1 to 31, as `cpu_shl`, `cpu_shr` and `cpu_sar` do. C is
 * the last bit shifted out; O is the change of the sign for `shl`, the
 * old sign for `shr`, and clear for `sar`.
 */
static void gen_shift_by(DisasContext *dc, AlmShift kind, TCGv_i32 n, int b)
{
    TCGv_i32 dst = load_reg(dc, b);
    TCGv_i32 res = tcg_temp_new_i32();
    TCGv_i32 c = tcg_temp_new_i32();
    TCGv_i32 o = tcg_temp_new_i32();
    TCGv_i32 t = tcg_temp_new_i32();

    switch (kind) {
    case ALM_SHL:
        tcg_gen_shl_i32(res, dst, n);
        tcg_gen_subfi_i32(t, 32, n);
        tcg_gen_shr_i32(c, dst, t);
        tcg_gen_andi_i32(c, c, 1);
        tcg_gen_shri_i32(o, res, 31);
        tcg_gen_xor_i32(o, o, c);
        break;
    case ALM_SHR:
        tcg_gen_shr_i32(res, dst, n);
        tcg_gen_shri_i32(o, dst, 31);
        break;
    case ALM_SAR:
        tcg_gen_sar_i32(res, dst, n);
        tcg_gen_movi_i32(o, 0);
        break;
    }
    if (kind != ALM_SHL) {
        tcg_gen_subi_i32(t, n, 1);
        tcg_gen_shr_i32(c, dst, t);
        tcg_gen_andi_i32(c, c, 1);
    }
    gen_flags(res, c, o);
    store_reg(dc, b, res);
}

/*
 * The count is the low 5 bits of the first operand. A count of zero
 * writes nothing, neither the register nor the flags.
 */
static bool gen_shift(DisasContext *dc, AlmShift kind, int a, int b)
{
    TCGLabel *zero;
    TCGv_i32 n;

    if (!is_reg(a) || !is_reg(b)) {
        return false;
    }
    if (b == ALM_IP) {
        tcg_gen_movi_i32(cpu_ip, dc->pc + 4); // a zero count goes on
    }
    zero = gen_new_label();
    n = load_reg(dc, a);
    tcg_gen_andi_i32(n, n, 31);
    tcg_gen_brcondi_i32(TCG_COND_EQ, n, 0, zero);
    gen_shift_by(dc, kind, n, b);
    gen_set_label(zero);
    return true;
}

static bool gen_shift_i(DisasContext *dc, AlmShift kind, int32_t imm, int b)
{
    if (!is_reg(b)) {
        return false;
    }
    if (imm & 31) {
        gen_shift_by(dc, kind, tcg_constant_i32(imm & 31), b);
    }
    return true;
}

/* Memory */

/*
 * The address of a load or a store: a register plus a signed number of
 * bytes. An address that is not a multiple of the size raises the
 * misaligned exception before it is translated.
 */
static TCGv_i32 gen_address(DisasContext *dc, int reg, int32_t disp)
{
    TCGv_i32 addr = load_reg(dc, reg);

    tcg_gen_addi_i32(addr, addr, disp);
    return addr;
}

static bool gen_store(DisasContext *dc, arg_mem *a, MemOp size)
{
    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    tcg_gen_qemu_st_i32(load_reg(dc, a->a), gen_address(dc, a->b, a->i),
                        dc->mem_idx, size | MO_LE | MO_ALIGN);
    return true;
}

static bool gen_load(DisasContext *dc, arg_mem *a, MemOp size)
{
    TCGv_i32 val;

    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    val = tcg_temp_new_i32();
    tcg_gen_qemu_ld_i32(val, gen_address(dc, a->a, a->i), dc->mem_idx,
                        size | MO_LE | MO_ALIGN);
    store_reg(dc, a->b, val);
    return true;
}

/* `push`: the stack pointer moves only after the store has succeeded. */
static void gen_push(DisasContext *dc, TCGv_i32 src)
{
    TCGv_i32 addr = load_reg(dc, ALM_SP);

    tcg_gen_subi_i32(addr, addr, 4);
    tcg_gen_qemu_st_i32(src, addr, dc->mem_idx, MO_LEUL | MO_ALIGN);
    store_reg(dc, ALM_SP, addr);
}

/* Jumps */

/* A jump to an address that the instruction itself gives. */
static void gen_jump_to(DisasContext *dc, uint32_t dest, TCGv_i32 cond)
{
    dc->jmp_dest = dest;
    dc->jmp_cond = cond;
    dc->base.is_jmp = DISAS_DIRECT;
}

/* The Instructions */

/* System Instructions */

/*
 * `hlt` leaves `ip` at itself; its helper retires it, then waits or ends
 * a parked run.
 */
static bool trans_hlt(DisasContext *dc, arg_hlt *a)
{
    if (is_refused(dc)) {
        return true;
    }
    gen_add_retired(dc, 0);
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_hlt(tcg_env);
    dc->base.is_jmp = DISAS_NORETURN;
    return true;
}

static bool trans_nop(DisasContext *dc, arg_nop *a)
{
    return true;
}

static bool trans_cli(DisasContext *dc, arg_cli *a)
{
    if (is_refused(dc)) {
        return true;
    }
    tcg_gen_andi_i32(cpu_flags, cpu_flags, ~ALM_FLAG_I);
    return true;
}

/* `sti` ends the block, so that an interrupt waiting for I is taken. */
static bool trans_sti(DisasContext *dc, arg_sti *a)
{
    if (is_refused(dc)) {
        return true;
    }
    tcg_gen_ori_i32(cpu_flags, cpu_flags, ALM_FLAG_I);
    tcg_gen_movi_i32(cpu_ip, dc->pc + 4);
    dc->base.is_jmp = DISAS_EXIT;
    return true;
}

/* `iret` sets `ip` and the mode, so the block ends after it. */
static bool trans_iret(DisasContext *dc, arg_iret *a)
{
    if (is_refused(dc)) {
        return true;
    }
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_iret(tcg_env);
    dc->base.is_jmp = DISAS_EXIT;
    return true;
}

/*
 * `int` is done once the handler is entered; its helper enters it and
 * retires the instruction.
 */
static bool trans_int(DisasContext *dc, arg_int *a)
{
    if (a->i > 0xff) {
        return false; // the cause register has 8 bits for the number
    }
    gen_add_retired(dc, 0);
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_do_int(tcg_env, tcg_constant_i32(a->i));
    dc->base.is_jmp = DISAS_NORETURN;
    return true;
}

static bool trans_inb(DisasContext *dc, arg_inb *a)
{
    TCGv_i32 val;

    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    if (is_refused(dc)) {
        return true;
    }
    val = tcg_temp_new_i32();
    translator_io_start(&dc->base); // a device may read the clock
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_inb(val, tcg_env, load_reg(dc, a->a));
    store_reg(dc, a->b, val);
    return true;
}

/* A device may raise an interrupt, which is taken after the `outb`. */
static bool trans_outb(DisasContext *dc, arg_outb *a)
{
    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    if (is_refused(dc)) {
        return true;
    }
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_outb(tcg_env, load_reg(dc, a->a), load_reg(dc, a->b));
    tcg_gen_movi_i32(cpu_ip, dc->pc + 4);
    dc->base.is_jmp = DISAS_EXIT;
    return true;
}

static bool trans_mfc(DisasContext *dc, arg_mfc *a)
{
    TCGv_i32 val;

    if (!is_ctrl_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    if (is_refused(dc)) {
        return true;
    }
    val = tcg_temp_new_i32();
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_mfc(val, tcg_env, tcg_constant_i32(a->a));
    store_reg(dc, a->b, val);
    return true;
}

/*
 * A control register may turn paging or the array on or off, or change
 * the TLB, so the block ends after `mtc`.
 */
static bool trans_mtc(DisasContext *dc, arg_mtc *a)
{
    if (!is_reg(a->a) || !is_ctrl_reg(a->b)) {
        return false;
    }
    if (is_refused(dc)) {
        return true;
    }
    tcg_gen_movi_i32(cpu_ip, dc->pc);
    gen_helper_mtc(tcg_env, tcg_constant_i32(a->b), load_reg(dc, a->a));
    tcg_gen_movi_i32(cpu_ip, dc->pc + 4);
    dc->base.is_jmp = DISAS_EXIT;
    return true;
}

/* Load and Store Instructions */

static bool trans_mov(DisasContext *dc, arg_mov *a)
{
    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    store_reg(dc, a->b, load_reg(dc, a->a));
    return true;
}

static bool trans_li(DisasContext *dc, arg_li *a)
{
    if (!is_reg(a->b)) {
        return false;
    }
    store_reg(dc, a->b, load_imm(a->i));
    return true;
}

/* `lih` replaces the upper half of a register and keeps the lower. */
static bool trans_lih(DisasContext *dc, arg_lih *a)
{
    TCGv_i32 val;

    if (!is_reg(a->b)) {
        return false;
    }
    val = load_reg(dc, a->b);
    tcg_gen_deposit_i32(val, val, load_imm(a->i), 16, 16);
    store_reg(dc, a->b, val);
    return true;
}

static bool trans_push(DisasContext *dc, arg_push *a)
{
    if (!is_reg(a->a)) {
        return false;
    }
    gen_push(dc, load_reg(dc, a->a));
    return true;
}

static bool trans_push_i(DisasContext *dc, arg_push_i *a)
{
    gen_push(dc, load_imm(a->i));
    return true;
}

/* `pop` into `sp` keeps the popped value. */
static bool trans_pop(DisasContext *dc, arg_pop *a)
{
    TCGv_i32 addr, val;

    if (!is_reg(a->b)) {
        return false;
    }
    addr = load_reg(dc, ALM_SP);
    val = tcg_temp_new_i32();
    tcg_gen_qemu_ld_i32(val, addr, dc->mem_idx, MO_LEUL | MO_ALIGN);
    tcg_gen_addi_i32(addr, addr, 4);
    store_reg(dc, ALM_SP, addr);
    store_reg(dc, a->b, val);
    return true;
}

static bool trans_sr(DisasContext *dc, arg_sr *a)
{
    return gen_store(dc, a, MO_32);
}

static bool trans_srh(DisasContext *dc, arg_srh *a)
{
    return gen_store(dc, a, MO_16);
}

static bool trans_srb(DisasContext *dc, arg_srb *a)
{
    return gen_store(dc, a, MO_8);
}

static bool trans_lr(DisasContext *dc, arg_lr *a)
{
    return gen_load(dc, a, MO_32);
}

static bool trans_lrh(DisasContext *dc, arg_lrh *a)
{
    return gen_load(dc, a, MO_16 | MO_SIGN);
}

static bool trans_lrb(DisasContext *dc, arg_lrb *a)
{
    return gen_load(dc, a, MO_8 | MO_SIGN);
}

static bool trans_lrhu(DisasContext *dc, arg_lrhu *a)
{
    return gen_load(dc, a, MO_16);
}

static bool trans_lrbu(DisasContext *dc, arg_lrbu *a)
{
    return gen_load(dc, a, MO_8);
}

/* Arithmetic and Logic Instructions */

static bool trans_add(DisasContext *dc, arg_add *a)
{
    return is_reg(a->a) &&
           gen_add_sub(dc, load_reg(dc, a->a), a->b, false, false, true);
}

static bool trans_add_i(DisasContext *dc, arg_add_i *a)
{
    return gen_add_sub(dc, load_imm(a->i), a->b, false, false, true);
}

static bool trans_adc(DisasContext *dc, arg_adc *a)
{
    return is_reg(a->a) &&
           gen_add_sub(dc, load_reg(dc, a->a), a->b, false, true, true);
}

static bool trans_adc_i(DisasContext *dc, arg_adc_i *a)
{
    return gen_add_sub(dc, load_imm(a->i), a->b, false, true, true);
}

static bool trans_sub(DisasContext *dc, arg_sub *a)
{
    return is_reg(a->a) &&
           gen_add_sub(dc, load_reg(dc, a->a), a->b, true, false, true);
}

static bool trans_sub_i(DisasContext *dc, arg_sub_i *a)
{
    return gen_add_sub(dc, load_imm(a->i), a->b, true, false, true);
}

static bool trans_sbb(DisasContext *dc, arg_sbb *a)
{
    return is_reg(a->a) &&
           gen_add_sub(dc, load_reg(dc, a->a), a->b, true, true, true);
}

static bool trans_sbb_i(DisasContext *dc, arg_sbb_i *a)
{
    return gen_add_sub(dc, load_imm(a->i), a->b, true, true, true);
}

static bool trans_cmp(DisasContext *dc, arg_cmp *a)
{
    return is_reg(a->a) &&
           gen_add_sub(dc, load_reg(dc, a->a), a->b, true, false, false);
}

static bool trans_cmp_i(DisasContext *dc, arg_cmp_i *a)
{
    return gen_add_sub(dc, load_imm(a->i), a->b, true, false, false);
}

static bool trans_and(DisasContext *dc, arg_and *a)
{
    return is_reg(a->a) &&
           gen_logic(dc, load_reg(dc, a->a), a->b, tcg_gen_and_i32, true);
}

static bool trans_and_i(DisasContext *dc, arg_and_i *a)
{
    return gen_logic(dc, load_imm(a->i), a->b, tcg_gen_and_i32, true);
}

static bool trans_test(DisasContext *dc, arg_test *a)
{
    return is_reg(a->a) &&
           gen_logic(dc, load_reg(dc, a->a), a->b, tcg_gen_and_i32, false);
}

static bool trans_test_i(DisasContext *dc, arg_test_i *a)
{
    return gen_logic(dc, load_imm(a->i), a->b, tcg_gen_and_i32, false);
}

static bool trans_or(DisasContext *dc, arg_or *a)
{
    return is_reg(a->a) &&
           gen_logic(dc, load_reg(dc, a->a), a->b, tcg_gen_or_i32, true);
}

static bool trans_or_i(DisasContext *dc, arg_or_i *a)
{
    return gen_logic(dc, load_imm(a->i), a->b, tcg_gen_or_i32, true);
}

static bool trans_xor(DisasContext *dc, arg_xor *a)
{
    return is_reg(a->a) &&
           gen_logic(dc, load_reg(dc, a->a), a->b, tcg_gen_xor_i32, true);
}

static bool trans_xor_i(DisasContext *dc, arg_xor_i *a)
{
    return gen_logic(dc, load_imm(a->i), a->b, tcg_gen_xor_i32, true);
}

/* `not`, `mul` and `popcnt` keep the flags. */
static bool trans_not(DisasContext *dc, arg_not *a)
{
    TCGv_i32 val;

    if (!is_reg(a->b)) {
        return false;
    }
    val = load_reg(dc, a->b);
    tcg_gen_not_i32(val, val);
    store_reg(dc, a->b, val);
    return true;
}

static bool trans_shl(DisasContext *dc, arg_shl *a)
{
    return gen_shift(dc, ALM_SHL, a->a, a->b);
}

static bool trans_shl_i(DisasContext *dc, arg_shl_i *a)
{
    return gen_shift_i(dc, ALM_SHL, a->i, a->b);
}

static bool trans_shr(DisasContext *dc, arg_shr *a)
{
    return gen_shift(dc, ALM_SHR, a->a, a->b);
}

static bool trans_shr_i(DisasContext *dc, arg_shr_i *a)
{
    return gen_shift_i(dc, ALM_SHR, a->i, a->b);
}

static bool trans_sar(DisasContext *dc, arg_sar *a)
{
    return gen_shift(dc, ALM_SAR, a->a, a->b);
}

static bool trans_sar_i(DisasContext *dc, arg_sar_i *a)
{
    return gen_shift_i(dc, ALM_SAR, a->i, a->b);
}

static bool gen_mul(DisasContext *dc, TCGv_i32 src, int b)
{
    TCGv_i32 val;

    if (!is_reg(b)) {
        return false;
    }
    val = load_reg(dc, b);
    tcg_gen_mul_i32(val, val, src);
    store_reg(dc, b, val);
    return true;
}

static bool trans_mul(DisasContext *dc, arg_mul *a)
{
    return is_reg(a->a) && gen_mul(dc, load_reg(dc, a->a), a->b);
}

static bool trans_mul_i(DisasContext *dc, arg_mul_i *a)
{
    return gen_mul(dc, load_imm(a->i), a->b);
}

/* `dot4 rA rB rC`: all three registers are read before rC is written. */
static bool trans_dot4(DisasContext *dc, arg_dot4 *a)
{
    TCGv_i32 res;

    if (!is_reg(a->a) || !is_reg(a->b) || !is_reg(a->c)) {
        return false;
    }
    res = tcg_temp_new_i32();
    gen_helper_dot4(res, load_reg(dc, a->a), load_reg(dc, a->b),
                    load_reg(dc, a->c));
    store_reg(dc, a->c, res);
    return true;
}

static bool trans_popcnt(DisasContext *dc, arg_popcnt *a)
{
    TCGv_i32 val;

    if (!is_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    val = load_reg(dc, a->a);
    tcg_gen_ctpop_i32(val, val);
    store_reg(dc, a->b, val);
    return true;
}

/* Jump and Subroutine Control Instructions */

/*
 * The immediate form of a jump names its target in instructions from the
 * jump itself: `ip + 4 * immediate`.
 */
static bool trans_jmp(DisasContext *dc, arg_jmp *a)
{
    if (!is_reg(a->a)) {
        return false;
    }
    store_reg(dc, ALM_IP, load_reg(dc, a->a));
    return true;
}

static bool trans_jmp_i(DisasContext *dc, arg_jmp_i *a)
{
    gen_jump_to(dc, dc->pc + 4 * a->i, NULL);
    return true;
}

/* `call` leaves the return address in `lr`; `call lr` jumps to the old. */
static bool trans_call(DisasContext *dc, arg_call *a)
{
    TCGv_i32 dest;

    if (!is_reg(a->a)) {
        return false;
    }
    dest = load_reg(dc, a->a);
    tcg_gen_movi_i32(cpu_lr, dc->pc + 4);
    store_reg(dc, ALM_IP, dest);
    return true;
}

static bool trans_call_i(DisasContext *dc, arg_call_i *a)
{
    tcg_gen_movi_i32(cpu_lr, dc->pc + 4);
    gen_jump_to(dc, dc->pc + 4 * a->i, NULL);
    return true;
}

static bool trans_ret(DisasContext *dc, arg_ret *a)
{
    store_reg(dc, ALM_IP, cpu_lr);
    return true;
}

/* The conditions run from 0, `e`, to 9, `a`; the opcodes above refuse. */
static bool trans_jcc(DisasContext *dc, arg_jcc *a)
{
    TCGv_i32 dest;

    if (!is_reg(a->a) || a->c > 9) {
        return false;
    }
    dest = load_reg(dc, a->a);
    tcg_gen_movcond_i32(TCG_COND_NE, dest, gen_cond(a->c),
                        tcg_constant_i32(0), dest,
                        tcg_constant_i32(dc->pc + 4));
    store_reg(dc, ALM_IP, dest);
    return true;
}

static bool trans_jcc_i(DisasContext *dc, arg_jcc_i *a)
{
    if (a->c > 9) {
        return false;
    }
    gen_jump_to(dc, dc->pc + 4 * a->i, gen_cond(a->c));
    return true;
}

static bool trans_setcc(DisasContext *dc, arg_setcc *a)
{
    if (!is_reg(a->b) || a->c > 9) {
        return false;
    }
    store_reg(dc, a->b, gen_cond(a->c));
    return true;
}

/* Instructions of the Array of the Dot Products */

static bool trans_mfa(DisasContext *dc, arg_mfa *a)
{
    TCGv_i32 val;

    if (!is_dot_reg(a->a) || !is_reg(a->b)) {
        return false;
    }
    gen_check_array(dc);
    val = tcg_temp_new_i32();
    gen_helper_mfa(val, tcg_env, tcg_constant_i32(a->a));
    store_reg(dc, a->b, val);
    return true;
}

static bool trans_mta(DisasContext *dc, arg_mta *a)
{
    if (!is_reg(a->a) || !is_dot_reg(a->b)) {
        return false;
    }
    gen_check_array(dc);
    gen_helper_mta(tcg_env, tcg_constant_i32(a->b), load_reg(dc, a->a));
    return true;
}

/* `dotv` sets the flags by the sum, as a logic instruction does. */
static bool trans_dotv(DisasContext *dc, arg_dotv *a)
{
    TCGv_i32 res;

    if (!is_reg(a->b)) {
        return false;
    }
    gen_check_array(dc);
    res = tcg_temp_new_i32();
    gen_helper_dotv(res, tcg_env, load_reg(dc, a->b));
    gen_logic_flags(res);
    store_reg(dc, a->b, res);
    return true;
}

/* `dotm rB` adds row i to rB + i, so rB + 2 must be at most `r7`. */
static bool trans_dotm(DisasContext *dc, arg_dotm *a)
{
    if (a->b + ALM_DOT_ROWS - 1 > ALM_R0 + 7) {
        return false;
    }
    gen_check_array(dc);
    gen_helper_dotm(tcg_env, tcg_constant_i32(a->b));
    return true;
}

static bool trans_learn(DisasContext *dc, arg_learn *a)
{
    if (!is_reg(a->a)) {
        return false;
    }
    gen_check_array(dc);
    gen_helper_learn(tcg_env, load_reg(dc, a->a));
    return true;
}

static bool trans_xsh(DisasContext *dc, arg_xsh *a)
{
    if (!is_reg(a->a)) {
        return false;
    }
    gen_check_array(dc);
    gen_helper_xsh(tcg_env, load_reg(dc, a->a));
    return true;
}

static bool trans_ssat(DisasContext *dc, arg_ssat *a)
{
    TCGv_i32 res;

    if (!is_reg(a->b)) {
        return false;
    }
    res = tcg_temp_new_i32();
    gen_helper_ssat(res, load_reg(dc, a->b));
    store_reg(dc, a->b, res);
    return true;
}

static bool trans_usat(DisasContext *dc, arg_usat *a)
{
    TCGv_i32 res;

    if (!is_reg(a->b)) {
        return false;
    }
    res = tcg_temp_new_i32();
    gen_helper_usat(res, load_reg(dc, a->b));
    store_reg(dc, a->b, res);
    return true;
}

/* The Translator */

/*
 * A block stays in one page, so that one translation of the page serves it;
 * in lockstep it holds one instruction, and the machine takes a turn after
 * each. A block at an address that is not a multiple of 4 holds the fetch
 * that raises the misaligned exception.
 */
static void alm_tr_init_disas_context(DisasContextBase *dcb, CPUState *cs)
{
    DisasContext *dc = container_of(dcb, DisasContext, base);
    int bound;

    dc->tb_flags = dc->base.tb->flags;
    dc->mem_idx = cpu_mmu_index(cs, false);
    dc->done = 0;
    dc->jmp_cond = NULL;
    bound = -(dc->base.pc_first | TARGET_PAGE_MASK) / 4;
    dc->base.max_insns = MIN(dc->base.max_insns, MAX(bound, 1));
    if (dc->tb_flags & ALM_TB_LOCKSTEP) {
        dc->base.max_insns = 1;
    }
}

/*
 * Outside lockstep a block may hold more instructions than remain before
 * the bound of `max-retired`. It would run past the bound, where
 * `asc_reftrace` stops, and a debugger would read the registers of a later
 * instruction. Such a block leaves before its first instruction, and the
 * main loop translates it again with only those that remain
 * (`helper_bound_block`). The count that remains, less one, is compared
 * unsigned: with no bound `max_retired` is 0, and the difference wraps to
 * a count larger than any block, as it does once the count has reached
 * the bound, where the run has ended. A block of one instruction, as every
 * block in lockstep is, never passes the bound.
 */
static void alm_tr_tb_start(DisasContextBase *dcb, CPUState *cs)
{
    DisasContext *dc = container_of(dcb, DisasContext, base);
    TCGLabel *within;
    TCGv_i64 left, count;

    if (dc->base.max_insns == 1) {
        return;
    }
    within = gen_new_label();
    left = tcg_temp_new_i64();
    count = tcg_temp_new_i64();
    tcg_gen_ld_i64(left, tcg_env, offsetof(CPUAlmState, max_retired));
    tcg_gen_ld_i64(count, tcg_env, offsetof(CPUAlmState, retired));
    tcg_gen_sub_i64(left, left, count);
    tcg_gen_subi_i64(left, left, 1);
    tcg_gen_brcondi_i64(TCG_COND_GEU, left, dc->base.max_insns - 1, within);
    gen_helper_bound_block(tcg_env);
    gen_set_label(within);
}

static void alm_tr_insn_start(DisasContextBase *dcb, CPUState *cs)
{
    DisasContext *dc = container_of(dcb, DisasContext, base);

    tcg_gen_insn_start(dcb->pc_next, dc->done, 0);
}

/*
 * A jump to an address that is not a multiple of 4 raises the misaligned
 * exception at the fetch. In lockstep the fetch of any other instruction
 * goes through the tags of the instruction cache first, which may refill
 * the TLB or raise the exception of the fetch, as the CPU's fetch does.
 * Every instruction that does not raise an exception completes and is
 * counted, and with the rows of `end-file` one that does not jump keeps
 * its row with `ip` at the next.
 */
static void alm_tr_translate_insn(DisasContextBase *dcb, CPUState *cs)
{
    DisasContext *dc = container_of(dcb, DisasContext, base);

    dc->pc = dc->base.pc_next;
    if (dc->pc % 4 != 0) {
        gen_add_retired(dc, 0);
        gen_helper_misaligned_fetch(tcg_env);
        dc->base.is_jmp = DISAS_NORETURN;
        dc->base.pc_next += 4; // a block is never empty
        return;
    }
    dc->insn = translator_ldl_end(cpu_env(cs), &dc->base, dc->pc, MO_LE);
    if (dc->tb_flags & ALM_TB_LOCKSTEP) {
        gen_helper_fetch(tcg_env, tcg_constant_i32(dc->pc));
    }
    if (!decode(dc, dc->insn)) {
        gen_exception(dc, ALM_EXCP_INVALID_INSTR);
    }
    dc->base.pc_next += 4;
    if (dc->base.is_jmp == DISAS_NEXT && (dc->tb_flags & ALM_TB_ROWS)) {
        tcg_gen_movi_i32(cpu_ip, dc->base.pc_next);
        gen_keep_row(dc, dc->done);
    }
    if (dc->base.is_jmp != DISAS_NORETURN) {
        ++dc->done;
    }
}

/*
 * Leaves the block for `dest`, chained to the block there when it is in
 * the same page.
 */
static void gen_goto_tb(DisasContext *dc, int n, uint32_t dest)
{
    tcg_gen_movi_i32(cpu_ip, dest);
    gen_retire(dc);
    if (translator_use_goto_tb(&dc->base, dest)) {
        tcg_gen_goto_tb(n);
        tcg_gen_exit_tb(dc->base.tb, n);
    } else {
        tcg_gen_lookup_and_goto_ptr();
    }
}

/*
 * The end of a block. Outside lockstep its instructions are counted
 * first; in both modes its last instruction retires once `ip` holds the
 * next.
 */
static void alm_tr_tb_stop(DisasContextBase *dcb, CPUState *cs)
{
    DisasContext *dc = container_of(dcb, DisasContext, base);
    TCGLabel *not_taken;

    if (dc->base.is_jmp == DISAS_NORETURN) {
        return;
    }
    if (!(dc->tb_flags & ALM_TB_LOCKSTEP)) {
        gen_add_retired(dc, 0);
    }

    switch (dc->base.is_jmp) {
    case DISAS_NEXT:
    case DISAS_TOO_MANY:
        gen_goto_tb(dc, 0, dc->base.pc_next);
        break;
    case DISAS_DIRECT:
        if (!dc->jmp_cond) {
            gen_goto_tb(dc, 0, dc->jmp_dest);
            break;
        }
        not_taken = gen_new_label();
        tcg_gen_brcondi_i32(TCG_COND_EQ, dc->jmp_cond, 0, not_taken);
        gen_goto_tb(dc, 1, dc->jmp_dest);
        gen_set_label(not_taken);
        gen_goto_tb(dc, 0, dc->base.pc_next);
        break;
    case DISAS_JUMP:
        gen_retire(dc);
        tcg_gen_lookup_and_goto_ptr();
        break;
    case DISAS_EXIT:
        gen_retire(dc);
        tcg_gen_exit_tb(NULL, 0);
        break;
    default:
        g_assert_not_reached();
    }
}

static const TranslatorOps alm_tr_ops = {
    .init_disas_context = alm_tr_init_disas_context,
    .tb_start           = alm_tr_tb_start,
    .insn_start         = alm_tr_insn_start,
    .translate_insn     = alm_tr_translate_insn,
    .tb_stop            = alm_tr_tb_stop,
};

void alm_translate_code(CPUState *cs, TranslationBlock *tb,
                        int *max_insns, vaddr pc, void *host_pc)
{
    DisasContext ctx;

    translator_loop(cs, tb, max_insns, pc, host_pc, &alm_tr_ops, &ctx.base,
                    TCG_TYPE_VA);
}

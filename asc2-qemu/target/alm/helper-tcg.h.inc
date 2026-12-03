/*
 * The helpers of the translator, in `excp_helper.c` and `op_helper.c`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

/* Raises an exception at the instruction that `ip` holds. */
DEF_HELPER_FLAGS_2(exception, TCG_CALL_NO_WG, noreturn, env, i32)
/* Raises the misaligned exception of the fetch from `ip`. */
DEF_HELPER_FLAGS_1(misaligned_fetch, TCG_CALL_NO_WG, noreturn, env)
/* In lockstep: the fetch of the instruction at the address, by the cache. */
DEF_HELPER_FLAGS_2(fetch, TCG_CALL_NO_WG, void, env, i32)
/* In lockstep: the instruction at the address, of the word, has retired. */
DEF_HELPER_3(retire, void, env, i32, i32)
/*
 * Outside lockstep, the block holds more instructions than remain before
 * the bound: it is translated again with those that remain.
 */
DEF_HELPER_FLAGS_1(bound_block, TCG_CALL_NO_WG, noreturn, env)
/*
 * Outside lockstep, with the rows of `end-file`: the instruction at the
 * address, of the word, has completed as `retired` plus the offset.
 */
DEF_HELPER_FLAGS_4(keep_row, TCG_CALL_NO_WG, void, env, i32, i32, s32)
/*
 * Outside lockstep, the count of retired instructions has reached
 * `check_at`: the block's last instruction, at the address, of the word,
 * retires to the machine, and the machine checks the run.
 */
DEF_HELPER_3(retire_check, void, env, i32, i32)

/*
 * The helpers of the system instructions.
 *
 * The translator stores `ip` of the instruction before it calls one. `int`
 * and `hlt` leave the block. After `iret` and `mtc` it ends the block:
 * `iret` changes `ip` and the mode, and `mtc` may change the mode of
 * translation and the TLB.
 */

/* `int N`: enters the trap of vector 6 with N in the cause, and retires. */
DEF_HELPER_2(do_int, noreturn, env, i32)

/* `iret`: `ip`, the flags and T of `cr0` from the trap record. */
DEF_HELPER_1(iret, void, env)

/* `hlt`: retires, then waits for an interrupt or ends a parked run. */
DEF_HELPER_1(hlt, noreturn, env)

/* `mfc` and `mtc`: the control register by its number. */
DEF_HELPER_FLAGS_2(mfc, TCG_CALL_NO_WG, i32, env, i32)
DEF_HELPER_3(mtc, void, env, i32, i32)

/* `inb` of a port, and `outb` of a value to a port: the low bytes count. */
DEF_HELPER_FLAGS_2(inb, TCG_CALL_NO_WG, i32, env, i32)
DEF_HELPER_FLAGS_3(outb, TCG_CALL_NO_WG, void, env, i32, i32)

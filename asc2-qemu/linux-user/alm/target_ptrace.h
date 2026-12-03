/*
 * The registers of an Alm process as ptrace and a signal frame hold them,
 * in the order of the CPU's registers.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_TARGET_PTRACE_H
#define ALM_TARGET_PTRACE_H

struct target_user_regs_struct {
    abi_ulong r[8];
    abi_ulong fp;
    abi_ulong sp;
    abi_ulong lr;
    abi_ulong ip;
    abi_ulong flags;
};

#endif /* ALM_TARGET_PTRACE_H */

/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * The registers of a program as a debugger and a signal handler see them.
 */
#ifndef _UAPI_ASM_ALM_PTRACE_H
#define _UAPI_ASM_ALM_PTRACE_H

/* The requests of ptrace that stop a system call before the kernel makes it */
#define PTRACE_SYSEMU			0x1f
#define PTRACE_SYSEMU_SINGLESTEP	0x20

#ifndef __ASSEMBLER__

struct user_regs_struct {
	unsigned long r0;
	unsigned long r1;
	unsigned long r2;
	unsigned long r3;
	unsigned long r4;
	unsigned long r5;
	unsigned long r6;
	unsigned long r7;
	unsigned long fp;
	unsigned long sp;
	unsigned long lr;
	unsigned long ip;
	unsigned long flags;
};

#endif /* __ASSEMBLER__ */

#endif /* _UAPI_ASM_ALM_PTRACE_H */

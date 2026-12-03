/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * What the kernel saves of a program on its stack before it runs a signal
 * handler, and puts back when the handler returns.
 */
#ifndef _UAPI_ASM_ALM_SIGCONTEXT_H
#define _UAPI_ASM_ALM_SIGCONTEXT_H

#include <asm/ptrace.h>

struct sigcontext {
	struct user_regs_struct regs;
};

#endif /* _UAPI_ASM_ALM_SIGCONTEXT_H */

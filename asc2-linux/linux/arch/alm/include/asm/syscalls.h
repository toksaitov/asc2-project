/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ASM_ALM_SYSCALLS_H
#define _ASM_ALM_SYSCALLS_H

#include <linux/linkage.h>

/* In signal.c. The one system call that the port itself defines. */
asmlinkage long sys_rt_sigreturn(void);

#endif /* _ASM_ALM_SYSCALLS_H */

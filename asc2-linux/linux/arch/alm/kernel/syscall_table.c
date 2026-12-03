// SPDX-License-Identifier: GPL-2.0
/*
 * The table of the system calls: the function of each number, from
 * scripts/syscall.tbl. The functions take from no argument to six, so the
 * table holds plain addresses, and `do_syscall` calls each as a function of
 * six: C leaves the arguments that a function does not read on the stack.
 */

#include <linux/syscalls.h>
#include <asm/syscall.h>
#include <asm/syscalls.h>
#include <asm/unistd.h>

#define __SYSCALL(nr, call)	[nr] = (call),
#define __SYSCALL_WITH_COMPAT(nr, native, compat)	__SYSCALL(nr, native)

#define sys_mmap2	sys_mmap_pgoff

void * const sys_call_table[__NR_syscalls] = {
	[0 ... __NR_syscalls - 1] = sys_ni_syscall,
#include <asm/syscall_table_32.h>
};

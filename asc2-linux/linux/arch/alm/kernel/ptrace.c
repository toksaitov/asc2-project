// SPDX-License-Identifier: GPL-2.0
/*
 * Tracing of one program by another. The kernel gives a debugger what every
 * machine gives: the memory of the traced program and its signals. The
 * registers are not shown yet.
 */

#include <linux/ptrace.h>
#include <linux/sched.h>

void ptrace_disable(struct task_struct *child)
{
}

long arch_ptrace(struct task_struct *child, long request,
		 unsigned long addr, unsigned long data)
{
	return ptrace_request(child, request, addr, data);
}

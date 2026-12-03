// SPDX-License-Identifier: GPL-2.0
/*
 * The offsets that the assembly files need of the structures of C. The build
 * compiles this file to assembly and makes asm-offsets.h of the lines it
 * finds there.
 */

#define COMPILE_OFFSETS

#include <linux/kbuild.h>
#include <linux/sched.h>
#include <linux/stddef.h>
#include <asm/machine.h>
#include <asm/ptrace.h>
#include <asm/setup.h>
#include <asm/thread_info.h>

int main(void)
{
	/* struct pt_regs */
	OFFSET(PT_R0, pt_regs, r0);
	OFFSET(PT_R1, pt_regs, r1);
	OFFSET(PT_R2, pt_regs, r2);
	OFFSET(PT_R3, pt_regs, r3);
	OFFSET(PT_R4, pt_regs, r4);
	OFFSET(PT_R5, pt_regs, r5);
	OFFSET(PT_R6, pt_regs, r6);
	OFFSET(PT_R7, pt_regs, r7);
	OFFSET(PT_FP, pt_regs, fp);
	OFFSET(PT_SP, pt_regs, sp);
	OFFSET(PT_LR, pt_regs, lr);
	OFFSET(PT_IP, pt_regs, ip);
	OFFSET(PT_FLAGS, pt_regs, flags);
	OFFSET(PT_CAUSE, pt_regs, cause);
	OFFSET(PT_ADDR, pt_regs, addr);
	OFFSET(PT_ORIG_R0, pt_regs, orig_r0);
	DEFINE(PT_SIZE, sizeof(struct pt_regs));
	BLANK();

	/* struct task_struct */
	OFFSET(TASK_THREAD_SP, task_struct, thread.sp);
	OFFSET(TASK_THREAD_ARRAY_USED, task_struct, thread.array_used);
	DEFINE(_THREAD_SIZE, THREAD_SIZE);
	BLANK();

	/* The place of the vector of `int` in the interrupt vector table */
	DEFINE(IVT_INT, CPU_EXCPT_INT * sizeof(unsigned long));
	BLANK();

	/* The room of `boot_command_line` */
	DEFINE(_COMMAND_LINE_SIZE, COMMAND_LINE_SIZE);

	return 0;
}

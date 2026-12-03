// SPDX-License-Identifier: GPL-2.0
/*
 * Interrupts of devices. The lines belong to the interrupt controller of the
 * chip, whose driver is drivers/irqchip/irq-alm-pic.c. This file is the way
 * from entry.S to that driver.
 */

#include <linux/entry-common.h>
#include <linux/hardirq.h>
#include <linux/init.h>
#include <linux/irq.h>
#include <linux/printk.h>
#include <asm/irq.h>
#include <asm/irq_regs.h>
#include <asm/ptrace.h>
#include <asm/traps.h>

/* The kernel without the driver of the interrupt controller. */
void __init __weak alm_pic_init(void)
{
}

void __init init_IRQ(void)
{
	alm_pic_init();
}

/*
 * A device interrupt, from `handle_irq` of entry.S. The driver of the
 * interrupt controller has named its handler with `set_handle_irq`. The
 * handler finds the line in the vector of the frame, `regs_vector`, less the
 * first vector that the driver gave the controller.
 */
asmlinkage __visible void do_irq(struct pt_regs *regs)
{
	irqentry_state_t state = irqentry_enter(regs);
	struct pt_regs *old_regs;

	irq_enter_rcu();
	old_regs = set_irq_regs(regs);
	if (handle_arch_irq)
		handle_arch_irq(regs);
	else
		pr_err_once("Interrupt on vector %lu with no handler\n",
			    regs_vector(regs));
	set_irq_regs(old_regs);
	irq_exit_rcu();

	irqentry_exit(regs, state);
}

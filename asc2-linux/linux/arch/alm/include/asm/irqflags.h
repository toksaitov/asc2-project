/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The interrupt flag. `cli` clears it and `sti` sets it, as on x86. The
 * register `flags` shows it, and a write to `flags` does not change it, so
 * putting an old state back is a `sti` or nothing.
 */
#ifndef _ASM_ALM_IRQFLAGS_H
#define _ASM_ALM_IRQFLAGS_H

#include <asm/machine.h>

static inline unsigned long arch_local_save_flags(void)
{
	unsigned long flags;

	asm volatile("mov flags %0" : "=r" (flags));
	return flags;
}

static inline void arch_local_irq_enable(void)
{
	asm volatile("sti" : : : "memory");
}

static inline void arch_local_irq_disable(void)
{
	asm volatile("cli" : : : "memory");
}

static inline unsigned long arch_local_irq_save(void)
{
	unsigned long flags = arch_local_save_flags();

	arch_local_irq_disable();
	return flags;
}

static inline int arch_irqs_disabled_flags(unsigned long flags)
{
	return !(flags & CPU_FLAG_I);
}

static inline int arch_irqs_disabled(void)
{
	return arch_irqs_disabled_flags(arch_local_save_flags());
}

static inline void arch_local_irq_restore(unsigned long flags)
{
	if (!arch_irqs_disabled_flags(flags))
		arch_local_irq_enable();
}

#endif /* _ASM_ALM_IRQFLAGS_H */

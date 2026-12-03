// SPDX-License-Identifier: GPL-2.0
/*
 * The registers of devices that are memory. The kernel's window shows every
 * physical address below KERN_BASE at KERN_BASE above it, in kernel mode
 * only and with no table asked, so a register is mapped already: the
 * registers of the bridge at 0x00ff0000 are at 0x80ff0000.
 */

#include <linux/export.h>
#include <linux/io.h>
#include <asm/machine.h>

void __iomem *ioremap(phys_addr_t addr, size_t size)
{
	if (addr >= KERN_BASE || size > KERN_BASE - addr)
		return NULL;

	return (void __iomem *)(KERN_BASE + addr);
}
EXPORT_SYMBOL(ioremap);

void iounmap(volatile void __iomem *addr)
{
}
EXPORT_SYMBOL(iounmap);

// SPDX-License-Identifier: GPL-2.0
/*
 * The console of the first messages: every byte goes to the data register of
 * the bridge's console once the status register says that it takes one. The
 * console prints from the first line of the log on, and the kernel drops it
 * when the driver of the console registers.
 */

#include <linux/console.h>
#include <linux/init.h>
#include <linux/io.h>
#include <asm/machine.h>
#include <asm/setup.h>

static void early_console_putc(char c)
{
	void __iomem *stat = RP_REG(RP_CON_STAT_ADDR);
	void __iomem *data = RP_REG(RP_CON_DATA_ADDR);

	while (!(readl(stat) & RP_CON_FLAG_OUTPUT))
		cpu_relax();
	writel(c, data);
}

static void early_console_write(struct console *con, const char *s,
				unsigned int count)
{
	while (count--) {
		if (*s == '\n')
			early_console_putc('\r');
		early_console_putc(*s++);
	}
}

static struct console early_console_dev = {
	.name	= "early",
	.write	= early_console_write,
	.flags	= CON_PRINTBUFFER | CON_BOOT,
	.index	= -1,
};

void __init early_console_init(void)
{
	register_console(&early_console_dev);
}

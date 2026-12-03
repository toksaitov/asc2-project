// SPDX-License-Identifier: GPL-2.0
/*
 * Time. The tick belongs to the timer of the chip, whose driver is
 * drivers/clocksource/timer-alm-pit.c. Delays read the clock of the bridge,
 * which counts microseconds.
 */

#include <linux/delay.h>
#include <linux/export.h>
#include <linux/init.h>
#include <linux/io.h>
#include <asm/machine.h>
#include <asm/processor.h>
#include <asm/timex.h>

/* The kernel without the driver of the timer. */
void __init __weak alm_pit_init(void)
{
}

void __init time_init(void)
{
	alm_pit_init();
}

/* No loop is timed: `udelay` reads a clock. */
void calibrate_delay(void)
{
}

void __delay(unsigned long loops)
{
	while (loops--)
		cpu_relax();
}
EXPORT_SYMBOL(__delay);

/* The clock is 32 bits wide and wraps; the difference of two reads does not. */
void __udelay(unsigned long usecs)
{
	void __iomem *time = RP_REG(RP_TIME_ADDR);
	u32 start = readl(time);

	while (readl(time) - start < usecs)
		cpu_relax();
}
EXPORT_SYMBOL(__udelay);

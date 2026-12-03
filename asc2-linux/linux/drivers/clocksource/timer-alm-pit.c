// SPDX-License-Identifier: GPL-2.0
/*
 * The timer of the Almurut II SoC, which gives the kernel its tick.
 *
 * The timer counts a period of 1 to 65536 steps over and over and requests
 * an interrupt on its line of the interrupt controller at the end of each.
 * It has two I/O ports. A byte written to the command port tells what the
 * next byte written to the data port means: the high byte of the period, or
 * the low byte. The write of the low byte starts a new period. The timer
 * runs from the reset with the longest period and cannot be stopped, and the
 * interrupt controller remembers its request while the line is masked, so
 * the first tick may come as soon as the kernel allows interrupts.
 *
 * The kernel keeps time by counting ticks, HZ of them to a second: its clock
 * is the one of jiffies, which needs no device. The timer cannot tick HZ
 * times in a second of the world. A step is 256 clocks of the chip on a
 * board and one instruction on the emulator, where the bridge counts 8
 * microseconds for an instruction: a tick of 10 ms would come every 1250
 * instructions and leave the CPU to little else. So the period is a number
 * of steps, as in rach2, chosen for the work that a tick costs, and a second
 * of the kernel is HZ such periods long, whatever the clock of the bridge
 * says. A `sleep 1` takes HZ ticks.
 */

#include <linux/clockchips.h>
#include <linux/cpumask.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irqdomain.h>
#include <linux/kernel.h>
#include <asm/machine.h>
#include <asm/timex.h>

#define PIT_CMD_SET_HIGH	0	/* the next data byte is the high byte */
#define PIT_CMD_SET_LOW		1	/* the next data byte is the low byte */

/* Steps in a tick, from 1 to 0xffff; 0 stands for 65536. */
#define PIT_PERIOD		0x8000

static int alm_pit_set_periodic(struct clock_event_device *evt)
{
	outb(PIT_CMD_SET_HIGH, PIT_CMD_IO_PORT);
	outb(PIT_PERIOD >> 8, PIT_DATA_IO_PORT);
	outb(PIT_CMD_SET_LOW, PIT_CMD_IO_PORT);
	outb(PIT_PERIOD & 0xff, PIT_DATA_IO_PORT);

	return 0;
}

static struct clock_event_device alm_pit_clockevent = {
	.name			= "alm-pit",
	.features		= CLOCK_EVT_FEAT_PERIODIC,
	.rating			= 100,
	.set_state_periodic	= alm_pit_set_periodic,
};

/* The kernel has put its work of a tick into `event_handler`. */
static irqreturn_t alm_pit_interrupt(int irq, void *dev_id)
{
	struct clock_event_device *evt = dev_id;

	evt->event_handler(evt);

	return IRQ_HANDLED;
}

/*
 * Interrupts are off when `time_init` calls this function. The registration
 * sets the period, and the first tick waits until the kernel allows
 * interrupts.
 */
void __init alm_pit_init(void)
{
	unsigned int irq = irq_create_mapping(NULL, PIT_IRQ);

	if (!irq || request_irq(irq, alm_pit_interrupt, IRQF_TIMER, "timer",
				&alm_pit_clockevent))
		panic("No interrupt for the timer");

	alm_pit_clockevent.irq = irq;
	alm_pit_clockevent.cpumask = cpumask_of(0);
	clockevents_register_device(&alm_pit_clockevent);
}

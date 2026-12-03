// SPDX-License-Identifier: GPL-2.0
/*
 * The interrupt controller of the Almurut II SoC.
 *
 * It has eight lines and two I/O ports. A byte written to the command port
 * tells what the next byte written to the data port means: the mask, or the
 * vector of line 0. A read of the data port gives the mask. A bit of the
 * mask that is 1 keeps its line from interrupting the CPU.
 *
 * The lines are of two kinds. The controller remembers a request of the
 * timer or of the keyboard, also while the line is masked, and forgets it
 * when the CPU takes it, so there is nothing to acknowledge and no end of
 * an interrupt to tell. The line of the bridge is a level: it requests for
 * as long as a device of the bridge has something to say, and the controller
 * does not remember it. It stays masked while its handlers run, since it
 * would interrupt again the moment the CPU allowed it.
 *
 * A driver gets the number that the kernel has for a line with
 * `irq_create_mapping(NULL, line)`. The console and the disk of the bridge
 * share the line RP_IRQ: each asks for it with IRQF_SHARED, and its handler
 * finds out from the registers of the bridge whether the request is its own.
 */

#include <linux/bits.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>
#include <linux/kernel.h>
#include <asm/irq.h>
#include <asm/machine.h>
#include <asm/ptrace.h>

#define PIC_LINES		8

#define PIC_CMD_SET_MASK	0	/* the next data byte is the mask */
#define PIC_CMD_SET_VEC_OFF	1	/* the next data byte is the vector of line 0 */

#define PIC_MASK_ALL		0xff

/* The vector of line 0: the first one after the exceptions of the CPU. */
#define PIC_VEC_OFF		CPU_EXCPTS

static struct irq_domain *alm_pic_domain;

static void alm_pic_set_mask(u8 mask)
{
	outb(PIC_CMD_SET_MASK, PIC_CMD_IO_PORT);
	outb(mask, PIC_DATA_IO_PORT);
}

/*
 * The kernel calls the three functions below with interrupts off, and the
 * machine has one CPU, so nothing comes between the read of the mask and
 * its write.
 */
static void alm_pic_mask(struct irq_data *data)
{
	alm_pic_set_mask(inb(PIC_DATA_IO_PORT) | BIT(irqd_to_hwirq(data)));
}

static void alm_pic_unmask(struct irq_data *data)
{
	alm_pic_set_mask(inb(PIC_DATA_IO_PORT) & ~BIT(irqd_to_hwirq(data)));
}

/* The controller forgot the request when the CPU took it. */
static void alm_pic_ack(struct irq_data *data)
{
}

static struct irq_chip alm_pic_chip = {
	.name		= "alm-pic",
	.irq_mask	= alm_pic_mask,
	.irq_unmask	= alm_pic_unmask,
	.irq_ack	= alm_pic_ack,
};

/* Gives a line that a driver has asked for its kind. */
static int alm_pic_map(struct irq_domain *domain, unsigned int irq,
		       irq_hw_number_t line)
{
	if (line == RP_IRQ) {
		irq_set_status_flags(irq, IRQ_LEVEL);
		irq_set_chip_and_handler(irq, &alm_pic_chip, handle_level_irq);
	} else {
		irq_set_chip_and_handler(irq, &alm_pic_chip, handle_edge_irq);
	}

	return 0;
}

static const struct irq_domain_ops alm_pic_domain_ops = {
	.map	= alm_pic_map,
};

/* The line is the vector that the CPU took, counted from the vector of line 0. */
static void alm_pic_handle_irq(struct pt_regs *regs)
{
	generic_handle_domain_irq(alm_pic_domain,
				  regs_vector(regs) - PIC_VEC_OFF);
}

void __init alm_pic_init(void)
{
	/* Every line stays masked until a driver asks for it. */
	alm_pic_set_mask(PIC_MASK_ALL);

	outb(PIC_CMD_SET_VEC_OFF, PIC_CMD_IO_PORT);
	outb(PIC_VEC_OFF, PIC_DATA_IO_PORT);

	/*
	 * No device of the bridge may request the line of the bridge until
	 * its driver allows it, whatever ran before the kernel has left.
	 */
	writel(0, RP_REG(RP_IRQ_ENABLE_ADDR));

	alm_pic_domain = irq_domain_create_linear(NULL, PIC_LINES,
						  &alm_pic_domain_ops, NULL);
	if (!alm_pic_domain)
		panic("No memory for the lines of the interrupt controller");

	irq_set_default_domain(alm_pic_domain);
	set_handle_irq(alm_pic_handle_irq);
}

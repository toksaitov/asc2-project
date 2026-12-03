/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ASM_ALM_IRQ_H
#define _ASM_ALM_IRQ_H

/* The interrupt controller of the chip has eight lines. */
#define NR_IRQS		8

/*
 * The driver of the interrupt controller. `init_IRQ` calls it; it gives the
 * kernel its handler with `set_handle_irq`. Without the driver the function
 * does nothing and no line is ever open.
 */
void alm_pic_init(void);

#include <asm-generic/irq.h>

#endif /* _ASM_ALM_IRQ_H */

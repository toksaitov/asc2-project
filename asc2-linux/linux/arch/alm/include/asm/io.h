/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The two ways to a device. The interrupt controller and the timer of the
 * chip are at I/O ports, which `inb` and `outb` reach, as on x86. The devices
 * of the bridge are registers in memory.
 */
#ifndef _ASM_ALM_IO_H
#define _ASM_ALM_IO_H

#include <linux/types.h>

static inline u8 inb(unsigned long port)
{
	unsigned long value;

	asm volatile("inb %1 %0" : "=r" (value) : "r" (port));
	return value;
}
#define inb inb

static inline void outb(u8 value, unsigned long port)
{
	unsigned long word = value;

	asm volatile("outb %0 %1" : : "r" (word), "r" (port));
}
#define outb outb

#include <asm-generic/io.h>

#endif /* _ASM_ALM_IO_H */

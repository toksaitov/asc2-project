/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The flat format (bFLT, version 4) as the programs for Alm use it.
 *
 * fs/binfmt_flat.c loads a flat file, and `alm-elf2flt` of
 * asc2-linux/tools/elf2flt makes one from a linked ELF file. What the two
 * must agree on is defined here, and both include this file.
 *
 * The file is the header of 64 bytes (include/linux/flat.h), the text, the
 * data and the relocations. The numbers of the header and the relocations
 * have the high byte first, as in the flat file of every machine.
 *
 * A program is linked to run at the address 0, which is the first byte after
 * the header. The text comes first and the data follows it at once; after the
 * data come the variables without a starting value, for which the file has no
 * bytes. The kernel loads the text and the data where it has found memory,
 * apart from each other. So an address of the program that the program holds
 * is wrong until the kernel has added to it the address where the text or the
 * data went: the text for an address below the size of the text, the data for
 * an address from there on. A relocation is the address of one place that
 * holds such an address.
 *
 * The kernel leaves an address of 0 as it is, so the first four bytes of the
 * text are kept free and nothing in a program has the address 0.
 *
 * A place is one of two kinds:
 *
 *   - A word of 32 bits, as a pointer in the data is. In the file its high
 *     byte comes first; the kernel writes it back for the CPU, with the low
 *     byte first. The place may be at any address.
 *
 *   - A pair of instructions, `li` and after it `lih` of the same register,
 *     as the code loads an address. An instruction holds 16 bits of an
 *     immediate value, in the upper half of its word: `li` has the lower half
 *     of the address and `lih` the upper half. The relocation of a pair has
 *     the bit FLAT_ALM_PAIR, and its address is that of the `li`. MicroBlaze
 *     marks its `imm` pairs in the same way.
 */
#ifndef _ASM_ALM_FLAT_H
#define _ASM_ALM_FLAT_H

/* In a relocation: the place is a pair of `li` and `lih`. */
#define FLAT_ALM_PAIR			0x80000000

/* The address of the place that a relocation names. */
#define flat_get_relocate_addr(rel)	((rel) & ~FLAT_ALM_PAIR)

#ifdef __KERNEL__

#include <linux/uaccess.h>
#include <asm/byteorder.h>

/*
 * Reads the address that the place `rp` holds.
 *
 * fs/binfmt_flat.c takes the result for a word of the file, with the high
 * byte first, and turns it over with ntohl(). The address of a pair is read
 * out of two instructions and is already a number of the CPU, so it is turned
 * over here once, and ntohl() turns it back.
 */
static inline int flat_get_addr_from_rp(u32 __user *rp, u32 relval, u32 flags,
					u32 *addr)
{
	u32 low, high;

	if (!(relval & FLAT_ALM_PAIR))
		return copy_from_user(addr, rp, 4) ? -EFAULT : 0;

	if (get_user(low, rp) || get_user(high, rp + 1))
		return -EFAULT;

	*addr = (__force u32)htonl((high & 0xffff0000) | (low >> 16));
	return 0;
}

/*
 * Writes the address `addr`, a number of the CPU, into the place `rp`. The
 * opcode and the register of an instruction of a pair stay as they are.
 */
static inline int flat_put_addr_at_rp(u32 __user *rp, u32 addr, u32 rel)
{
	u32 low, high;

	if (!(rel & FLAT_ALM_PAIR))
		return copy_to_user(rp, &addr, 4) ? -EFAULT : 0;

	if (get_user(low, rp) || get_user(high, rp + 1))
		return -EFAULT;

	low = (low & 0x0000ffff) | (addr << 16);
	high = (high & 0x0000ffff) | (addr & 0xffff0000);

	if (put_user(low, rp) || put_user(high, rp + 1))
		return -EFAULT;
	return 0;
}

#endif /* __KERNEL__ */

#endif /* _ASM_ALM_FLAT_H */

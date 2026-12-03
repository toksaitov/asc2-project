/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Reading and writing the memory of a program.
 *
 * With the MMU the kernel reaches a page of the program at the address that
 * the program uses: the tables of the program are the ones in `cr3` while
 * its task runs, and kernel mode may use an entry that has PTE_U. An address
 * of the program is below TASK_SIZE, which the generic access_ok() checks.
 * The page may be absent, old, clean or forbidden, and the access then
 * faults in the kernel as it would in the program. The copies are those of
 * mm/uaccess.S.
 *
 * Without the MMU the kernel reaches the memory of a program at the address
 * the program gave. An address is good when the whole range lies in RAM,
 * from 0 to `loader_ram_size`, which access_ok() below checks. A fault there
 * comes from the bus, and the copies are those of lib/uaccess.S.
 *
 * In both kernels each instruction of a copy that may fault has an entry in
 * the exception table, `__ex_table`: its address, and the address at which
 * to go on when the fault cannot be repaired. The copy then tells how many
 * bytes it has left.
 */
#ifndef _ASM_ALM_UACCESS_H
#define _ASM_ALM_UACCESS_H

#include <linux/compiler.h>
#include <linux/linkage.h>
#include <linux/types.h>

#ifndef CONFIG_MMU

extern unsigned long loader_ram_size;

static inline int __access_ok(const void __user *ptr, unsigned long size)
{
	unsigned long addr = (unsigned long)ptr;

	return size <= loader_ram_size && addr <= loader_ram_size - size;
}
#define __access_ok __access_ok

#endif /* !CONFIG_MMU */

/*
 * In mm/uaccess.S with the MMU and in lib/uaccess.S without it. Both return
 * the number of bytes that they have not copied or cleared, which is 0
 * unless an access of the program's memory has failed. The caller has
 * checked the addresses with access_ok().
 */
asmlinkage unsigned long __copy_user(void *to, const void *from,
				     unsigned long n);
asmlinkage unsigned long __clear_user(void __user *to, unsigned long n);
#define __clear_user __clear_user

static inline unsigned long raw_copy_from_user(void *to,
					       const void __user *from,
					       unsigned long n)
{
	return __copy_user(to, (__force const void *)from, n);
}

static inline unsigned long raw_copy_to_user(void __user *to,
					     const void *from,
					     unsigned long n)
{
	return __copy_user((__force void *)to, from, n);
}

#define INLINE_COPY_FROM_USER
#define INLINE_COPY_TO_USER

#include <asm-generic/uaccess.h>

#endif /* _ASM_ALM_UACCESS_H */

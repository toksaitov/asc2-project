// SPDX-License-Identifier: GPL-2.0
/*
 * The exception table: the instructions of the kernel that may fault on an
 * address that a program has given, each with the address at which the
 * kernel goes on when the fault cannot be repaired. The entries come from
 * the section `__ex_table`, which mm/uaccess.S fills.
 */

#include <linux/extable.h>
#include <linux/ptrace.h>
#include <asm/extable.h>

/*
 * Sends the kernel on at the other address if the instruction of the trap
 * has an entry, and tells whether it has one.
 */
int fixup_exception(struct pt_regs *regs)
{
	const struct exception_table_entry *entry;

	entry = search_exception_tables(instruction_pointer(regs));
	if (!entry)
		return 0;

	instruction_pointer_set(regs, entry->fixup);
	return 1;
}

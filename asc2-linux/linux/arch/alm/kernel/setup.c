// SPDX-License-Identifier: GPL-2.0
/*
 * What the kernel learns of the machine before anything else runs: the
 * command line and the memory, both from the loader.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/linkage.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/seq_file.h>
#include <asm/machine.h>
#include <asm/pgtable.h>
#include <asm/sections.h>
#include <asm/setup.h>

/* The amount of RAM in bytes, the loader's argument, which head.S has stored. */
unsigned long loader_ram_size;

/* ZERO_PAGE() names this page, so it must be one page of its own. */
unsigned long empty_zero_page[PAGE_SIZE / sizeof(unsigned long)] __page_aligned_bss;
EXPORT_SYMBOL(empty_zero_page);

/* The physical address of the disk's page; alm_disk.c moves sectors through it. */
unsigned long alm_disk_page;

/*
 * RAM starts at the physical address 0 and is one piece. Its first page holds
 * the interrupt vector table and stays the CPU's. The disk reaches only the
 * RAM below RP_DMA_SIZE, so one page there is kept for it. On the Tang Nano
 * 20K that RAM is the RP2040's, which the CPU reaches over the link, slowly,
 * and the rest is the FPGA's SDRAM. So the kernel lies above RP_DMA_SIZE,
 * and the other pages below it go to no one: what the kernel and its
 * programs use comes from the fast RAM. Everything above the kernel is free.
 */
static void __init setup_memory(void)
{
	unsigned long max_zone_pfn[MAX_NR_ZONES] = { 0 };

	memblock_add(0, loader_ram_size);
	memblock_reserve(0, PAGE_SIZE);
	memblock_reserve(__pa(_stext), _end - _stext);

	alm_disk_page = memblock_phys_alloc_range(PAGE_SIZE, PAGE_SIZE, 0,
						  RP_DMA_SIZE);
	if (!alm_disk_page)
		panic("No page below 0x%x for the disk\n", RP_DMA_SIZE);
	memblock_reserve(0, RP_DMA_SIZE);

	min_low_pfn = 0;
	max_low_pfn = PFN_DOWN(loader_ram_size);
	max_pfn = max_low_pfn;

	max_zone_pfn[ZONE_NORMAL] = max_low_pfn;
	free_area_init(max_zone_pfn);
}

void __init setup_arch(char **cmdline_p)
{
	early_console_init();

	/* head.S has copied the loader's command line. */
	*cmdline_p = boot_command_line;

	setup_initial_init_mm(_stext, _etext, _edata, _end);
	parse_early_param();

	pr_info("Almurut II: %lu KB of RAM, kernel at 0x%08lx-0x%08lx\n",
		loader_ram_size >> 10, (unsigned long)_stext,
		(unsigned long)_end);

	setup_memory();
}

static int show_cpuinfo(struct seq_file *m, void *v)
{
	seq_puts(m, "processor\t: 0\n");
	seq_puts(m, "model name\t: Almurut II\n");
	seq_puts(m, "isa\t\t: Alm\n");
	seq_puts(m, "mmu\t\t: off\n");
	return 0;
}

static void *c_start(struct seq_file *m, loff_t *pos)
{
	return *pos < 1 ? (void *)1 : NULL;
}

static void *c_next(struct seq_file *m, void *v, loff_t *pos)
{
	++*pos;
	return NULL;
}

static void c_stop(struct seq_file *m, void *v)
{
}

const struct seq_operations cpuinfo_op = {
	.start	= c_start,
	.next	= c_next,
	.stop	= c_stop,
	.show	= show_cpuinfo,
};

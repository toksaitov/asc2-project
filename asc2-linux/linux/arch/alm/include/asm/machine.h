/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The numbers of the machine that the kernel uses: bits of registers,
 * vectors, ports and addresses. Their home is asc.h of the emulator, which
 * explains each of them, and the names here are the names there.
 */
#ifndef _ASM_ALM_MACHINE_H
#define _ASM_ALM_MACHINE_H

/* CPU */

#define CPU_INST_SIZE	4

#define CPU_FLAG_C	0x01
#define CPU_FLAG_Z	0x02
#define CPU_FLAG_S	0x04
#define CPU_FLAG_O	0x08
#define CPU_FLAG_I	0x10
#define CPU_FLAG_U	0x20

#define CPU_FLAGS_ARITH	(CPU_FLAG_C | CPU_FLAG_Z | CPU_FLAG_S | CPU_FLAG_O)

#define CPU_CTRL_P	0x01
#define CPU_CTRL_S	0x02
#define CPU_CTRL_F	0x04
#define CPU_CTRL_T	0x08
#define CPU_CTRL_C	0x10
#define CPU_CTRL_A	0x20

#define CPU_EXCPTS			8

#define CPU_EXCPT_INVALID_INSTR		0
#define CPU_EXCPT_PRIVILEGED		1
#define CPU_EXCPT_MISALIGNED		2
#define CPU_EXCPT_PAGE_FAULT		3
#define CPU_EXCPT_TLB_MISS		4
#define CPU_EXCPT_BUS_ERROR		5
#define CPU_EXCPT_INT			6

#define CPU_CAUSE_VEC_MASK	0x000000ff
#define CPU_CAUSE_INT_SHIFT	8
#define CPU_CAUSE_P		0x00010000
#define CPU_CAUSE_W		0x00020000
#define CPU_CAUSE_U		0x00040000
#define CPU_CAUSE_F		0x00080000

/* Memory */

#define KERN_BASE	0x80000000

#define IVT_SIZE	0x400
#define IVT_VECTORS	256

/* Devices on the Chip */

#define PIC_CMD_IO_PORT		0x20
#define PIC_DATA_IO_PORT	0x21

#define PIT_IRQ			0
#define PIT_CMD_IO_PORT		0x43
#define PIT_DATA_IO_PORT	0x40

#define KBDC_IRQ		1

/*
 * Devices of the Bridge
 *
 * The addresses of the registers are physical. The kernel reaches a register
 * through its window, at KERN_BASE above the physical address, where user
 * mode gets a bus error and paging changes nothing: RP_REG() gives the
 * address to read and write.
 */

#ifndef __ASSEMBLER__
#define RP_REG(addr)		((void __iomem *)(KERN_BASE + (addr)))
#endif

#define RP_IRQ			2
#define RP_BASE			0x00ff0000
#define RP_SIZE			0x00010000
#define RP_RAM_SIZE_ADDR	0x00ff0008
#define RP_TIME_ADDR		0x00ff000c
#define RP_CON_STAT_ADDR	0x00ff0010
#define RP_CON_DATA_ADDR	0x00ff0014
#define RP_IRQ_STAT_ADDR	0x00ff0018
#define RP_IRQ_ENABLE_ADDR	0x00ff001c
#define RP_DISK_SEC_ADDR	0x00ff0020
#define RP_DISK_BUF_ADDR	0x00ff0024
#define RP_DISK_CMD_ADDR	0x00ff0028
#define RP_DISK_STAT_ADDR	0x00ff002c
#define RP_DISK_SUM_ADDR	0x00ff0080

#define RP_CON_FLAG_INPUT	0x1
#define RP_CON_FLAG_OUTPUT	0x2
#define RP_CON_NO_DATA		0x100

#define RP_IRQ_FLAG_CON		0x1
#define RP_IRQ_FLAG_DISK	0x2
#define RP_IRQ_FLAG_BTN		0x4

#define RP_DISK_SEC_SIZE	0x1000
#define RP_DISK_CMD_READ	1
#define RP_DISK_CMD_WRITE	2
#define RP_DISK_FLAG_BUSY	0x1
#define RP_DISK_FLAG_ERROR	0x2
#define RP_DISK_FLAG_SUM	0x4

/*
 * The RAM from 0 that the disk reaches on every bridge: all of the RP2040's
 * 192 KB, and the first 192 KB of the 8 MB of the Tang Nano 20K. asc.h makes
 * it a build option; the kernel takes the least of the builds.
 */
#define RP_DMA_SIZE		0x00030000

#ifndef __ASSEMBLER__
/* The physical address of the disk's page below RP_DMA_SIZE, from setup.c. */
extern unsigned long alm_disk_page;
#endif

#endif /* _ASM_ALM_MACHINE_H */

// SPDX-License-Identifier: GPL-2.0
/*
 * The disk of the bridge of ASC2, the microcontroller beside the Almurut II
 * SoC, as the block device almda.
 *
 * The disk is a row of sectors of 4 KB. The bridge copies a whole sector
 * between the disk and RAM by itself: the driver writes the number of the
 * sector, the physical address of a buffer of one sector and the command
 * into three registers. The status register tells when the command has
 * ended and whether the disk has refused it. The end also requests an
 * interrupt on the line of the bridge, which the console shares, until the
 * driver writes the bit of the disk to the interrupt status register. One
 * command runs at a time.
 *
 * A sector is as large as a page, and the limits that the driver gives the
 * kernel make every piece of a request a whole page. So the bridge copies
 * between the disk and the pages of the request, and no byte of a sector
 * passes through the CPU, as long as the page lies below RP_DMA_SIZE. The
 * bridge of the Tang Nano 20K reaches only that much of its 8 MB, so a
 * sector whose page lies above goes through the page that setup.c keeps
 * below it: the CPU copies a sector to be written there before the command,
 * and a sector read out of it after. The kernel hands the driver one request
 * at a time. `alm_disk_queue_rq` starts the command for its first sector, and
 * the handler of the interrupt starts the command for each next one and
 * ends the request after the last.
 *
 * Each sector is checked from end to end by its sum, the sum of its words,
 * since the CPU reads the buffer over the bus. Before a write the driver
 * gives the bridge the sum of the request's page, and the bridge writes
 * the sector only if its RAM has that sum. After a read the driver gives
 * it the sum of the request's page, and the bridge compares it with the
 * sum of the sector. The sums are of the request's page and not of the
 * low page, so they cover the CPU's copy as well: a word that the copy
 * reads wrong makes the sums differ. A command whose sums differ is run
 * again, the copy with it, ALM_DISK_TRIES times in all, and then fails.
 *
 * The bridge has no register with the size of the disk, but it refuses a
 * sector that the disk does not have. The driver finds the size by trying,
 * as rach2 does.
 */

#include <linux/align.h>
#include <linux/blk-mq.h>
#include <linux/blkdev.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irqdomain.h>
#include <linux/irqflags.h>
#include <linux/log2.h>
#include <linux/printk.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <asm/machine.h>
#include <asm/processor.h>

#define ALM_DISK_NAME		"almda"
#define ALM_DISK_MINORS		16	/* the disk and 15 partitions */

/*
 * The kernel counts a disk in units of 512 bytes, whatever its sectors are:
 * a count of sectors shifted by this many bits is a count of those units.
 */
#define ALM_DISK_UNIT_SHIFT	(ilog2(RP_DISK_SEC_SIZE) - SECTOR_SHIFT)

/* Sectors of the largest disk that the driver looks for: 1 GB. */
#define ALM_DISK_MAX_SECTORS	0x40000

/* Times that a command is run while the sums of its sector differ. */
#define ALM_DISK_TRIES		3

static struct blk_mq_tag_set alm_disk_tag_set;

/* The lock keeps the handler of the interrupt out while a request starts. */
static DEFINE_SPINLOCK(alm_disk_lock);
static struct request *alm_disk_rq;	/* the request that runs, if any */
static void *alm_disk_low;		/* the page below RP_DMA_SIZE */
static void *alm_disk_buf;		/* the page of the last command's sector */
static unsigned int alm_disk_tries;	/* times that it has been started */

/* Returns the sum of the words of a sector at `buf`, modulo 2^32. */
static u32 alm_disk_sum(const void *buf)
{
	const u32 *words = buf;
	u32 sum = 0;
	unsigned int i;

	for (i = 0; i < RP_DISK_SEC_SIZE / sizeof(u32); i++)
		sum += words[i];

	return sum;
}

/* Tells if the bridge reaches the sector at `buf` in RAM by itself. */
static bool alm_disk_reaches(void *buf)
{
	return virt_to_phys(buf) + RP_DISK_SEC_SIZE <= RP_DMA_SIZE;
}

/*
 * Starts a command for the sector of the page at `buf`. A page that the
 * bridge does not reach goes through the low page, and a sector to be
 * written is copied there first. The sum of a write is of `buf` itself.
 */
static void alm_disk_start(u32 command, u32 sector, void *buf)
{
	void *dma = buf;

	alm_disk_buf = buf;
	if (!alm_disk_reaches(buf)) {
		dma = alm_disk_low;
		if (command == RP_DISK_CMD_WRITE)
			memcpy(alm_disk_low, buf, RP_DISK_SEC_SIZE);
	}

	writel(sector, RP_REG(RP_DISK_SEC_ADDR));
	writel(virt_to_phys(dma), RP_REG(RP_DISK_BUF_ADDR));
	if (command == RP_DISK_CMD_WRITE)
		writel(alm_disk_sum(buf), RP_REG(RP_DISK_SUM_ADDR));
	writel(command, RP_REG(RP_DISK_CMD_ADDR));
}

/*
 * Returns the status of the command that has ended. A read that has ended
 * without an error copies a sector read through the low page to its own
 * page and gives the bridge the sum of that page, and the bridge sets
 * RP_DISK_FLAG_SUM if the sector had another sum.
 */
static u32 alm_disk_end_stat(bool read)
{
	u32 stat = readl(RP_REG(RP_DISK_STAT_ADDR));

	if (read && !(stat & RP_DISK_FLAG_ERROR)) {
		if (!alm_disk_reaches(alm_disk_buf))
			memcpy(alm_disk_buf, alm_disk_low, RP_DISK_SEC_SIZE);
		writel(alm_disk_sum(alm_disk_buf), RP_REG(RP_DISK_SUM_ADDR));
		stat = readl(RP_REG(RP_DISK_STAT_ADDR));
	}

	return stat;
}

/* Requests */

/*
 * Starts the command for the first sector that is left of a request: the
 * kernel moves the start of a request on as its sectors are done.
 */
static void alm_disk_start_rq(struct request *rq)
{
	u32 command = RP_DISK_CMD_READ;

	if (rq_data_dir(rq) == WRITE)
		command = RP_DISK_CMD_WRITE;

	alm_disk_start(command, blk_rq_pos(rq) >> ALM_DISK_UNIT_SHIFT,
		       bio_data(rq->bio));
}

static blk_status_t alm_disk_queue_rq(struct blk_mq_hw_ctx *hctx,
				      const struct blk_mq_queue_data *bd)
{
	struct request *rq = bd->rq;
	struct req_iterator iter;
	struct bio_vec bvec;

	if (req_op(rq) != REQ_OP_READ && req_op(rq) != REQ_OP_WRITE)
		return BLK_STS_NOTSUPP;

	/* The bridge copies whole sectors and nothing less. */
	rq_for_each_segment(bvec, rq, iter) {
		if (!IS_ALIGNED(bvec.bv_offset | bvec.bv_len, RP_DISK_SEC_SIZE))
			return BLK_STS_IOERR;
	}

	spin_lock_irq(&alm_disk_lock);
	blk_mq_start_request(rq);
	alm_disk_rq = rq;
	alm_disk_tries = 1;
	alm_disk_start_rq(rq);
	spin_unlock_irq(&alm_disk_lock);

	return BLK_STS_OK;
}

static const struct blk_mq_ops alm_disk_mq_ops = {
	.queue_rq	= alm_disk_queue_rq,
};

/*
 * The end of a command. The line is shared: when the bit of the disk is
 * clear, the request was the console's.
 */
static irqreturn_t alm_disk_interrupt(int irq, void *dev_id)
{
	struct request *rq;
	bool failed, more;
	u32 stat;

	if (!(readl(RP_REG(RP_IRQ_STAT_ADDR)) & RP_IRQ_FLAG_DISK))
		return IRQ_NONE;

	spin_lock(&alm_disk_lock);

	/* The disk requests the interrupt until it is told that it was seen. */
	writel(RP_IRQ_FLAG_DISK, RP_REG(RP_IRQ_STAT_ADDR));
	rq = alm_disk_rq;
	stat = alm_disk_end_stat(rq && rq_data_dir(rq) == READ);

	/* A sector whose sums differ is read or written again. */
	if (rq && (stat & RP_DISK_FLAG_SUM) && alm_disk_tries < ALM_DISK_TRIES) {
		alm_disk_tries++;
		alm_disk_start_rq(rq);
		spin_unlock(&alm_disk_lock);
		return IRQ_HANDLED;
	}
	failed = stat & (RP_DISK_FLAG_ERROR | RP_DISK_FLAG_SUM);

	/* A sector is done; `blk_update_request` tells if more are left. */
	more = rq && !failed &&
	       blk_update_request(rq, BLK_STS_OK, RP_DISK_SEC_SIZE);
	if (more) {
		alm_disk_tries = 1;
		alm_disk_start_rq(rq);
	} else {
		alm_disk_rq = NULL;
	}

	spin_unlock(&alm_disk_lock);

	if (rq && !more) {
		if (failed)
			blk_mq_end_request(rq, BLK_STS_IOERR);
		else
			__blk_mq_end_request(rq, BLK_STS_OK);
	}

	return IRQ_HANDLED;
}

static const struct block_device_operations alm_disk_fops = {
	.owner	= THIS_MODULE,
};

/* The Start */

/*
 * Tells if the disk has a sector, by a read of it into the low page. Waits
 * for the end of the command in a loop: the disk may not interrupt yet.
 */
static bool __init alm_disk_has_sector(u32 sector)
{
	alm_disk_start(RP_DISK_CMD_READ, sector, alm_disk_low);
	while (readl(RP_REG(RP_DISK_STAT_ADDR)) & RP_DISK_FLAG_BUSY)
		cpu_relax();
	writel(RP_IRQ_FLAG_DISK, RP_REG(RP_IRQ_STAT_ADDR));

	return !(alm_disk_end_stat(true) & RP_DISK_FLAG_ERROR);
}

/*
 * Returns the number of sectors of the disk, 0 without a disk. The numbers
 * 1, 2, 4 and so on are tried until the disk refuses one. The size is then
 * between the last two of them, and each further try halves that range.
 */
static u32 __init alm_disk_count_sectors(void)
{
	u32 last = 0;	/* a sector that the disk has */
	u32 first = 1;	/* a sector that the disk does not have, after the first loop */

	if (!alm_disk_has_sector(0))
		return 0;

	while (first < ALM_DISK_MAX_SECTORS && alm_disk_has_sector(first)) {
		last = first;
		first *= 2;
	}
	while (first - last > 1) {
		u32 middle = last + (first - last) / 2;

		if (alm_disk_has_sector(middle))
			last = middle;
		else
			first = middle;
	}

	return first;
}

/*
 * Allows the disk to interrupt. The driver of the console keeps its own bit
 * in the same register, so nothing may come between the read and the write.
 */
static void __init alm_disk_allow_irq(void)
{
	void __iomem *enable = RP_REG(RP_IRQ_ENABLE_ADDR);
	unsigned long flags;

	local_irq_save(flags);
	writel(readl(enable) | RP_IRQ_FLAG_DISK, enable);
	local_irq_restore(flags);
}

static int __init alm_disk_init(void)
{
	struct queue_limits lim = {
		.logical_block_size	= RP_DISK_SEC_SIZE,
		.physical_block_size	= RP_DISK_SEC_SIZE,
		.dma_alignment		= RP_DISK_SEC_SIZE - 1,
	};
	struct gendisk *disk;
	unsigned int irq;
	u32 sectors;
	int major;
	int ret;

	alm_disk_low = phys_to_virt(alm_disk_page);
	sectors = alm_disk_count_sectors();
	if (!sectors)
		return -ENODEV;

	irq = irq_create_mapping(NULL, RP_IRQ);
	if (!irq)
		return -ENXIO;

	major = register_blkdev(0, ALM_DISK_NAME);
	if (major < 0)
		return major;

	ret = blk_mq_alloc_sq_tag_set(&alm_disk_tag_set, &alm_disk_mq_ops, 1, 0);
	if (ret)
		goto unregister;

	disk = blk_mq_alloc_disk(&alm_disk_tag_set, &lim, NULL);
	if (IS_ERR(disk)) {
		ret = PTR_ERR(disk);
		goto free_tag_set;
	}

	disk->major = major;
	disk->first_minor = 0;
	disk->minors = ALM_DISK_MINORS;
	disk->fops = &alm_disk_fops;
	strscpy(disk->disk_name, ALM_DISK_NAME);
	set_capacity(disk, (sector_t)sectors << ALM_DISK_UNIT_SHIFT);

	ret = request_irq(irq, alm_disk_interrupt, IRQF_SHARED, "alm-disk",
			  disk);
	if (ret)
		goto put_disk;
	alm_disk_allow_irq();

	/* The kernel reads the disk here, to look for partitions. */
	ret = add_disk(disk);
	if (ret)
		goto free_irq;

	pr_info("%s: %u sectors of %u bytes\n", ALM_DISK_NAME, sectors,
		RP_DISK_SEC_SIZE);

	return 0;

free_irq:
	free_irq(irq, disk);
put_disk:
	put_disk(disk);
free_tag_set:
	blk_mq_free_tag_set(&alm_disk_tag_set);
unregister:
	unregister_blkdev(major, ALM_DISK_NAME);

	return ret;
}
device_initcall(alm_disk_init);

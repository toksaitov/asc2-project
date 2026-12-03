/*
    The test of the four drivers of `linux/drivers` before a compiler for the
    kernel exists: calls each driver as the kernel does, through the stand-in
    of kernel.c, and checks what the devices of the emulator and the kernel's
    side then show. The runner types the line of `test/drivers/session.in` on
    the console and gives a disk of 13 sectors of zeros.
*/

#include <kernel.h>

#include <asm/machine.h>

#define DISK_SECTORS 13
#define SECTOR_WORDS 1024

// A period of the timer on the clock of the bridge, which the emulator moves by 8 microseconds an instruction
#define TICK_US (0x8000 * 8)

// The interrupt controller's mask with the lines of the timer and of the bridge open
#define MASK_TIMER        0xfe
#define MASK_TIMER_BRIDGE 0xfa

/* The Drivers' Functions That the Kernel Calls When It Starts */

void alm_pic_init(void);
void alm_pit_init(void);
int standin_console_alm_console_init(void);
int standin_device_alm_tty_init(void);
int standin_device_alm_disk_init(void);

/* Helpers */

static int failures;

static void check(const char *name, bool is_right)
{
    standin_printf("%s%s\n", is_right ? "ok      " : "FAILED  ", name);
    if (!is_right) {
        ++failures;
    }
}

static bool is_same_text(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }

    return *a == *b;
}

static u32 bridge(unsigned long addr)
{
    return readl(RP_REG(addr));
}

/* Requests to the Disk */

static u32 written[2][SECTOR_WORDS];
static u32 read_back[2][SECTOR_WORDS];

/* A request for `count` whole sectors from the sector `sector` on, each a piece of its own. */
static void make_request(struct request *rq, int op, unsigned int sector, unsigned int count, u32 (*data)[SECTOR_WORDS])
{
    rq->op = op;
    rq->pos = (sector_t) sector << 3;
    rq->segments = count;
    rq->current_segment = 0;
    for (unsigned int i = 0; i < count; ++i) {
        rq->vecs[i].addr = data[i];
        rq->vecs[i].bv_len = RP_DISK_SEC_SIZE;
        rq->vecs[i].bv_offset = 0;
    }
    rq->first_bio.data = data[0];
    rq->bio = &rq->first_bio;
    rq->started = false;
    rq->ended = false;
    rq->status = BLK_STS_OK;
}

/* Gives the request to the driver and waits until the driver ends it. */
static blk_status_t run_request(struct request *rq)
{
    struct blk_mq_queue_data bd = { rq };
    blk_status_t status = standin_tag_set->ops->queue_rq(NULL, &bd);

    if (status != BLK_STS_OK) {
        return status;
    }
    while (!rq->ended) {
        standin_wait();
    }

    return rq->status;
}

/* The Checks */

static void check_pic(void)
{
    // A loader may leave the devices of the bridge allowed to interrupt
    writel(RP_IRQ_FLAG_CON | RP_IRQ_FLAG_DISK, RP_REG(RP_IRQ_ENABLE_ADDR));

    alm_pic_init();
    check("pic: every line is masked", inb(PIC_DATA_IO_PORT) == 0xff);
    check("pic: no device of the bridge may interrupt", bridge(RP_IRQ_ENABLE_ADDR) == 0);
    check("pic: the kernel has a handler and a domain", standin_handle_irq != NULL && standin_default_domain != NULL);
}

static void check_pit(void)
{
    alm_pit_init();
    check("pit: the line of the timer is open, and no other", inb(PIC_DATA_IO_PORT) == MASK_TIMER);
    check("pit: the line of the timer keeps a request until the CPU takes it",
          standin_line(PIT_IRQ)->flow == handle_edge_irq && !(standin_line(PIT_IRQ)->status & IRQ_LEVEL));
    check("pit: the device ticks by itself",
          standin_tick_device != NULL && standin_tick_device->features == CLOCK_EVT_FEAT_PERIODIC);

    // The first tick comes a period after the driver's last byte, and the second a period after the first: the third and the fourth are measured
    while (standin_ticks < STANDIN_TICKS) {
        standin_wait();
    }
    check("pit: the third tick comes 0x8000 instructions after the second",
          standin_tick_times[2] - standin_tick_times[1] == TICK_US);
    check("pit: the fourth tick comes 0x8000 instructions after the third",
          standin_tick_times[3] - standin_tick_times[2] == TICK_US);
    check("pit: the driver's handler took every tick", standin_line(PIT_IRQ)->unclaimed == 0);
}

static void check_console(void)
{
    standin_console_alm_console_init();
    check("console: registers as ttyS", standin_console != NULL && is_same_text(standin_console->name, "ttyS"));

    // The line must be on the console with a carriage return, which the driver adds
    standin_console->write(standin_console, "a line of the kernel\n", 21);
}

static void check_tty(struct tty_struct *tty)
{
    struct tty_driver *driver = &standin_tty_driver;
    int index = -1;

    check("tty: the driver registers", standin_device_alm_tty_init() == 0 && driver->registered);
    check("tty: the terminal is ttyS0, the device 4, 64",
          is_same_text(driver->name, "ttyS") && driver->major == 4 && driver->minor_start == 64);
    check("tty: the console names the terminal as its own",
          standin_console->device(standin_console, &index) == driver && index == 0);
    check("tty: closed, the console may not interrupt", bridge(RP_IRQ_ENABLE_ADDR) == 0);

    tty->port = driver->ports[0];
    check("tty: opens", driver->ops->open(tty, NULL) == 0);
    check("tty: open, the console may interrupt", bridge(RP_IRQ_ENABLE_ADDR) == RP_IRQ_FLAG_CON);
    check("tty: open, the line of the bridge is open", inb(PIC_DATA_IO_PORT) == MASK_TIMER_BRIDGE);
    check("tty: the line of the bridge is a level, which a device holds until it is served",
          standin_line(RP_IRQ)->flow == handle_level_irq && (standin_line(RP_IRQ)->status & IRQ_LEVEL));

    while (standin_typed_count == 0 || standin_typed[standin_typed_count - 1] != '\n') {
        standin_wait();
    }
    standin_typed[standin_typed_count] = '\0';
    check("tty: the typed line arrives", is_same_text(standin_typed, "hello, kernel\n") && standin_pushes > 0);
    check("tty: no typed byte is left in the bridge", !(bridge(RP_CON_STAT_ADDR) & RP_CON_FLAG_INPUT));

    // The line must be on the console as it is written, with its one carriage return
    check("tty: writes", driver->ops->write(tty, (const u8 *) "a line of a program\r\n", 21) == 21);
    check("tty: has room for more", driver->ops->write_room(tty) > 0);
}

/* The terminal is open here, so the line of the bridge has two handlers: the console's first, then the disk's. */
static void check_disk(void)
{
    struct irq_desc *line = standin_line(RP_IRQ);
    unsigned int console_none = line->actions[0].none;
    u32 (*high)[SECTOR_WORDS] = phys_to_virt(RP_DMA_SIZE);
    u32 *low = phys_to_virt(alm_disk_page);
    struct request rq;
    bool is_same = true;

    check("disk: the driver finds the disk", standin_device_alm_disk_init() == 0 && standin_disk.added);
    check("disk: has 13 sectors", standin_disk.capacity == DISK_SECTORS * (RP_DISK_SEC_SIZE >> SECTOR_SHIFT));
    check("disk: is almda, with blocks of a sector and one request at a time",
          is_same_text(standin_disk.disk_name, "almda") && standin_disk.limits.logical_block_size == RP_DISK_SEC_SIZE &&
          standin_disk.limits.physical_block_size == RP_DISK_SEC_SIZE &&
          standin_disk.limits.dma_alignment == RP_DISK_SEC_SIZE - 1 && standin_tag_set->queue_depth == 1);
    check("disk: both devices of the bridge may interrupt",
          bridge(RP_IRQ_ENABLE_ADDR) == (RP_IRQ_FLAG_CON | RP_IRQ_FLAG_DISK));
    check("disk: the search for the size leaves no request", !(bridge(RP_IRQ_STAT_ADDR) & RP_IRQ_FLAG_DISK));

    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        written[0][i] = 0xa5c20000 + i;
        written[1][i] = 0x5a3d0000 + i;
    }
    make_request(&rq, REQ_OP_WRITE, 5, 2, written);
    check("disk: writes two sectors", run_request(&rq) == BLK_STS_OK && rq.started);
    check("disk: moves the request to its end", rq.pos == 7 << 3 && rq.current_segment == 2);
    make_request(&rq, REQ_OP_READ, 5, 2, read_back);
    check("disk: reads two sectors", run_request(&rq) == BLK_STS_OK);
    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        is_same = is_same && read_back[0][i] == written[0][i] && read_back[1][i] == written[1][i];
    }
    check("disk: gives back what was written", is_same);

    make_request(&rq, REQ_OP_READ, DISK_SECTORS - 1, 2, read_back);
    check("disk: fails a read past the end", run_request(&rq) == BLK_STS_IOERR);
    make_request(&rq, REQ_OP_READ, DISK_SECTORS - 1, 1, read_back);
    check("disk: reads the last sector after a failure", run_request(&rq) == BLK_STS_OK);
    make_request(&rq, REQ_OP_READ, 0, 1, read_back);
    rq.vecs[0].bv_len = 512;
    check("disk: refuses a piece of a sector", run_request(&rq) == BLK_STS_IOERR && !rq.started);
    make_request(&rq, REQ_OP_FLUSH, 0, 1, read_back);
    check("disk: refuses an operation that is no read or write", run_request(&rq) == BLK_STS_NOTSUPP && !rq.started);

    // The requests above were 7 commands to the disk: 2, 2, 2 and 1
    check("line 2: a handler took every request", line->unclaimed == 0);
    check("line 2: the console's handler left the disk's requests", line->actions[0].none - console_none == 7);
    check("line 2: the disk's handler took them", line->actions[1].handled == 7 && line->actions[1].none == 0);

    /* The bridge of the Tang Nano 20K reaches no page from RP_DMA_SIZE on, so
       a sector there goes through the disk's page, which then holds the last
       sector moved. The page at RP_DMA_SIZE lies past the top of the stack. */
    memcpy(high, written, sizeof(written));
    make_request(&rq, REQ_OP_WRITE, 8, 2, high);
    check("disk: writes two sectors from above RP_DMA_SIZE through its page",
          run_request(&rq) == BLK_STS_OK && low[7] == 0x5a3d0007);
    make_request(&rq, REQ_OP_READ, 8, 2, read_back);
    is_same = run_request(&rq) == BLK_STS_OK;
    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        is_same = is_same && read_back[0][i] == written[0][i] && read_back[1][i] == written[1][i];
        high[0][i] = 0;
    }
    check("disk: gives back what was written from above RP_DMA_SIZE", is_same);
    make_request(&rq, REQ_OP_READ, 8, 1, high);
    is_same = run_request(&rq) == BLK_STS_OK && low[7] == 0xa5c20007;
    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        is_same = is_same && high[0][i] == written[0][i];
    }
    check("disk: reads a sector to above RP_DMA_SIZE through its page", is_same);

    /* The sums are of the request's page, so a copy through the disk's page
       that goes wrong makes them differ, and the command runs again with
       its copy. The page at RP_DMA_SIZE holds the first sector written. */
    standin_flip_copy = 1;
    make_request(&rq, REQ_OP_WRITE, 10, 1, high);
    is_same = run_request(&rq) == BLK_STS_OK && standin_flip_copy == 0;
    make_request(&rq, REQ_OP_READ, 10, 1, read_back);
    is_same = is_same && run_request(&rq) == BLK_STS_OK;
    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        is_same = is_same && read_back[0][i] == written[0][i];
        high[0][i] = 0;
    }
    check("disk: writes from above RP_DMA_SIZE again when the copy into its page goes wrong", is_same);
    standin_flip_copy = 1;
    make_request(&rq, REQ_OP_READ, 10, 1, high);
    is_same = run_request(&rq) == BLK_STS_OK && standin_flip_copy == 0;
    for (unsigned int i = 0; i < SECTOR_WORDS; ++i) {
        is_same = is_same && high[0][i] == written[0][i];
    }
    check("disk: reads to above RP_DMA_SIZE again when the copy out of its page goes wrong", is_same);
}

static void check_close(struct tty_struct *tty)
{
    struct request rq;

    standin_tty_driver.ops->close(tty, NULL);
    check("tty: closed, only the disk may interrupt", bridge(RP_IRQ_ENABLE_ADDR) == RP_IRQ_FLAG_DISK);
    check("tty: closed, the line of the bridge stays open for the disk", inb(PIC_DATA_IO_PORT) == MASK_TIMER_BRIDGE);
    make_request(&rq, REQ_OP_READ, 5, 1, read_back);
    check("disk: reads with the terminal closed", run_request(&rq) == BLK_STS_OK && read_back[0][7] == 0xa5c20007);
}

int main(void)
{
    struct tty_struct tty;

    check_pic();
    check_pit();
    check_console();
    check_tty(&tty);
    check_disk();
    check_close(&tty);
    check("no interrupt came on a line that no driver asked for", standin_unmapped == 0);

    return failures;
}

/*
    The kernel's side of the interfaces that the four drivers of
    `linux/drivers` use, for the test of the drivers before a compiler for
    the kernel exists.

    The build of the test makes every header that a driver names a line that
    includes this file, all but the port's `asm/machine.h`. So TinyCC builds
    the drivers as they are. A structure here has the fields of the kernel's
    that a driver or a check uses, and the fields of the stand-in's own. The
    functions are in kernel.c, and the instructions that C cannot write in
    boot.s.
*/

#ifndef STANDIN_KERNEL_H
#define STANDIN_KERNEL_H

#include <stdbool.h>
#include <stddef.h>

/* Types and Small Things */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef u64 sector_t;
typedef u32 phys_addr_t;
typedef unsigned long irq_hw_number_t;

#define __init
#define __iomem

#define BIT(n) (1UL << (n))
#define IS_ALIGNED(x, a) (((x) & ((a) - 1)) == 0)

// The one number that a driver takes the logarithm of
#define ilog2(n) ((n) == 0x1000 ? 12 : -1)

#define ENXIO  6
#define ENODEV 19

#define IS_ERR(p)  ((unsigned long) (p) >= (unsigned long) -4095)
#define PTR_ERR(p) ((long) (p))

#define THIS_MODULE  NULL
#define SECTOR_SHIFT 9

void standin_printf(const char *fmt, ...);
void standin_panic(const char *text);
void standin_copy_name(char *dst, const char *src, unsigned int size);
void *memcpy(void *dst, const void *src, size_t size);

#define pr_info(...)      standin_printf(__VA_ARGS__)
#define panic(text)       standin_panic(text)
#define strscpy(dst, src) standin_copy_name(dst, src, sizeof(dst))

/* The kernel calls such a function by itself when it starts; the checks call
   it by the name made here. */
#define standin_initcall(kind, fn) int standin_##kind##_##fn(void) { return fn(); }
#define device_initcall(fn)        standin_initcall(device, fn)
#define console_initcall(fn)       standin_initcall(console, fn)

/* The Machine */

u8 inb(unsigned long port);
void outb(u8 value, unsigned long port);

#define readl(addr)         (*(volatile u32 *) (addr))
#define writel(value, addr) (*(volatile u32 *) (addr) = (value))

/* The test runs in the kernel's window, at 0x80000000 above the physical
   addresses. */
#define virt_to_phys(addr) ((phys_addr_t) (addr) - 0x80000000)
#define phys_to_virt(addr) ((void *) ((addr) + 0x80000000))

unsigned long standin_irq_save(void);
void standin_irq_restore(unsigned long flags);
void standin_cli(void);
void standin_sti(void);
void standin_wait(void); // allows interrupts and halts until the next one

#define cpu_relax()              ((void) 0)
#define local_irq_save(flags)    ((flags) = standin_irq_save())
#define local_irq_restore(flags) standin_irq_restore(flags)

/* One CPU: a lock is interrupts off, and in a handler they are off. */
typedef struct
{
    int unused;
} spinlock_t;

#define DEFINE_SPINLOCK(name) spinlock_t name
#define spin_lock(lock)       ((void) (lock))
#define spin_unlock(lock)     ((void) (lock))
#define spin_lock_irq(lock)   standin_cli()
#define spin_unlock_irq(lock) standin_sti()

/* Interrupts */

typedef int irqreturn_t;

#define IRQ_NONE    0
#define IRQ_HANDLED 1

#define IRQF_SHARED 0x80
#define IRQF_TIMER  0x200
#define IRQ_LEVEL   0x100

#define STANDIN_IRQS     8
#define STANDIN_HANDLERS 2 // on one line

struct irq_data
{
    irq_hw_number_t hwirq;
};

#define irqd_to_hwirq(data) ((data)->hwirq)

struct irq_chip
{
    const char *name;
    void (*irq_mask)(struct irq_data *data);
    void (*irq_unmask)(struct irq_data *data);
    void (*irq_ack)(struct irq_data *data);
};

struct irq_desc;
struct irq_domain;
struct fwnode_handle;

typedef void (*irq_flow_handler_t)(struct irq_desc *desc);
typedef irqreturn_t (*irq_handler_t)(int irq, void *dev_id);

struct irq_action
{
    irq_handler_t handler;
    void *dev_id;
    unsigned int handled; // requests that the handler has taken as its own
    unsigned int none;    // requests that it has left to the other handler
};

struct irq_desc
{
    struct irq_chip *chip;
    irq_flow_handler_t flow;
    struct irq_data data;
    unsigned long status;
    struct irq_action actions[STANDIN_HANDLERS];
    unsigned int count;     // times the CPU took the line
    unsigned int unclaimed; // times no handler took the request
};

struct irq_domain_ops
{
    int (*map)(struct irq_domain *domain, unsigned int irq, irq_hw_number_t hwirq);
};

struct irq_domain
{
    const struct irq_domain_ops *ops;
    unsigned int size;
    unsigned int irqs[STANDIN_IRQS]; // the kernel's number of each line, 0 for none
};

/* Of the trap frame the test has the cause register only. */
struct pt_regs
{
    unsigned long cause;
};

#define regs_vector(regs) ((regs)->cause & 0xff)

struct irq_domain *irq_domain_create_linear(struct fwnode_handle *fwnode, unsigned int size,
                                            const struct irq_domain_ops *ops, void *host_data);
void irq_set_default_domain(struct irq_domain *domain);
unsigned int irq_create_mapping(struct irq_domain *domain, irq_hw_number_t hwirq);
void irq_set_chip_and_handler(unsigned int irq, struct irq_chip *chip, irq_flow_handler_t handler);
void irq_set_status_flags(unsigned int irq, unsigned long flags);
void handle_level_irq(struct irq_desc *desc);
void handle_edge_irq(struct irq_desc *desc);
int set_handle_irq(void (*handler)(struct pt_regs *regs));
int generic_handle_domain_irq(struct irq_domain *domain, unsigned int hwirq);
int request_irq(unsigned int irq, irq_handler_t handler, unsigned long flags, const char *name, void *dev_id);
void free_irq(unsigned int irq, void *dev_id);

/* The Tick */

struct cpumask;

#define cpumask_of(cpu) ((const struct cpumask *) NULL)

#define CLOCK_EVT_FEAT_PERIODIC 1

struct clock_event_device
{
    const char *name;
    unsigned int features;
    int rating;
    int irq;
    const struct cpumask *cpumask;
    void (*event_handler)(struct clock_event_device *evt);
    int (*set_state_periodic)(struct clock_event_device *evt);
};

void clockevents_register_device(struct clock_event_device *evt);

/* The Console and the Terminal */

struct tty_driver;
struct tty_struct;
struct tty_port;
struct file;

#define CON_PRINTBUFFER 1

struct console
{
    char name[16];
    void (*write)(struct console *con, const char *s, unsigned int count);
    struct tty_driver *(*device)(struct console *con, int *index);
    short flags;
    short index;
};

void register_console(struct console *con);

struct ktermios
{
    unsigned int c_cflag;
};

extern struct ktermios tty_std_termios;

#define B9600  0x0d
#define CS8    0x30
#define CREAD  0x80
#define HUPCL  0x400
#define CLOCAL 0x800

#define TTY_MAJOR              4
#define TTY_DRIVER_REAL_RAW    4
#define TTY_DRIVER_TYPE_SERIAL 3
#define SERIAL_TYPE_NORMAL     1
#define TTY_NORMAL             0

struct tty_port_operations
{
    int (*activate)(struct tty_port *port, struct tty_struct *tty);
    void (*shutdown)(struct tty_port *port);
};

struct tty_port
{
    const struct tty_port_operations *ops;
    int count; // times the terminal is open
};

struct tty_struct
{
    struct tty_port *port;
};

struct tty_operations
{
    int (*open)(struct tty_struct *tty, struct file *filp);
    void (*close)(struct tty_struct *tty, struct file *filp);
    void (*hangup)(struct tty_struct *tty);
    ssize_t (*write)(struct tty_struct *tty, const u8 *buf, size_t count);
    unsigned int (*write_room)(struct tty_struct *tty);
};

struct tty_driver
{
    const char *driver_name;
    const char *name;
    int major;
    int minor_start;
    int type;
    int subtype;
    struct ktermios init_termios;
    const struct tty_operations *ops;
    struct tty_port *ports[1];
    bool registered;
};

struct tty_driver *tty_alloc_driver(unsigned int lines, unsigned long flags);
void tty_set_operations(struct tty_driver *driver, const struct tty_operations *ops);
int tty_register_driver(struct tty_driver *driver);
void tty_driver_kref_put(struct tty_driver *driver);
void tty_port_init(struct tty_port *port);
void tty_port_destroy(struct tty_port *port);
void tty_port_link_device(struct tty_port *port, struct tty_driver *driver, unsigned int index);
int tty_port_open(struct tty_port *port, struct tty_struct *tty, struct file *filp);
void tty_port_close(struct tty_port *port, struct tty_struct *tty, struct file *filp);
void tty_port_hangup(struct tty_port *port);
size_t tty_insert_flip_char(struct tty_port *port, u8 ch, u8 flag);
void tty_flip_buffer_push(struct tty_port *port);

/* Block Devices */

typedef u8 blk_status_t;

#define BLK_STS_OK      0
#define BLK_STS_NOTSUPP 1
#define BLK_STS_IOERR   10

#define REQ_OP_READ  0
#define REQ_OP_WRITE 1
#define REQ_OP_FLUSH 2
#define READ         0
#define WRITE        1

#define STANDIN_SEGMENTS 2 // pieces of the largest request of the checks

/* A piece of a request. The kernel names its page; the test, its address. */
struct bio_vec
{
    void *addr;
    unsigned int bv_len;
    unsigned int bv_offset;
};

/* Of the kernel's `struct bio` the test has what `bio_data` gives: the
   address of the first piece that is left. */
struct bio
{
    void *data;
};

struct request
{
    int op;
    sector_t pos; // the first unit of 512 bytes that is left
    unsigned int segments;
    unsigned int current_segment;
    struct bio_vec vecs[STANDIN_SEGMENTS];
    struct bio first_bio;
    struct bio *bio;
    bool started;
    bool ended;
    blk_status_t status;
};

struct req_iterator
{
    unsigned int index;
};

#define req_op(rq)      ((rq)->op)
#define rq_data_dir(rq) ((rq)->op == REQ_OP_WRITE)
#define blk_rq_pos(rq)  ((rq)->pos)
#define bio_data(bio)   ((bio)->data)
#define rq_for_each_segment(bvec, rq, iter) \
    for ((iter).index = 0; (iter).index < (rq)->segments && ((bvec) = (rq)->vecs[(iter).index], true); ++(iter).index)

struct blk_mq_hw_ctx;

struct blk_mq_queue_data
{
    struct request *rq;
};

struct blk_mq_ops
{
    blk_status_t (*queue_rq)(struct blk_mq_hw_ctx *hctx, const struct blk_mq_queue_data *bd);
};

struct blk_mq_tag_set
{
    const struct blk_mq_ops *ops;
    unsigned int queue_depth;
};

struct queue_limits
{
    unsigned int logical_block_size;
    unsigned int physical_block_size;
    unsigned int dma_alignment;
};

struct block_device_operations
{
    void *owner;
};

struct gendisk
{
    int major;
    int first_minor;
    int minors;
    const struct block_device_operations *fops;
    char disk_name[32];
    sector_t capacity; // in units of 512 bytes
    struct queue_limits limits;
    bool added;
};

void blk_mq_start_request(struct request *rq);
bool blk_update_request(struct request *rq, blk_status_t error, unsigned int bytes);
void __blk_mq_end_request(struct request *rq, blk_status_t error);
void blk_mq_end_request(struct request *rq, blk_status_t error);
int blk_mq_alloc_sq_tag_set(struct blk_mq_tag_set *set, const struct blk_mq_ops *ops, unsigned int queue_depth,
                            unsigned int set_flags);
void blk_mq_free_tag_set(struct blk_mq_tag_set *set);
struct gendisk *blk_mq_alloc_disk(struct blk_mq_tag_set *set, struct queue_limits *lim, void *queuedata);
void set_capacity(struct gendisk *disk, sector_t size);
int add_disk(struct gendisk *disk);
void put_disk(struct gendisk *disk);
int register_blkdev(unsigned int major, const char *name);
void unregister_blkdev(unsigned int major, const char *name);

/* What the Checks Read */

#define STANDIN_TICKS 4 // ticks whose times are kept

extern void (*standin_handle_irq)(struct pt_regs *regs); // the handler that the interrupt controller's driver has named
extern struct irq_domain *standin_default_domain;
extern unsigned int standin_unmapped; // interrupts on a line that no driver has asked for

extern struct clock_event_device *standin_tick_device;
extern unsigned int standin_ticks;
extern u32 standin_tick_times[STANDIN_TICKS]; // the clock of the bridge at the first ticks

extern struct console *standin_console;
extern struct tty_driver standin_tty_driver;
extern char standin_typed[64]; // the bytes that the terminal's driver has passed on
extern unsigned int standin_typed_count;
extern unsigned int standin_pushes;

extern struct gendisk standin_disk;
extern struct blk_mq_tag_set *standin_tag_set;
extern unsigned int standin_flip_copy; // copies of a page left until the one whose first byte gets bit 0 flipped (0 if none is planned)

/* The kernel's record of a line of the interrupt controller. */
struct irq_desc *standin_line(irq_hw_number_t line);

#endif

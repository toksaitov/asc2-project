/*
    The kernel's side of the interfaces of kernel.h: just enough of each to
    carry a driver's calls to its device and back, and to keep what the
    checks of checks.c then look at.
*/

#include <stdarg.h>

#include <kernel.h>

#include <asm/machine.h>

void put_char(int c);

/* Printing */

static void put_str(const char *str)
{
    while (*str != '\0') {
        put_char(*str++);
    }
}

static void put_num(unsigned int value, unsigned int base)
{
    char digits[10];
    int count = 0;

    do {
        digits[count++] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0);
    while (count > 0) {
        put_char(digits[--count]);
    }
}

/* Knows `%s`, `%u` and `%x`. */
void standin_printf(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    for (; *fmt != '\0'; ++fmt) {
        if (*fmt != '%') {
            put_char(*fmt);
            continue;
        }
        ++fmt;
        if (*fmt == 's') {
            put_str(va_arg(args, const char *));
        } else if (*fmt == 'u') {
            put_num(va_arg(args, unsigned int), 10);
        } else if (*fmt == 'x') {
            put_num(va_arg(args, unsigned int), 16);
        }
    }
    va_end(args);
}

/* Parks the CPU with a result that is not the pass code. */
void standin_panic(const char *text)
{
    standin_printf("panic: %s\n", text);
    standin_cli();
    for (;;) {
    }
}

void standin_copy_name(char *dst, const char *src, unsigned int size)
{
    unsigned int i = 0;

    while (i + 1 < size && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

/* Memory */

// The disk's page, which setup.c keeps below RP_DMA_SIZE in the kernel; made of words, since the bridge wants the address of a buffer to be a multiple of 4
static u32 page[1024];
unsigned long alm_disk_page = (unsigned long) page - 0x80000000;

/* A check can make the copy of a sector go wrong, as a word that the CPU
   reads over the bus with a broken wire: the copy of a page that
   `standin_flip_copy` counts down to gets bit 0 of its first byte flipped.
   The smaller copies that TinyCC makes of structures do not count. */
unsigned int standin_flip_copy;

void *memcpy(void *dst, const void *src, size_t size)
{
    u8 *to = dst;
    const u8 *from = src;

    for (size_t i = 0; i < size; ++i) {
        to[i] = from[i];
    }
    if (size == sizeof(page) && standin_flip_copy > 0 && --standin_flip_copy == 0) {
        to[0] ^= 1;
    }

    return dst;
}

/* Interrupts */

void (*standin_handle_irq)(struct pt_regs *regs);
struct irq_domain *standin_default_domain;
unsigned int standin_unmapped;

static struct irq_desc descs[STANDIN_IRQS];
static struct irq_domain domain_of_lines;
static unsigned int next_irq = 1; // the kernel gives no line the number 0

struct irq_domain *irq_domain_create_linear(struct fwnode_handle *fwnode, unsigned int size,
                                            const struct irq_domain_ops *ops, void *host_data)
{
    domain_of_lines.ops = ops;
    domain_of_lines.size = size;

    return &domain_of_lines;
}

void irq_set_default_domain(struct irq_domain *domain)
{
    standin_default_domain = domain;
}

unsigned int irq_create_mapping(struct irq_domain *domain, irq_hw_number_t hwirq)
{
    if (domain == NULL) {
        domain = standin_default_domain;
    }
    if (domain == NULL || hwirq >= domain->size) {
        return 0;
    }

    if (domain->irqs[hwirq] == 0) {
        unsigned int irq = next_irq++;

        descs[irq].data.hwirq = hwirq;
        domain->irqs[hwirq] = irq;
        domain->ops->map(domain, irq, hwirq);
    }

    return domain->irqs[hwirq];
}

void irq_set_chip_and_handler(unsigned int irq, struct irq_chip *chip, irq_flow_handler_t handler)
{
    descs[irq].chip = chip;
    descs[irq].flow = handler;
}

void irq_set_status_flags(unsigned int irq, unsigned long flags)
{
    descs[irq].status |= flags;
}

/* Every handler of a line is asked, as the kernel asks them. */
static void run_handlers(struct irq_desc *desc)
{
    bool handled = false;

    for (unsigned int i = 0; i < STANDIN_HANDLERS; ++i) {
        struct irq_action *action = &desc->actions[i];

        if (action->handler == NULL) {
            continue;
        }
        if (action->handler((int) (desc - descs), action->dev_id) == IRQ_HANDLED) {
            ++action->handled;
            handled = true;
        } else {
            ++action->none;
        }
    }

    if (!handled) {
        ++desc->unclaimed;
    }
}

/* As the kernel's: the line is masked while its handlers run. */
void handle_level_irq(struct irq_desc *desc)
{
    ++desc->count;

    desc->chip->irq_mask(&desc->data);
    if (desc->chip->irq_ack != NULL) {
        desc->chip->irq_ack(&desc->data);
    }
    run_handlers(desc);
    desc->chip->irq_unmask(&desc->data);
}

/* As the kernel's: the request is acknowledged, and the line stays open. */
void handle_edge_irq(struct irq_desc *desc)
{
    ++desc->count;

    desc->chip->irq_ack(&desc->data);
    run_handlers(desc);
}

int set_handle_irq(void (*handler)(struct pt_regs *regs))
{
    standin_handle_irq = handler;

    return 0;
}

int generic_handle_domain_irq(struct irq_domain *domain, unsigned int hwirq)
{
    if (hwirq >= domain->size || domain->irqs[hwirq] == 0) {
        ++standin_unmapped;
        return -1;
    }

    struct irq_desc *desc = &descs[domain->irqs[hwirq]];
    desc->flow(desc);

    return 0;
}

/* The first handler of a line opens the line. */
int request_irq(unsigned int irq, irq_handler_t handler, unsigned long flags, const char *name, void *dev_id)
{
    struct irq_desc *desc = &descs[irq];
    bool is_first = true;
    int place = -1;

    for (int i = 0; i < STANDIN_HANDLERS; ++i) {
        if (desc->actions[i].handler != NULL) {
            is_first = false;
        } else if (place < 0) {
            place = i;
        }
    }
    if (place < 0 || (!is_first && !(flags & IRQF_SHARED))) {
        return -1;
    }

    desc->actions[place].handler = handler;
    desc->actions[place].dev_id = dev_id;
    if (is_first) {
        desc->chip->irq_unmask(&desc->data);
    }

    return 0;
}

/* The last handler of a line that goes masks the line. */
void free_irq(unsigned int irq, void *dev_id)
{
    struct irq_desc *desc = &descs[irq];
    bool is_last = true;

    for (int i = 0; i < STANDIN_HANDLERS; ++i) {
        if (desc->actions[i].dev_id == dev_id) {
            desc->actions[i].handler = NULL;
            desc->actions[i].dev_id = NULL;
        } else if (desc->actions[i].handler != NULL) {
            is_last = false;
        }
    }
    if (is_last) {
        desc->chip->irq_mask(&desc->data);
    }
}

/* A device interrupt, from `irq_entry` of boot.s with the cause register. */
void standin_irq(unsigned long cause)
{
    struct pt_regs regs = { cause };

    standin_handle_irq(&regs);
}

struct irq_desc *standin_line(irq_hw_number_t line)
{
    return &descs[domain_of_lines.irqs[line]];
}

/* The Tick */

struct clock_event_device *standin_tick_device;
unsigned int standin_ticks;
u32 standin_tick_times[STANDIN_TICKS];

/* The kernel's work of a tick: here, the time of the tick is kept. */
static void tick(struct clock_event_device *evt)
{
    if (standin_ticks < STANDIN_TICKS) {
        standin_tick_times[standin_ticks] = readl(RP_REG(RP_TIME_ADDR));
    }
    ++standin_ticks;
}

void clockevents_register_device(struct clock_event_device *evt)
{
    standin_tick_device = evt;
    evt->event_handler = tick;
    evt->set_state_periodic(evt);
}

/* The Console and the Terminal */

struct console *standin_console;
struct tty_driver standin_tty_driver;
char standin_typed[64];
unsigned int standin_typed_count;
unsigned int standin_pushes;

struct ktermios tty_std_termios;

void register_console(struct console *con)
{
    standin_console = con;
}

struct tty_driver *tty_alloc_driver(unsigned int lines, unsigned long flags)
{
    return &standin_tty_driver;
}

void tty_set_operations(struct tty_driver *driver, const struct tty_operations *ops)
{
    driver->ops = ops;
}

int tty_register_driver(struct tty_driver *driver)
{
    driver->registered = true;

    return 0;
}

void tty_driver_kref_put(struct tty_driver *driver)
{
}

void tty_port_init(struct tty_port *port)
{
    port->ops = NULL;
    port->count = 0;
}

void tty_port_destroy(struct tty_port *port)
{
}

void tty_port_link_device(struct tty_port *port, struct tty_driver *driver, unsigned int index)
{
    driver->ports[index] = port;
}

/* As the kernel's: the first open starts the device. */
int tty_port_open(struct tty_port *port, struct tty_struct *tty, struct file *filp)
{
    if (port->count++ == 0) {
        return port->ops->activate(port, tty);
    }

    return 0;
}

/* As the kernel's: the last close stops the device. */
void tty_port_close(struct tty_port *port, struct tty_struct *tty, struct file *filp)
{
    if (--port->count == 0) {
        port->ops->shutdown(port);
    }
}

void tty_port_hangup(struct tty_port *port)
{
}

/* The last place of `standin_typed` is kept for a zero byte. */
size_t tty_insert_flip_char(struct tty_port *port, u8 ch, u8 flag)
{
    if (standin_typed_count + 1 < sizeof(standin_typed)) {
        standin_typed[standin_typed_count++] = (char) ch;
    }

    return 1;
}

void tty_flip_buffer_push(struct tty_port *port)
{
    ++standin_pushes;
}

/* Block Devices */

struct gendisk standin_disk;
struct blk_mq_tag_set *standin_tag_set;

void blk_mq_start_request(struct request *rq)
{
    rq->started = true;
}

/*
    As the kernel's: moves the start of the request on, and tells if anything
    is left of it. The pieces of a request of the checks are one sector each.
*/
bool blk_update_request(struct request *rq, blk_status_t error, unsigned int bytes)
{
    rq->pos += bytes >> SECTOR_SHIFT;
    ++rq->current_segment;
    if (rq->current_segment >= rq->segments) {
        return false;
    }
    rq->bio->data = rq->vecs[rq->current_segment].addr;

    return true;
}

void __blk_mq_end_request(struct request *rq, blk_status_t error)
{
    rq->status = error;
    rq->ended = true;
}

void blk_mq_end_request(struct request *rq, blk_status_t error)
{
    __blk_mq_end_request(rq, error);
}

int blk_mq_alloc_sq_tag_set(struct blk_mq_tag_set *set, const struct blk_mq_ops *ops, unsigned int queue_depth,
                            unsigned int set_flags)
{
    set->ops = ops;
    set->queue_depth = queue_depth;
    standin_tag_set = set;

    return 0;
}

void blk_mq_free_tag_set(struct blk_mq_tag_set *set)
{
}

struct gendisk *blk_mq_alloc_disk(struct blk_mq_tag_set *set, struct queue_limits *lim, void *queuedata)
{
    standin_disk.limits = *lim;

    return &standin_disk;
}

void set_capacity(struct gendisk *disk, sector_t size)
{
    disk->capacity = size;
}

int add_disk(struct gendisk *disk)
{
    disk->added = true;

    return 0;
}

void put_disk(struct gendisk *disk)
{
}

// The number that the kernel gives the first driver that asks for any
int register_blkdev(unsigned int major, const char *name)
{
    return 254;
}

void unregister_blkdev(unsigned int major, const char *name)
{
}

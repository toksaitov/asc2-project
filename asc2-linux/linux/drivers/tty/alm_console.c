// SPDX-License-Identifier: GPL-2.0
/*
 * The console of the bridge of ASC2, the microcontroller beside the Almurut
 * II SoC: the console of the kernel's messages and the terminal ttyS0.
 *
 * Its two registers are in memory. The status register tells if the console
 * can take a byte and if a typed byte waits. A write to the data register
 * prints a byte. A read takes the next typed byte, or gives RP_CON_NO_DATA
 * when none waits.
 *
 * Output waits in a loop until the console takes the byte, since the
 * console requests no interrupt for it. Input comes with an interrupt on the
 * line of the bridge, which the disk shares. The bridge requests it for as
 * long as a typed byte waits and the console is allowed to interrupt, so
 * the handler takes every byte that waits. The console is allowed to
 * interrupt only while the terminal is open: what is typed at other times
 * waits in the bridge.
 *
 * The line discipline of the kernel gathers the bytes into lines, prints
 * them back and makes a new line of the carriage return that the Enter key
 * sends. The driver passes the bytes on as they are.
 *
 * The console of the messages registers before the terminal exists, when
 * the kernel sets its consoles up, and takes over from the console of the
 * first messages, arch/alm/kernel/early_printk.c.
 */

#include <linux/console.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irqdomain.h>
#include <linux/irqflags.h>
#include <linux/major.h>
#include <linux/serial_core.h>
#include <linux/tty.h>
#include <linux/tty_driver.h>
#include <linux/tty_flip.h>
#include <linux/tty_port.h>
#include <asm/machine.h>
#include <asm/processor.h>

/*
 * What the terminal says it can take in one write. The write below takes
 * all that it is given, so any number does.
 */
#define ALM_TTY_ROOM	4096

static struct tty_driver *alm_tty_driver;
static struct tty_port alm_tty_port;
static unsigned int alm_console_irq;

static void alm_console_putc(u8 c)
{
	while (!(readl(RP_REG(RP_CON_STAT_ADDR)) & RP_CON_FLAG_OUTPUT))
		cpu_relax();
	writel(c, RP_REG(RP_CON_DATA_ADDR));
}

/*
 * Allows the console to interrupt, or forbids it. The driver of the disk
 * keeps its own bit in the same register, so nothing may come between the
 * read and the write.
 */
static void alm_console_allow_irq(bool allow)
{
	void __iomem *enable = RP_REG(RP_IRQ_ENABLE_ADDR);
	unsigned long flags;

	local_irq_save(flags);
	if (allow)
		writel(readl(enable) | RP_IRQ_FLAG_CON, enable);
	else
		writel(readl(enable) & ~RP_IRQ_FLAG_CON, enable);
	local_irq_restore(flags);
}

/* The Terminal */

/*
 * The line is shared: when no byte waits, the request was the disk's. The
 * last byte taken ends the request of the console.
 */
static irqreturn_t alm_console_interrupt(int irq, void *dev_id)
{
	struct tty_port *port = dev_id;
	unsigned int count = 0;
	u32 byte;

	while ((byte = readl(RP_REG(RP_CON_DATA_ADDR))) != RP_CON_NO_DATA) {
		tty_insert_flip_char(port, byte, TTY_NORMAL);
		count++;
	}
	if (!count)
		return IRQ_NONE;

	tty_flip_buffer_push(port);

	return IRQ_HANDLED;
}

/* The first open of the terminal. */
static int alm_tty_activate(struct tty_port *port, struct tty_struct *tty)
{
	int ret;

	ret = request_irq(alm_console_irq, alm_console_interrupt, IRQF_SHARED,
			  "alm-console", port);
	if (ret)
		return ret;

	alm_console_allow_irq(true);

	return 0;
}

/* The last close of the terminal. */
static void alm_tty_shutdown(struct tty_port *port)
{
	alm_console_allow_irq(false);
	free_irq(alm_console_irq, port);
}

static const struct tty_port_operations alm_tty_port_ops = {
	.activate	= alm_tty_activate,
	.shutdown	= alm_tty_shutdown,
};

static int alm_tty_open(struct tty_struct *tty, struct file *filp)
{
	return tty_port_open(tty->port, tty, filp);
}

static void alm_tty_close(struct tty_struct *tty, struct file *filp)
{
	tty_port_close(tty->port, tty, filp);
}

static void alm_tty_hangup(struct tty_struct *tty)
{
	tty_port_hangup(tty->port);
}

static ssize_t alm_tty_write(struct tty_struct *tty, const u8 *buf,
			     size_t count)
{
	size_t i;

	for (i = 0; i < count; i++)
		alm_console_putc(buf[i]);

	return count;
}

static unsigned int alm_tty_write_room(struct tty_struct *tty)
{
	return ALM_TTY_ROOM;
}

#ifdef CONFIG_CONSOLE_POLL
/*
 * kgdboc talks over the terminal with interrupts off, a byte at a time. The
 * port needs no setting up.
 */
static int alm_tty_poll_init(struct tty_driver *driver, int line, char *options)
{
	return 0;
}

static int alm_tty_poll_get_char(struct tty_driver *driver, int line)
{
	u32 byte = readl(RP_REG(RP_CON_DATA_ADDR));

	return byte == RP_CON_NO_DATA ? NO_POLL_CHAR : byte;
}

static void alm_tty_poll_put_char(struct tty_driver *driver, int line, char ch)
{
	alm_console_putc(ch);
}
#endif

static const struct tty_operations alm_tty_ops = {
	.open		= alm_tty_open,
	.close		= alm_tty_close,
	.hangup		= alm_tty_hangup,
	.write		= alm_tty_write,
	.write_room	= alm_tty_write_room,
#ifdef CONFIG_CONSOLE_POLL
	.poll_init	= alm_tty_poll_init,
	.poll_get_char	= alm_tty_poll_get_char,
	.poll_put_char	= alm_tty_poll_put_char,
#endif
};

/*
 * The terminal takes the name and the numbers of the first serial port of a
 * PC, ttyS0, which programs and command lines know.
 */
static int __init alm_tty_init(void)
{
	struct tty_driver *driver;
	int ret;

	alm_console_irq = irq_create_mapping(NULL, RP_IRQ);
	if (!alm_console_irq)
		return -ENXIO;

	driver = tty_alloc_driver(1, TTY_DRIVER_REAL_RAW);
	if (IS_ERR(driver))
		return PTR_ERR(driver);

	driver->driver_name = "alm_console";
	driver->name = "ttyS";
	driver->major = TTY_MAJOR;
	driver->minor_start = 64;
	driver->type = TTY_DRIVER_TYPE_SERIAL;
	driver->subtype = SERIAL_TYPE_NORMAL;
	driver->init_termios = tty_std_termios;
	driver->init_termios.c_cflag = B9600 | CS8 | CREAD | HUPCL | CLOCAL;
	tty_set_operations(driver, &alm_tty_ops);

	tty_port_init(&alm_tty_port);
	alm_tty_port.ops = &alm_tty_port_ops;
	tty_port_link_device(&alm_tty_port, driver, 0);

	ret = tty_register_driver(driver);
	if (ret) {
		tty_port_destroy(&alm_tty_port);
		tty_driver_kref_put(driver);
		return ret;
	}

	alm_tty_driver = driver;

	return 0;
}
device_initcall(alm_tty_init);

/* The Console of the Messages */

static void alm_console_write(struct console *con, const char *s,
			      unsigned int count)
{
	while (count--) {
		if (*s == '\n')
			alm_console_putc('\r');
		alm_console_putc(*s++);
	}
}

/* The terminal behind /dev/console. */
static struct tty_driver *alm_console_device(struct console *con, int *index)
{
	*index = 0;

	return alm_tty_driver;
}

static struct console alm_console = {
	.name	= "ttyS",
	.write	= alm_console_write,
	.device	= alm_console_device,
	.flags	= CON_PRINTBUFFER,
	.index	= -1,
};

static int __init alm_console_init(void)
{
	register_console(&alm_console);

	return 0;
}
console_initcall(alm_console_init);

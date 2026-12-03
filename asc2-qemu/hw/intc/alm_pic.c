/*
 * The programmable interrupt controller of the Almurut II SoC, as `pic_t`,
 * `cpu_inb`, `cpu_outb` and `pic_deliver_irq` of `asc.h` have it.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "hw/core/irq.h"
#include "hw/core/sysbus.h"
#include "hw/intc/alm_pic.h"

/* What a write of the data port sets, as the command port says */
#define ALM_PIC_AWAITS_IMR     0
#define ALM_PIC_AWAITS_VEC_OFF 1

/* CPU_EXCPTS of `asc.h`: the vectors before it are the CPU's */
#define ALM_PIC_VEC_OFF 8

/* The lines that are pending and not masked. */
static uint8_t alm_pic_deliverable(AlmPICState *s)
{
    return (s->irr | s->level) & ~s->imr;
}

static void alm_pic_update(AlmPICState *s)
{
    qemu_set_irq(s->out, alm_pic_deliverable(s) != 0);
}

int alm_pic_acknowledge(AlmPICState *s)
{
    uint8_t deliverable = alm_pic_deliverable(s);
    int line;

    if (!deliverable) {
        return -1;
    }
    line = ctz32(deliverable); // the lowest pending unmasked line wins
    s->irr &= ~(1 << line);
    alm_pic_update(s);
    return (uint8_t)(s->vec_off + line); // the vector wraps at 8 bits
}

/* The data port reads the mask; the command port reads 0. */
static uint64_t alm_pic_read(void *opaque, hwaddr addr, unsigned size)
{
    AlmPICState *s = opaque;

    return addr == ALM_PIC_DATA - ALM_PIC_CMD ? s->imr : 0;
}

/*
 * The command port takes the state; the data port then writes the mask or
 * the vector of line 0. A state of another value makes the data port write
 * nothing.
 */
static void alm_pic_write(void *opaque, hwaddr addr, uint64_t value,
                          unsigned size)
{
    AlmPICState *s = opaque;
    uint8_t byte = value;

    if (addr == 0) {
        s->state = byte;
    } else if (s->state == ALM_PIC_AWAITS_IMR) {
        s->imr = byte;
    } else if (s->state == ALM_PIC_AWAITS_VEC_OFF) {
        s->vec_off = byte;
    }
    alm_pic_update(s);
}

static const MemoryRegionOps alm_pic_ops = {
    .read = alm_pic_read,
    .write = alm_pic_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 4,
    .impl.min_access_size = 1,
    .impl.max_access_size = 1,
};

/*
 * A line in from a device. A request latches on the PIT's and the keyboard
 * controller's lines, regardless of the mask, like the IRR of a real
 * interrupt controller; the bridge's line is a level.
 */
static void alm_pic_set_irq(void *opaque, int line, int level)
{
    AlmPICState *s = opaque;
    uint8_t bit = 1 << line;

    if (bit & ALM_PIC_LEVEL_LINES) {
        s->level = level ? s->level | bit : s->level & ~bit;
    } else if (level) {
        s->irr |= bit;
    }
    alm_pic_update(s);
}

/* All lines masked, no request, as `pic_init` of `asc.h` has it. */
static void alm_pic_reset_hold(Object *obj, ResetType type)
{
    AlmPICState *s = ALM_PIC(obj);

    s->imr = 0xff;
    s->irr = 0;
    s->vec_off = ALM_PIC_VEC_OFF;
    s->state = ALM_PIC_AWAITS_IMR;
    alm_pic_update(s);
}

static void alm_pic_init(Object *obj)
{
    AlmPICState *s = ALM_PIC(obj);

    memory_region_init_io(&s->io, obj, &alm_pic_ops, s, "alm-pic",
                          ALM_PIC_PORTS);
    sysbus_init_mmio(SYS_BUS_DEVICE(obj), &s->io);
    sysbus_init_irq(SYS_BUS_DEVICE(obj), &s->out);
    qdev_init_gpio_in(DEVICE(obj), alm_pic_set_irq, ALM_PIC_LINES);
}

static void alm_pic_class_init(ObjectClass *oc, const void *data)
{
    ResettableClass *rc = RESETTABLE_CLASS(oc);

    rc->phases.hold = alm_pic_reset_hold;
}

static const TypeInfo alm_pic_info = {
    .name = TYPE_ALM_PIC,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(AlmPICState),
    .instance_init = alm_pic_init,
    .class_init = alm_pic_class_init,
};

static void alm_pic_register_types(void)
{
    type_register_static(&alm_pic_info);
}

type_init(alm_pic_register_types)

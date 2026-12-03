/*
 * The keyboard controller of the Almurut II SoC, as `kbdc_t`, `cpu_inb`,
 * `cpu_outb` and `kbdc_step` of `asc.h` have it, and the keyboard: the keys
 * of QEMU's input layer in scan code set 2, a byte at a time.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "hw/core/irq.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/sysbus.h"
#include "hw/input/alm_kbdc.h"
#include "standard-headers/linux/input-event-codes.h"

#define ALM_KBDC_FLAG_WAITING 0x01 // a byte waits in the scancode register
#define ALM_KBDC_FLAG_OVERRUN 0x02 // a byte was lost before it was read

#define ALM_KBDC_RELEASE 0xf0 // set 2 sends it before the code of a key let go

/* A byte arrives: the last one is lost if it was not read. */
static void alm_kbdc_receive(AlmKBDCState *s, uint8_t byte)
{
    if (s->status & ALM_KBDC_FLAG_WAITING) {
        s->status |= ALM_KBDC_FLAG_OVERRUN;
    }
    s->scancode = byte;
    s->status |= ALM_KBDC_FLAG_WAITING;
    qemu_irq_pulse(s->irq);
}

void alm_kbdc_step(AlmKBDCState *s, bool has, uint8_t byte)
{
    if (has) {
        alm_kbdc_receive(s, byte);
    } else if (!fifo8_is_empty(&s->keys) &&
               !(s->status & ALM_KBDC_FLAG_WAITING)) {
        alm_kbdc_receive(s, fifo8_pop(&s->keys));
    }
}

/* The end of a byte on the wire, when the machine runs in time. */
static void alm_kbdc_tick(void *opaque)
{
    AlmKBDCState *s = opaque;

    alm_kbdc_receive(s, fifo8_pop(&s->keys));
    if (!fifo8_is_empty(&s->keys)) {
        timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                            ALM_KBDC_BYTE_NS);
    }
}

static void alm_kbdc_put(AlmKBDCState *s, uint8_t byte)
{
    if (fifo8_is_full(&s->keys)) {
        return; // a keyboard drops what its buffer cannot hold
    }
    fifo8_push(&s->keys, byte);
    if (!s->lockstep && !timer_pending(s->timer)) {
        timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                            ALM_KBDC_BYTE_NS);
    }
}

/* Pause sends eight bytes on press and nothing on release in set 2. */
static const uint8_t alm_kbdc_pause[] = {
    0xe1, 0x14, 0x77, 0xe1, 0xf0, 0x14, 0xf0, 0x77,
};

/*
 * A key from QEMU's input layer, as a keyboard sends it in set 2: Pause
 * has its own eight-byte sequence with no release; any other key sends an
 * 0xe0 first when extended and an 0xf0 before the code when let go.
 */
static void alm_kbdc_key(DeviceState *dev, QemuConsole *src,
                         QemuInputEvent *evt)
{
    AlmKBDCState *s = ALM_KBDC(dev);
    uint16_t code = 0;

    if (evt->key.key == KEY_PAUSE) {
        if (evt->key.down &&
            fifo8_num_free(&s->keys) >= sizeof(alm_kbdc_pause)) {
            for (size_t i = 0; i < sizeof(alm_kbdc_pause); ++i) {
                alm_kbdc_put(s, alm_kbdc_pause[i]);
            }
        }
        return;
    }
    if (evt->key.key < qemu_input_map_linux_to_atset2_len) {
        code = qemu_input_map_linux_to_atset2[evt->key.key];
    }
    if (!code) {
        return;
    }
    if (code >> 8) {
        alm_kbdc_put(s, code >> 8);
    }
    if (!evt->key.down) {
        alm_kbdc_put(s, ALM_KBDC_RELEASE);
    }
    alm_kbdc_put(s, code & 0xff);
}

static const QemuInputHandler alm_kbdc_keyboard = {
    .name = "Almurut II keyboard",
    .mask = INPUT_EVENT_MASK_KEY,
    .event = alm_kbdc_key,
};

/*
 * The data port reads the last byte and marks it read; the status port
 * reads the flags. A write of the status port with KBDC_FLAG_OVERRUN clears
 * that flag.
 */
static uint64_t alm_kbdc_read(void *opaque, hwaddr addr, unsigned size)
{
    AlmKBDCState *s = opaque;

    if (addr == 0) {
        s->status &= ~ALM_KBDC_FLAG_WAITING;
        return s->scancode;
    }
    return addr == ALM_KBDC_STAT - ALM_KBDC_DATA ? s->status : 0;
}

static void alm_kbdc_write(void *opaque, hwaddr addr, uint64_t value,
                           unsigned size)
{
    AlmKBDCState *s = opaque;

    if (addr == ALM_KBDC_STAT - ALM_KBDC_DATA &&
        (value & ALM_KBDC_FLAG_OVERRUN)) {
        s->status &= ~ALM_KBDC_FLAG_OVERRUN;
    }
}

static const MemoryRegionOps alm_kbdc_ops = {
    .read = alm_kbdc_read,
    .write = alm_kbdc_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 4,
    .impl.min_access_size = 1,
    .impl.max_access_size = 1,
};

/* No byte, as `kbdc_init` of `asc.h` has it, and none on the way. */
static void alm_kbdc_reset_hold(Object *obj, ResetType type)
{
    AlmKBDCState *s = ALM_KBDC(obj);

    s->scancode = 0;
    s->status = 0;
    fifo8_reset(&s->keys);
    timer_del(s->timer);
}

static void alm_kbdc_init(Object *obj)
{
    AlmKBDCState *s = ALM_KBDC(obj);

    memory_region_init_io(&s->io, obj, &alm_kbdc_ops, s, "alm-kbdc",
                          ALM_KBDC_PORTS);
    sysbus_init_mmio(SYS_BUS_DEVICE(obj), &s->io);
    sysbus_init_irq(SYS_BUS_DEVICE(obj), &s->irq);
    fifo8_create(&s->keys, ALM_KBDC_QUEUE);
    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, alm_kbdc_tick, s);
}

static void alm_kbdc_realize(DeviceState *dev, Error **errp)
{
    AlmKBDCState *s = ALM_KBDC(dev);

    s->hs = qemu_input_handler_register(dev, &alm_kbdc_keyboard);
}

static const Property alm_kbdc_properties[] = {
    DEFINE_PROP_BOOL("lockstep", AlmKBDCState, lockstep, false),
};

static void alm_kbdc_class_init(ObjectClass *oc, const void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);
    ResettableClass *rc = RESETTABLE_CLASS(oc);

    dc->realize = alm_kbdc_realize;
    device_class_set_props(dc, alm_kbdc_properties);
    rc->phases.hold = alm_kbdc_reset_hold;
}

static const TypeInfo alm_kbdc_info = {
    .name = TYPE_ALM_KBDC,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(AlmKBDCState),
    .instance_init = alm_kbdc_init,
    .class_init = alm_kbdc_class_init,
};

static void alm_kbdc_register_types(void)
{
    type_register_static(&alm_kbdc_info);
}

type_init(alm_kbdc_register_types)

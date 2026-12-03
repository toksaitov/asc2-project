/*
 * The programmable interval timer of the Almurut II SoC, as `pit_t`,
 * `cpu_inb`, `cpu_outb` and `pit_step` of `asc.h` have it. In lockstep the
 * machine steps the counter once a turn, as the emulator does; otherwise
 * the counter steps every ALM_PIT_STEP_NS of the virtual clock, as on the
 * board.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "hw/core/irq.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/sysbus.h"
#include "hw/timer/alm_pit.h"

/* Which byte a write of the counter port sets, as the command port says */
#define ALM_PIT_AWAITS_FREQ_DIV_HIGH 0
#define ALM_PIT_AWAITS_FREQ_DIV_LOW  1

/* A count or a reload value of 0 is 65536 steps. */
static int64_t alm_pit_period(uint16_t value)
{
    return value ? value : 65536;
}

/*
 * Takes `steps` steps of `pit_step` at once. The request of the step that
 * finds the counter at 1 latches in the PIC; more requests before the CPU
 * takes it are one request, as they are in the PIC of `asc.h`.
 */
static void alm_pit_advance(AlmPITState *s, int64_t steps)
{
    uint16_t freq_div = s->freq_div_high << 8 | s->freq_div_low;
    int64_t to_request = alm_pit_period(s->cnt);

    if (steps < to_request) {
        s->cnt -= steps;
        return;
    }
    qemu_irq_pulse(s->irq);
    steps = (steps - to_request) % alm_pit_period(freq_div);
    s->cnt = freq_div - steps;
}

/* Takes the steps of the time that has passed since the last one. */
static void alm_pit_sync(AlmPITState *s)
{
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    int64_t steps = (now - s->last_ns) / ALM_PIT_STEP_NS;

    s->last_ns += steps * ALM_PIT_STEP_NS;
    alm_pit_advance(s, steps);
}

/* Sets the timer to the step that requests next. */
static void alm_pit_schedule(AlmPITState *s)
{
    timer_mod(s->timer, s->last_ns + alm_pit_period(s->cnt) * ALM_PIT_STEP_NS);
}

static void alm_pit_tick(void *opaque)
{
    AlmPITState *s = opaque;

    alm_pit_sync(s);
    alm_pit_schedule(s);
}

void alm_pit_step(AlmPITState *s)
{
    alm_pit_advance(s, 1);
}

/* The counter port reads the low byte of the counter; the others read 0. */
static uint64_t alm_pit_read(void *opaque, hwaddr addr, unsigned size)
{
    AlmPITState *s = opaque;

    if (!s->lockstep) {
        alm_pit_sync(s);
    }
    return addr == 0 ? (uint8_t)s->cnt : 0;
}

/*
 * The command port takes the state. The counter port then takes the high
 * byte of the reload value, or the low byte, which loads the counter.
 */
static void alm_pit_write(void *opaque, hwaddr addr, uint64_t value,
                          unsigned size)
{
    AlmPITState *s = opaque;
    uint8_t byte = value;

    if (!s->lockstep) {
        alm_pit_sync(s);
    }
    if (addr == ALM_PIT_CMD - ALM_PIT_DATA) {
        s->state = byte;
    } else if (addr == 0 && s->state == ALM_PIT_AWAITS_FREQ_DIV_HIGH) {
        s->freq_div_high = byte;
    } else if (addr == 0 && s->state == ALM_PIT_AWAITS_FREQ_DIV_LOW) {
        s->freq_div_low = byte;
        s->cnt = s->freq_div_high << 8 | s->freq_div_low;
    }
    if (!s->lockstep) {
        alm_pit_schedule(s);
    }
}

static const MemoryRegionOps alm_pit_ops = {
    .read = alm_pit_read,
    .write = alm_pit_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 4,
    .impl.min_access_size = 1,
    .impl.max_access_size = 1,
};

/* A reload value of 0, as `pit_init` of `asc.h` has it: the counter runs. */
static void alm_pit_reset_hold(Object *obj, ResetType type)
{
    AlmPITState *s = ALM_PIT(obj);

    s->freq_div_high = 0;
    s->freq_div_low = 0;
    s->cnt = 0;
    s->state = ALM_PIT_AWAITS_FREQ_DIV_HIGH;
    if (!s->lockstep) {
        s->last_ns = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
        alm_pit_schedule(s);
    }
}

static void alm_pit_init(Object *obj)
{
    AlmPITState *s = ALM_PIT(obj);

    memory_region_init_io(&s->io, obj, &alm_pit_ops, s, "alm-pit",
                          ALM_PIT_PORTS);
    sysbus_init_mmio(SYS_BUS_DEVICE(obj), &s->io);
    sysbus_init_irq(SYS_BUS_DEVICE(obj), &s->irq);
    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, alm_pit_tick, s);
}

static const Property alm_pit_properties[] = {
    DEFINE_PROP_BOOL("lockstep", AlmPITState, lockstep, false),
};

static void alm_pit_class_init(ObjectClass *oc, const void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);
    ResettableClass *rc = RESETTABLE_CLASS(oc);

    device_class_set_props(dc, alm_pit_properties);
    rc->phases.hold = alm_pit_reset_hold;
}

static const TypeInfo alm_pit_info = {
    .name = TYPE_ALM_PIT,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(AlmPITState),
    .instance_init = alm_pit_init,
    .class_init = alm_pit_class_init,
};

static void alm_pit_register_types(void)
{
    type_register_static(&alm_pit_info);
}

type_init(alm_pit_register_types)

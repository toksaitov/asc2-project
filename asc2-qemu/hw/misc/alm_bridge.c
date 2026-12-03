/*
 * The bridge of the Almurut II SoC, the RP2040 or RP2350 beside the chip:
 * the registers of `rp_access_reg` in `asc.h` but the screen's, which are
 * in alm_screen.c, the steps of `rp_step`, the console on a character
 * device of the host and the disk on a block device.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/bswap.h"
#include "qapi/error.h"
#include "hw/core/irq.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/qdev-properties-system.h"
#include "hw/core/sysbus.h"
#include "system/address-spaces.h"
#include "system/block-backend.h"
#include "system/memory.h"
#include "hw/misc/alm_bridge.h"

/* The registers, as offsets in the bridge's range */
#define ALM_BRIDGE_ID         0x00   // reads "ALM2"
#define ALM_BRIDGE_SCRATCH    0x04   // a word with no effect, to test the bus
#define ALM_BRIDGE_RAM_SIZE   0x08   // bytes of RAM
#define ALM_BRIDGE_TIME       0x0c   // microseconds since reset
#define ALM_BRIDGE_CON_STAT   0x10   // the console's status
#define ALM_BRIDGE_CON_DATA   0x14   // a read takes a byte, a write prints one
#define ALM_BRIDGE_IRQ_STAT   0x18   // the devices that request the line
#define ALM_BRIDGE_IRQ_ENABLE 0x1c   // the devices that may raise it
#define ALM_BRIDGE_DISK_SEC   0x20   // the sector of the next command
#define ALM_BRIDGE_DISK_BUF   0x24   // the buffer in RAM of the next command
#define ALM_BRIDGE_DISK_CMD   0x28   // 1 reads the sector, 2 writes it
#define ALM_BRIDGE_DISK_STAT  0x2c   // the disk's status
#define ALM_BRIDGE_LOSE       0x30   // the access whose answer gets lost
#define ALM_BRIDGE_BTN_STAT   0x34   // the button's level
#define ALM_BRIDGE_BTN_COUNT  0x38   // its presses since reset
#define ALM_BRIDGE_DISK_SUM   0x80   // the sum of a sector, checked after a read and before a write
#define ALM_BRIDGE_FLIP       0x84   // the access whose bit 0 gets flipped
#define ALM_BRIDGE_USER       0x1400 // the first twin in the page of the user
#define ALM_BRIDGE_USER_END   0x1428 // the last

#define ALM_BRIDGE_ID_VALUE 0x324d4c41 // "ALM2"
#define ALM_US_PER_STEP     8          // the bridge's time of a step

/*
 * The console's status: I (Input) while a byte waits, O (Output) always,
 * since the host takes every byte.
 */
#define ALM_CON_FLAG_INPUT  0x01
#define ALM_CON_FLAG_OUTPUT 0x02
#define ALM_CON_NO_DATA     0x100

/*
 * The devices that request the line: C (Console) while input waits, D
 * (Disk) once a command has ended, B (Button) once it is pressed. D and B
 * drop when 1 is written to their bits.
 */
#define ALM_IRQ_FLAG_CON  0x01
#define ALM_IRQ_FLAG_DISK 0x02
#define ALM_IRQ_FLAG_BTN  0x04
#define ALM_IRQ_FLAGS     0x07

/*
 * The disk's status: B (Busy) while a command runs, when writes to the
 * disk's registers are ignored, E (Error) if the last command named a
 * sector outside the disk or a buffer outside RAM, or was a write with a
 * wrong sum, and S (Sum) if a sector has reached the other side with
 * another sum. The sum of a sector is the sum of its 1024 little-endian
 * words, modulo 2^32: the CPU writes it after a read, for the bridge to
 * compare, and before a write, which the bridge does only if RAM has it.
 */
#define ALM_DISK_CMD_READ   1
#define ALM_DISK_CMD_WRITE  2
#define ALM_DISK_FLAG_BUSY  0x01
#define ALM_DISK_FLAG_ERROR 0x02
#define ALM_DISK_FLAG_SUM   0x04
#define ALM_DISK_SEC_SIZE   0x1000

#define ALM_BTN_FLAG_DOWN 0x01

/* The registers of the page of the user, in order, and their twins */
static const hwaddr alm_bridge_twins[] = {
    ALM_SCREEN_STAT, ALM_SCREEN_CMD, ALM_SCREEN_FRAMES, ALM_SCREEN_CHAR,
    ALM_SCREEN_RECT, ALM_SCREEN_BLIT, ALM_BRIDGE_BTN_STAT,
    ALM_BRIDGE_BTN_COUNT, ALM_BRIDGE_TIME, ALM_SCREEN_MOVE, ALM_SCREEN_LINE,
};

/* The Line to the PIC */

static uint32_t alm_bridge_irq_stat(AlmBridgeState *s)
{
    return s->irq_stat | (s->con_in_cnt > 0 ? ALM_IRQ_FLAG_CON : 0);
}

/* The line is high while an enabled device requests it. */
static void alm_bridge_update(AlmBridgeState *s)
{
    qemu_set_irq(s->irq, (alm_bridge_irq_stat(s) & s->irq_enable) != 0);
}

/* The Console */

bool alm_bridge_put_input(AlmBridgeState *s, uint8_t byte)
{
    if (s->con_in_cnt == ALM_BRIDGE_CON_SIZE) {
        return false;
    }
    s->con_in[(s->con_in_pos + s->con_in_cnt) % ALM_BRIDGE_CON_SIZE] = byte;
    ++s->con_in_cnt;
    alm_bridge_update(s);
    return true;
}

/* The oldest byte of input, or ALM_CON_NO_DATA. */
static uint32_t alm_bridge_take_input(AlmBridgeState *s)
{
    uint8_t byte;

    if (s->con_in_cnt == 0) {
        return ALM_CON_NO_DATA;
    }
    byte = s->con_in[s->con_in_pos];
    s->con_in_pos = (s->con_in_pos + 1) % ALM_BRIDGE_CON_SIZE;
    --s->con_in_cnt;
    qemu_chr_fe_accept_input(&s->chr);
    if (s->console_room) {
        s->console_room(s->console_opaque);
    }
    return byte;
}

static void alm_bridge_print(AlmBridgeState *s, uint8_t byte)
{
    qemu_chr_fe_write_all(&s->chr, &byte, 1);
    alm_screen_put_console_byte(&s->screen, byte);
    if (s->console_out) {
        s->console_out(s->console_opaque, byte);
    }
}

static int alm_bridge_can_receive(void *opaque)
{
    AlmBridgeState *s = opaque;

    return ALM_BRIDGE_CON_SIZE - s->con_in_cnt;
}

static void alm_bridge_receive(void *opaque, const uint8_t *buf, int size)
{
    AlmBridgeState *s = opaque;
    int i;

    for (i = 0; i < size; ++i) {
        alm_bridge_put_input(s, buf[i]);
    }
}

/* The Disk */

/*
 * A command forgets the check of the read before it: a sum written after a
 * command that fails checks nothing, as in the emulator.
 */
static void alm_bridge_start_disk(AlmBridgeState *s, uint32_t cmd)
{
    s->disk_cmd = cmd;
    s->disk_stat = ALM_DISK_FLAG_BUSY;
    s->disk_check = false;
    s->disk_write_checked = s->disk_sum_given;
    s->disk_sum_given = false;
    if (s->lockstep) {
        s->disk_steps = ALM_BRIDGE_DISK_STEPS;
    } else {
        timer_mod(s->disk_timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                                 ALM_BRIDGE_DISK_NS);
    }
}

/* The sum of a sector: the sum of its words, each taken as little-endian */
static uint32_t alm_bridge_disk_sum(const uint8_t *sec)
{
    uint32_t sum = 0;

    for (int i = 0; i < ALM_DISK_SEC_SIZE; i += 4) {
        sum += ldl_le_p(sec + i);
    }
    return sum;
}

/*
 * The running command ends: the bridge copies a whole sector between the
 * disk and RAM by itself, and the CPU only starts the command. A read
 * keeps the sum of the sector for the CPU's check; a write is done only if
 * the buffer has the sum that the CPU has written.
 */
static void alm_bridge_end_disk(void *opaque)
{
    AlmBridgeState *s = opaque;
    uint8_t sec[ALM_DISK_SEC_SIZE];
    int64_t size = s->blk ? blk_getlength(s->blk) : 0;
    int64_t off = (int64_t)s->disk_sec * ALM_DISK_SEC_SIZE;
    bool valid = s->blk &&
                 (s->disk_cmd == ALM_DISK_CMD_READ ||
                  s->disk_cmd == ALM_DISK_CMD_WRITE) &&
                 off + ALM_DISK_SEC_SIZE <= size &&
                 s->disk_buf % 4 == 0 &&
                 (uint64_t)s->disk_buf + ALM_DISK_SEC_SIZE <= s->ram_size;

    uint32_t stat = 0;

    if (valid && s->disk_cmd == ALM_DISK_CMD_READ) {
        valid = blk_pread(s->blk, off, ALM_DISK_SEC_SIZE, sec, 0) >= 0;
        if (valid) {
            address_space_write(&address_space_memory, s->disk_buf,
                                MEMTXATTRS_UNSPECIFIED, sec,
                                ALM_DISK_SEC_SIZE);
            s->disk_sum = alm_bridge_disk_sum(sec);
            s->disk_check = true;
        }
    } else if (valid) {
        address_space_read(&address_space_memory, s->disk_buf,
                           MEMTXATTRS_UNSPECIFIED, sec, ALM_DISK_SEC_SIZE);
        if (s->disk_write_checked && alm_bridge_disk_sum(sec) != s->disk_sum) {
            stat = ALM_DISK_FLAG_ERROR | ALM_DISK_FLAG_SUM;
        } else {
            valid = blk_pwrite(s->blk, off, ALM_DISK_SEC_SIZE, sec, 0) >= 0;
        }
    }

    s->disk_cmd = 0;
    s->disk_stat = valid ? stat : ALM_DISK_FLAG_ERROR;
    s->irq_stat |= ALM_IRQ_FLAG_DISK;
    alm_bridge_update(s);
}

/* The Button */

void alm_bridge_set_button(AlmBridgeState *s, bool down)
{
    if (down && !s->btn_down) {
        ++s->btn_count;
        s->irq_stat |= ALM_IRQ_FLAG_BTN;
    }
    s->btn_down = down;
    alm_bridge_update(s);
}

static bool alm_bridge_get_button_prop(Object *obj, Error **errp)
{
    return ALM_BRIDGE(obj)->btn_down;
}

static void alm_bridge_set_button_prop(Object *obj, bool value, Error **errp)
{
    alm_bridge_set_button(ALM_BRIDGE(obj), value);
}

/* The Registers, as `rp_access_reg` of `asc.h` has them */

static uint32_t alm_bridge_time(AlmBridgeState *s)
{
    if (s->lockstep) {
        return s->time_us;
    }
    return (qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) - s->reset_ns) / SCALE_US;
}

/*
 * A register that is read only: false for a write, as for an address that
 * nothing answers.
 */
static bool alm_bridge_read_only(bool write, uint32_t *data, uint32_t value)
{
    if (!write) {
        *data = value;
    }
    return !write;
}

/* A register of the disk: a running command keeps it. */
static void alm_bridge_disk_reg(AlmBridgeState *s, bool write, uint32_t *data,
                                uint32_t *reg)
{
    if (!write) {
        *data = *reg;
    } else if (!(s->disk_stat & ALM_DISK_FLAG_BUSY)) {
        *reg = *data;
    }
}

static bool alm_bridge_access(AlmBridgeState *s, hwaddr addr, bool write,
                              uint32_t *data)
{
    bool user = addr >= ALM_BRIDGE_USER && addr <= ALM_BRIDGE_USER_END;
    bool ok = true;

    // a register of the user page works as its twin of the kernel's page
    if (user) {
        addr = alm_bridge_twins[(addr - ALM_BRIDGE_USER) / 4];
    }
    if (alm_screen_owns(addr)) {
        return alm_screen_access(&s->screen, addr, write, user, data);
    }

    switch (addr) {
    case ALM_BRIDGE_ID:
        ok = alm_bridge_read_only(write, data, ALM_BRIDGE_ID_VALUE);
        break;
    case ALM_BRIDGE_SCRATCH:
        if (write) {
            s->scratch = *data;
        } else {
            *data = s->scratch;
        }
        break;
    case ALM_BRIDGE_RAM_SIZE:
        ok = alm_bridge_read_only(write, data, s->ram_size);
        break;
    case ALM_BRIDGE_TIME:
        ok = alm_bridge_read_only(write, data, alm_bridge_time(s));
        break;
    case ALM_BRIDGE_CON_STAT:
        ok = alm_bridge_read_only(write, data, ALM_CON_FLAG_OUTPUT |
                                  (s->con_in_cnt > 0 ? ALM_CON_FLAG_INPUT : 0));
        break;
    case ALM_BRIDGE_CON_DATA:
        if (write) {
            alm_bridge_print(s, *data);
        } else {
            *data = alm_bridge_take_input(s);
        }
        break;
    case ALM_BRIDGE_IRQ_STAT:
        if (write) {
            s->irq_stat &= ~(*data & (ALM_IRQ_FLAG_DISK | ALM_IRQ_FLAG_BTN));
        } else {
            *data = alm_bridge_irq_stat(s);
        }
        break;
    case ALM_BRIDGE_IRQ_ENABLE:
        if (write) {
            s->irq_enable = *data & ALM_IRQ_FLAGS;
        } else {
            *data = s->irq_enable;
        }
        break;
    case ALM_BRIDGE_DISK_SEC:
        alm_bridge_disk_reg(s, write, data, &s->disk_sec);
        break;
    case ALM_BRIDGE_DISK_BUF:
        alm_bridge_disk_reg(s, write, data, &s->disk_buf);
        break;
    case ALM_BRIDGE_DISK_CMD:
        if (!write) {
            *data = s->disk_cmd;
        } else if (!(s->disk_stat & ALM_DISK_FLAG_BUSY)) {
            alm_bridge_start_disk(s, *data);
        }
        break;
    case ALM_BRIDGE_DISK_STAT:
        ok = alm_bridge_read_only(write, data, s->disk_stat);
        break;
    case ALM_BRIDGE_DISK_SUM:
        if (!write) {
            *data = s->disk_sum;
        } else if (!(s->disk_stat & ALM_DISK_FLAG_BUSY)) {
            // the first sum after a read is the CPU's sum of what it has got
            if (s->disk_check && *data != s->disk_sum) {
                s->disk_stat |= ALM_DISK_FLAG_SUM;
            }
            s->disk_sum_given = !s->disk_check;
            s->disk_check = false;
            s->disk_sum = *data;
        }
        break;
    case ALM_BRIDGE_LOSE:
        if (write) {
            s->lose_cnt = *data;
        } else {
            *data = s->lose_cnt;
        }
        break;
    case ALM_BRIDGE_FLIP:
        if (write) {
            s->flip_cnt = *data;
        } else {
            *data = s->flip_cnt;
        }
        break;
    case ALM_BRIDGE_BTN_STAT:
        ok = alm_bridge_read_only(write, data,
                                  s->btn_down ? ALM_BTN_FLAG_DOWN : 0);
        break;
    case ALM_BRIDGE_BTN_COUNT:
        ok = alm_bridge_read_only(write, data, s->btn_count);
        break;
    default:
        return false;
    }
    alm_bridge_update(s);
    return ok;
}

/*
 * The bridge answers words alone: an access of another size fails in
 * QEMU's bus, as one that nothing answers, and so does an address that is
 * no register and a write to a register that is read only. A debugger's
 * access, which QEMU marks in `attrs`, fails as well, since it may change
 * a register: a read of the console's data takes a byte of the input.
 */
static MemTxResult alm_bridge_read(void *opaque, hwaddr addr, uint64_t *value,
                                   unsigned size, MemTxAttrs attrs)
{
    AlmBridgeState *s = opaque;
    uint32_t data = 0;

    if (attrs.debug || !alm_bridge_access(s, addr, false, &data)) {
        return MEMTX_ERROR;
    }
    *value = data;
    return MEMTX_OK;
}

static MemTxResult alm_bridge_write(void *opaque, hwaddr addr, uint64_t value,
                                    unsigned size, MemTxAttrs attrs)
{
    AlmBridgeState *s = opaque;
    uint32_t data = value;
    bool ok;

    if (attrs.debug) {
        return MEMTX_ERROR;
    }
    ok = alm_bridge_access(s, addr, true, &data);

    // out of lockstep no step follows: the console's frame is shown now
    if (!s->lockstep) {
        alm_screen_sync(&s->screen);
    }
    return ok ? MEMTX_OK : MEMTX_ERROR;
}

static const MemoryRegionOps alm_bridge_ops = {
    .read_with_attrs = alm_bridge_read,
    .write_with_attrs = alm_bridge_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 4,
    .valid.max_access_size = 4,
    .impl.min_access_size = 4,
    .impl.max_access_size = 4,
};

/* The Steps */

void alm_bridge_step(AlmBridgeState *s)
{
    s->time_us += ALM_US_PER_STEP;
    if ((s->disk_stat & ALM_DISK_FLAG_BUSY) && --s->disk_steps == 0) {
        alm_bridge_end_disk(s);
    }
    alm_screen_step(&s->screen);
}

/* Setup */

/* No device requests the line, no command runs, as `rp_init` of `asc.h`. */
static void alm_bridge_reset_hold(Object *obj, ResetType type)
{
    AlmBridgeState *s = ALM_BRIDGE(obj);

    s->scratch = 0;
    s->time_us = 0;
    s->con_in_pos = 0;
    s->con_in_cnt = 0;
    s->irq_stat = 0;
    s->irq_enable = 0;
    s->disk_sec = 0;
    s->disk_buf = 0;
    s->disk_cmd = 0;
    s->disk_stat = 0;
    s->disk_steps = 0;
    s->disk_sum = 0;
    s->disk_check = false;
    s->disk_sum_given = false;
    s->disk_write_checked = false;
    s->lose_cnt = 0;
    s->flip_cnt = 0;
    s->btn_down = false;
    s->btn_count = 0;
    timer_del(s->disk_timer);
    s->reset_ns = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    alm_screen_reset(&s->screen);
    alm_bridge_update(s);
}

static void alm_bridge_realize(DeviceState *dev, Error **errp)
{
    AlmBridgeState *s = ALM_BRIDGE(dev);
    uint64_t perm;

    if (s->blk) {
        perm = BLK_PERM_CONSISTENT_READ |
               (blk_supports_write_perm(s->blk) ? BLK_PERM_WRITE : 0);
        if (blk_set_perm(s->blk, perm, BLK_PERM_ALL, errp) < 0) {
            return;
        }
    }
    qemu_chr_fe_set_handlers(&s->chr, alm_bridge_can_receive,
                             alm_bridge_receive, NULL, NULL, s, NULL, true);
    s->disk_timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, alm_bridge_end_disk, s);
    s->screen.ram_size = s->ram_size;
    s->screen.lockstep = s->lockstep;
    alm_screen_init(&s->screen, dev);
}

static void alm_bridge_init(Object *obj)
{
    AlmBridgeState *s = ALM_BRIDGE(obj);

    memory_region_init_io(&s->mmio, obj, &alm_bridge_ops, s, "alm-bridge",
                          ALM_BRIDGE_SIZE);
    sysbus_init_mmio(SYS_BUS_DEVICE(obj), &s->mmio);
    sysbus_init_irq(SYS_BUS_DEVICE(obj), &s->irq);
    object_property_add_bool(obj, "button", alm_bridge_get_button_prop,
                             alm_bridge_set_button_prop);
}

static const Property alm_bridge_props[] = {
    DEFINE_PROP_CHR("chardev", AlmBridgeState, chr),
    DEFINE_PROP_DRIVE("drive", AlmBridgeState, blk),
    DEFINE_PROP_UINT32("ram-size", AlmBridgeState, ram_size, 0),
    DEFINE_PROP_BOOL("lockstep", AlmBridgeState, lockstep, false),
};

static void alm_bridge_class_init(ObjectClass *oc, const void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);
    ResettableClass *rc = RESETTABLE_CLASS(oc);

    dc->realize = alm_bridge_realize;
    device_class_set_props(dc, alm_bridge_props);
    rc->phases.hold = alm_bridge_reset_hold;
}

static const TypeInfo alm_bridge_info = {
    .name = TYPE_ALM_BRIDGE,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(AlmBridgeState),
    .instance_init = alm_bridge_init,
    .class_init = alm_bridge_class_init,
};

static void alm_bridge_register_types(void)
{
    type_register_static(&alm_bridge_info);
}

type_init(alm_bridge_register_types)

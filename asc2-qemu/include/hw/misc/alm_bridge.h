/*
 * The bridge of the Almurut II SoC, the RP2040 or RP2350 beside the chip, as
 * `rp_t` of `asc.h` has it: the registers at 0xFF0000 with the console, the
 * disk, the time, the button and the screen, on line 2 of the PIC. The bus
 * between the chip and the bridge is not modeled.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_ALM_BRIDGE_H
#define HW_MISC_ALM_BRIDGE_H

#include "chardev/char-fe.h"
#include "hw/core/sysbus.h"
#include "hw/misc/alm_screen.h"
#include "qemu/timer.h"

#define TYPE_ALM_BRIDGE "alm-bridge"
OBJECT_DECLARE_SIMPLE_TYPE(AlmBridgeState, ALM_BRIDGE)

#define ALM_BRIDGE_BASE     0x00ff0000
#define ALM_BRIDGE_SIZE     0x10000
#define ALM_BRIDGE_IRQ      2
#define ALM_BRIDGE_CON_SIZE 256 // console input bytes that the bridge holds

/*
 * The time of a disk command: RP_DISK_STEPS of `asc.h` in lockstep, as long
 * at the bridge's 8 us a step otherwise.
 */
#define ALM_BRIDGE_DISK_STEPS 16
#define ALM_BRIDGE_DISK_NS    (ALM_BRIDGE_DISK_STEPS * 8 * SCALE_US)

struct AlmBridgeState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;
    qemu_irq irq;
    CharFrontend chr;      // the console of the host
    BlockBackend *blk;     // the disk, or NULL
    uint32_t ram_size;     // the RAM from 0 that the disk reaches
    bool lockstep;         // time is counted in steps
    QEMUTimer *disk_timer; // the running command, when not in lockstep
    int64_t reset_ns;      // the virtual time of the reset

    uint32_t scratch;
    uint32_t time_us;    // microseconds since reset, in lockstep
    uint8_t con_in[ALM_BRIDGE_CON_SIZE]; // console input not taken yet
    uint32_t con_in_pos; // the oldest byte
    uint32_t con_in_cnt;
    uint32_t irq_stat;   // the D and B bits; C follows the input
    uint32_t irq_enable;
    uint32_t disk_sec;
    uint32_t disk_buf;
    uint32_t disk_cmd;   // the running command, 0 if none
    uint32_t disk_stat;
    uint32_t disk_steps; // steps until the running command ends
    uint32_t disk_sum;   // the sum of the last read, or the one the next write must have
    bool disk_check;     // the next sum written is the check of a read

    // A driver older than the sums gives none before a write, which is then written unchecked
    bool disk_sum_given;     // a sum for a write was written since the last command
    bool disk_write_checked; // the running write has such a sum to be checked
    uint32_t lose_cnt;   // read back only: no answer is lost in QEMU
    uint32_t flip_cnt;   // read back only: no bit is flipped in QEMU
    bool btn_down;
    uint32_t btn_count;  // presses since reset
    AlmScreen screen;

    /*
     * The machine hears each byte that the program writes to the console,
     * to find its prompts and the text of `until`, and each time a byte of
     * input is taken, to feed the next. NULL when nothing listens.
     */
    void (*console_out)(void *opaque, uint8_t byte);
    void (*console_room)(void *opaque);
    void *console_opaque;
};

/* One step of the bridge, as `rp_step` of `asc.h` takes it, in lockstep. */
void alm_bridge_step(AlmBridgeState *s);

/* Puts a byte of console input in the queue: false when it is full. */
bool alm_bridge_put_input(AlmBridgeState *s, uint8_t byte);

/* Presses or releases the button: a press counts and requests a line. */
void alm_bridge_set_button(AlmBridgeState *s, bool down);

#endif

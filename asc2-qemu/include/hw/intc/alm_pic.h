/*
 * The programmable interrupt controller of the Almurut II SoC, as `pic_t`
 * of `asc.h` has it: eight lines in, one line out to the CPU, two ports.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_INTC_ALM_PIC_H
#define HW_INTC_ALM_PIC_H

#include "hw/core/sysbus.h"

#define TYPE_ALM_PIC "alm-pic"
OBJECT_DECLARE_SIMPLE_TYPE(AlmPICState, ALM_PIC)

#define ALM_PIC_CMD   0x20 // the command port
#define ALM_PIC_DATA  0x21 // the data port
#define ALM_PIC_PORTS 2
#define ALM_PIC_LINES 8

/*
 * The lines that are levels, PIC_LEVEL_LINES of `asc.h`: such a line is
 * pending for as long as its device holds it. A request on any other line
 * latches in the request register.
 */
#define ALM_PIC_LEVEL_LINES 0x04

struct AlmPICState {
    SysBusDevice parent_obj;

    MemoryRegion io;
    qemu_irq out; // to the CPU: high while an unmasked line is pending

    uint8_t imr;     // the mask: a line with its bit set is not delivered
    uint8_t irr;     // the requests latched on the lines that are not levels
    uint8_t vec_off; // the vector of line 0
    uint8_t state;   // what a write of the data port sets, by the command
    uint8_t level;   // the level lines that their devices hold high
};

/*
 * Takes the request that `pic_deliver_irq` of `asc.h` delivers now: the
 * lowest pending line that is not masked. Its request is acknowledged and
 * its vector returned, or -1 when no line is pending.
 */
int alm_pic_acknowledge(AlmPICState *s);

#endif

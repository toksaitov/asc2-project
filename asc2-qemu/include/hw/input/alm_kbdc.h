/*
 * The keyboard controller of the Almurut II SoC, as `kbdc_t` of `asc.h` has
 * it, on line 1 of the PIC.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_INPUT_ALM_KBDC_H
#define HW_INPUT_ALM_KBDC_H

#include "hw/core/sysbus.h"
#include "qemu/fifo8.h"
#include "qemu/timer.h"
#include "ui/input.h"

#define TYPE_ALM_KBDC "alm-kbdc"
OBJECT_DECLARE_SIMPLE_TYPE(AlmKBDCState, ALM_KBDC)

#define ALM_KBDC_DATA  0x60 // the data port
#define ALM_KBDC_STAT  0x64 // the status port
#define ALM_KBDC_PORTS 5
#define ALM_KBDC_IRQ   1

/*
 * The bytes of the keys that QEMU's input layer sends, in scan code set 2,
 * wait here for the wire. One byte takes 11 bits of 80 us on the wire of a
 * PS/2 keyboard.
 */
#define ALM_KBDC_QUEUE   64
#define ALM_KBDC_BYTE_NS 880000

struct AlmKBDCState {
    SysBusDevice parent_obj;

    MemoryRegion io;
    qemu_irq irq;

    bool lockstep;             // the machine steps the controller once a turn
    Fifo8 keys;                // the bytes of the keys not yet on the wire
    QEMUTimer *timer;          // the end of the byte on the wire
    QemuInputHandlerState *hs; // QEMU's keys

    uint8_t scancode; // the last byte from the keyboard
    uint8_t status;   // KBDC_FLAG_WAITING and KBDC_FLAG_OVERRUN of `asc.h`
};

/*
 * One turn of the keyboard controller, as `kbdc_step` of `asc.h` takes it:
 * `byte` arrives when `has` is true. A byte of a key arrives in lockstep
 * at a turn with none from the machine once the last byte has been read.
 */
void alm_kbdc_step(AlmKBDCState *s, bool has, uint8_t byte);

#endif

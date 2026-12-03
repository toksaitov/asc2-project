/*
 * The screen of the bridge of the Almurut II SoC, as the fields `scr_...` of
 * `rp_t` in `asc.h` have it: 128 by 64 pixels, a bit each, with the frame
 * memory that a program draws into, the frame on its way, and what the
 * screen shows. While the screen is the console's, it draws what the CPU
 * prints as a terminal of 8 rows of 21 characters does.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_ALM_SCREEN_H
#define HW_MISC_ALM_SCREEN_H

#include "exec/hwaddr.h"
#include "qemu/timer.h"
#include "ui/console.h"

#define ALM_SCREEN_WIDTH  128   // pixels in a row
#define ALM_SCREEN_HEIGHT 64    // rows
#define ALM_SCREEN_SIZE   0x400 // the frame memory: 64 rows of 16 bytes
#define ALM_SCREEN_PICS   4     // pictures that a kernel names for a program

/* The registers, as offsets in the bridge's range */
#define ALM_SCREEN_STAT   0x3c   // B (Busy) while a frame is on its way
#define ALM_SCREEN_CMD    0x40   // the commands: show, clear, console
#define ALM_SCREEN_FRAMES 0x44   // frames that have reached the screen
#define ALM_SCREEN_CHAR   0x48   // draws a character
#define ALM_SCREEN_RECT   0x4c   // draws a rectangle
#define ALM_SCREEN_SRC    0x50   // the picture that the kernel draws next
#define ALM_SCREEN_BLIT   0x54   // draws a picture
#define ALM_SCREEN_PIC    0x58   // the start and next page of each picture
#define ALM_SCREEN_MOVE   0x78   // keeps the point where the next line starts
#define ALM_SCREEN_LINE   0x7c   // draws a lit line to a point, and keeps it
#define ALM_SCREEN_BASE   0x1000 // the frame memory, in the page of the user

/*
 * The time that a frame takes to the screen: RP_SCR_STEPS of `asc.h` in
 * lockstep, as long at the bridge's 8 us a step otherwise.
 */
#define ALM_SCREEN_STEPS   512
#define ALM_SCREEN_SEND_NS (ALM_SCREEN_STEPS * 8 * SCALE_US)

typedef struct AlmScreen {
    uint8_t scr[ALM_SCREEN_SIZE];     // frame memory
    uint8_t sent[ALM_SCREEN_SIZE];    // the frame on its way to the screen
    uint8_t shown[ALM_SCREEN_SIZE];   // what the screen shows
    uint32_t point;                   // where the next line starts
    uint32_t src;                     // the picture that the kernel draws next
    uint32_t pic[ALM_SCREEN_PICS][2]; // the start and the next page of each
    bool console;                     // the screen is the console's
    bool dirty;                       // the console has drawn since it was shown
    uint32_t con_row;                 // the console's cursor
    uint32_t con_col;
    uint32_t con_esc;                 // 1 after an escape byte, 2 after its '['
    uint32_t stat;
    uint32_t frames;                  // frames that have reached the screen
    uint32_t steps;                   // steps until the frame on its way arrives

    uint32_t ram_size; // a picture lies in RAM, from 0 to here
    bool lockstep;     // a frame takes steps, not time
    QEMUTimer *timer;  // the frame on its way, when not in lockstep
    QemuConsole *con;  // the window of the host
    bool redraw;       // what the screen shows has changed since it was drawn
} AlmScreen;

/* Creates the window of the screen for `dev`, and the timer of a frame. */
void alm_screen_init(AlmScreen *s, DeviceState *dev);

/* Everything dark, the screen the console's, as `rp_init` of `asc.h`. */
void alm_screen_reset(AlmScreen *s);

/*
 * An access of the register at `addr` of the bridge's range, one of the
 * screen's: `addr` is that of the kernel's register, also when `user` says
 * that the access came through its twin of the user page. False for an
 * address that is not the screen's or a write to a register that is read
 * only.
 */
bool alm_screen_access(AlmScreen *s, hwaddr addr, bool write, bool user,
                       uint32_t *data);

/* True for an address of the screen's in the bridge's range. */
bool alm_screen_owns(hwaddr addr);

/* Draws a byte that the CPU prints, when the screen is the console's. */
void alm_screen_put_console_byte(AlmScreen *s, uint8_t byte);

/*
 * One step of the screen, as the part of `rp_step` of `asc.h` for it: the
 * frame on its way arrives, and the console's frame is shown at once.
 */
void alm_screen_step(AlmScreen *s);

/* Shows the console's frame, if it has drawn: the end of a step. */
void alm_screen_sync(AlmScreen *s);

/*
 * Writes what the screen shows, as `-f` of asc_reftrace does: a line with
 * the number of frames, then a row of `#` and `.` for each row of pixels.
 */
int alm_screen_write_file(AlmScreen *s, const char *path);

#endif

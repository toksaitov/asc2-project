/*
    The memory and the devices that the bridge serves to the chip: RAM, the
    boot ROM, and the registers of the console, the disk, the clock, the
    push button, and the screen.

    `asc2-emulated/asc.h` defines them: the `rp_t` structure and the functions
    `bus_access`, `rp_access`, and `rp_access_reg`. This file does the same
    for two cores of a microcontroller, and `test/` compares the two on random
    requests. The names are the emulator's, except for the boot ROM: the SDK
    of the microcontroller has a `ROM_BASE` of its own.

    Core 1 answers the bus. It runs from RAM and may not call into the flash,
    so its functions here are inline and have no `switch`, no division, and no
    library call. Core 0 feeds the console and does the work of the disk. A
    field that both cores use has one core that writes it.
*/
#ifndef DEVICES_H
#define DEVICES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mem.h"

// The firmware forces its inline functions into the code of core 1 and orders
// the writes of the two cores; a test on another computer needs neither
#ifndef BRIDGE_INLINE
#define BRIDGE_INLINE static inline
#endif
// A function of core 1 that the firmware keeps in RAM once and calls, since
// a copy at each of its callers would not fit in the RAM of the RP2040
#ifndef BRIDGE_CALLED
#define BRIDGE_CALLED static
#endif
#ifndef BRIDGE_BARRIER
#define BRIDGE_BARRIER()
#endif
// The firmware keeps the tables of core 1 in RAM
#ifndef BRIDGE_TABLE
#define BRIDGE_TABLE static const
#endif

/* Physical Memory */

#define BOOT_ROM_BASE    0x800000   // physical address of the boot ROM
#define BOOT_ROM_SIZE    0x40000    // size of the boot ROM's range (256 KB); the bytes after an image are zeros
#define RP_BASE          0xFF0000   // physical address of the device registers
#define RP_SIZE          0x10000    // size of the range of the device registers
#define HIGH_BASE        0xFFFFF000 // physical address of the high page: the last page of the 32-bit physical address space, which starts with a little RAM
#define HIGH_SIZE        0x400      // amount of RAM at the start of the high page (1 KB)

/* The Keyboard Player */

// The bridge plays keys to the chip's keyboard input, with a rest between
// two bytes. The chip drops a byte that broke off when the keyboard's clock
// wire has stood still for 16384 chip clocks (the second revision) or 32768
// (the first), counted in steps of 256, and only then takes a start bit as
// a start bit. The rest is therefore a number of chip clocks above both,
// and never shorter than the time that a real keyboard leaves.
#define RP_KBD_GAP_MIN_US 2000  // shortest rest between two bytes of the keyboard
#ifndef RP_KBD_GAP_CLOCKS
#define RP_KBD_GAP_CLOCKS 36864 // chip clocks that the rest lasts at least
#endif

// Rest between two bytes of the keyboard in microseconds for a chip clock of `clock_hz`
static inline uint32_t rp_kbd_gap_us(uint32_t clock_hz)
{
    uint64_t gap_us = ((uint64_t) RP_KBD_GAP_CLOCKS * 1000000u + clock_hz - 1u) / clock_hz;

    return (gap_us < RP_KBD_GAP_MIN_US) ? RP_KBD_GAP_MIN_US : (uint32_t) gap_us;
}

/* Device Registers */

#define RP_ID_ADDR         0xFF0000      // read-only register with the bytes "ALM2"
#define RP_SCRATCH_ADDR    0xFF0004      // read-write register with no effect, to test the bus
#define RP_RAM_SIZE_ADDR   0xFF0008      // read-only register with the amount of RAM in bytes
#define RP_TIME_ADDR       0xFF000C      // read-only register with the number of microseconds since reset
#define RP_CON_STAT_ADDR   0xFF0010      // console's status register
#define RP_CON_DATA_ADDR   0xFF0014      // console's data register: a read takes the next input byte (0x100 if there is none), a write prints a byte
#define RP_IRQ_STAT_ADDR   0xFF0018      // devices that request an interrupt now; writing 1 to the disk's bit clears it
#define RP_IRQ_ENABLE_ADDR 0xFF001C      // devices that are allowed to raise the interrupt line
#define RP_DISK_SEC_ADDR   0xFF0020      // disk's sector number for the next command
#define RP_DISK_BUF_ADDR   0xFF0024      // physical address in RAM of a buffer of one sector for the next command
#define RP_DISK_CMD_ADDR   0xFF0028      // disk's command register: writing 1 reads the sector into the buffer, writing 2 writes the buffer to the sector
#define RP_DISK_STAT_ADDR  0xFF002C      // disk's status register
#define RP_LOSE_ADDR       0xFF0030      // test register: a write of n makes the bridge do the n-th access after this one and never answer it; reads as the number of accesses left
#define RP_BTN_STAT_ADDR   0xFF0034      // read-only register of the push button: bit 0 is set while the button is down
#define RP_BTN_COUNT_ADDR  0xFF0038      // read-only register with the number of presses of the button since reset
#define RP_SCR_STAT_ADDR   0xFF003C      // screen's status register
#define RP_SCR_CMD_ADDR    0xFF0040      // screen's command register: writing 1 shows the frame memory on the screen, writing 2 clears the frame memory
#define RP_SCR_FRAMES_ADDR 0xFF0044      // read-only register with the number of frames that have reached the screen since reset
#define RP_SCR_CHAR_ADDR   0xFF0048      // write-only register that draws one character into the frame memory: the character in bits 7:0, its column (0 to 20) in bits 15:8, and its row (0 to 7) in bits 23:16
#define RP_SCR_RECT_ADDR   0xFF004C      // write-only register that draws a rectangle into the frame memory: its left column in bits 6:0, its top row in bits 12:7, its width less 1 in bits 20:13, its height less 1 in bits 26:21, and the way to draw in bits 28:27
#define RP_SCR_SRC_ADDR    0xFF0050      // physical address in RAM of the picture that the next write to `RP_SCR_BLIT_ADDR` draws
#define RP_SCR_BLIT_ADDR   0xFF0054      // write-only register that draws the picture into the frame memory: the column of its left edge in bits 7:0 and the row of its top edge in bits 15:8, both signed, and the way to draw in bits 17:16
#define RP_SCR_PIC_ADDR    0xFF0058      // the first of eight registers that name four pictures for user programs: two registers for a picture, the physical address in RAM of the picture and the physical address of the page where it goes on if it does not end in its first page (0 if the pages lie one after the other)
#define RP_SCR_MOVE_ADDR   0xFF0078      // write-only register that keeps a point for the next line: x in bits 15:0 and y in bits 31:16, both signed
#define RP_SCR_LINE_ADDR   0xFF007C      // write-only register that draws a lit line from the point that was kept to this one, and keeps it
#define RP_DISK_SUM_ADDR   0xFF0080      // disk's sum register: the sum of a sector, which the CPU writes after each read and before each write for the bridge to compare with the sum of what it has sent or got
#define RP_FLIP_ADDR       0xFF0084      // test register: a write of n makes the bridge flip bit 0 of the value of the n-th access after this one, as a broken wire of the bus would; reads as the number of accesses left
#define RP_SCR_PICS        4             // number of these pictures
#define RP_USER_BASE       0xFF1000      // physical address of the page of the screen and the button, the only device page that takes accesses in user mode
#define RP_USER_SIZE       0x1000        // size of that page
#define RP_SCR_BASE        0xFF1000      // physical address of the frame memory of the screen
#define RP_USER_SCR_STAT_ADDR   0xFF1400 // registers in the user page that work as those above: the screen's status,
#define RP_USER_SCR_CMD_ADDR    0xFF1404 // its commands "show" and "clear",
#define RP_USER_SCR_FRAMES_ADDR 0xFF1408 // the number of frames,
#define RP_USER_SCR_CHAR_ADDR   0xFF140C // a character,
#define RP_USER_SCR_RECT_ADDR   0xFF1410 // a rectangle,
#define RP_USER_SCR_BLIT_ADDR   0xFF1414 // a picture, one of the four that the kernel has named, with its number in bits 19:18,
#define RP_USER_BTN_STAT_ADDR   0xFF1418 // the level of the button,
#define RP_USER_BTN_COUNT_ADDR  0xFF141C // the number of its presses,
#define RP_USER_TIME_ADDR       0xFF1420 // the clock in microseconds,
#define RP_USER_SCR_MOVE_ADDR   0xFF1424 // and the two registers of the lines: the point,
#define RP_USER_SCR_LINE_ADDR   0xFF1428 // and the line to it
#define RP_PAGE_SIZE       0x1000        // size of a page of the machine's virtual memory
#define RP_SCR_SIZE        0x400         // size of the frame memory: 64 rows of 16 bytes, a bit per pixel
#define RP_SCR_WIDTH       128           // pixels in a row of the screen
#define RP_SCR_HEIGHT      64            // rows of the screen
#define RP_SCR_CHAR_WIDTH  6             // pixels that a character takes in a row: five of its own and an empty one
#define RP_SCR_CHAR_HEIGHT 8             // rows that a character takes: seven of its own and an empty one
#define RP_SCR_POINT_MIN   (-512)        // the points of a line lie from here
#define RP_SCR_POINT_MAX   511           // to here
#define RP_SCR_COLS        21            // characters in a row of text
#define RP_SCR_ROWS        8             // rows of text

#define RP_ID              0x324d4c41 /* "ALM2" */
#define RP_CON_FLAG_INPUT  0b00000001
#define RP_CON_FLAG_OUTPUT 0b00000010
#define RP_CON_NO_DATA     0x100
#define RP_IRQ_FLAG_CON    0b00000001
#define RP_IRQ_FLAG_DISK   0b00000010
#define RP_IRQ_FLAG_BTN    0b00000100
#define RP_IRQ_FLAGS       (RP_IRQ_FLAG_CON | RP_IRQ_FLAG_DISK | RP_IRQ_FLAG_BTN)
#define RP_BTN_FLAG_DOWN   0b00000001
#define RP_SCR_FLAG_BUSY   0b00000001
#define RP_SCR_CMD_SHOW    1
#define RP_SCR_CMD_CLEAR   2
#define RP_SCR_CMD_CONSOLE 3
#define RP_SCR_DARK        0          // ways to draw: the pixels go dark,
#define RP_SCR_LIGHT       1          // they light up,
#define RP_SCR_FLIP        2          // each becomes its opposite,
#define RP_SCR_COPY        3          // or (a picture only) they become the pixels of the picture, lit and dark
#define RP_FONT_FIRST      0x20       // first and last character of the font; any other is drawn as a question mark
#define RP_FONT_LAST       0x7e
#define RP_DISK_CMD_READ   1
#define RP_DISK_CMD_WRITE  2
#define RP_DISK_FLAG_BUSY  0b00000001
#define RP_DISK_FLAG_ERROR 0b00000010
#define RP_DISK_FLAG_SUM   0b00000100
#define RP_DISK_SEC_SIZE   0x1000     // size of a disk sector in bytes

#define CON_IN_SIZE        256 // number of console input bytes that the bridge holds for the CPU
#define CON_OUT_SIZE       512 // number of console output bytes that the bridge holds for the terminal

// The characters of the screen: five columns each, the top pixel of a column in its bit 0
BRIDGE_TABLE uint8_t BRIDGE_FONT[RP_FONT_LAST - RP_FONT_FIRST + 1][RP_SCR_CHAR_WIDTH - 1] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7f, 0x14, 0x7f, 0x14}, {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62}, {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00},
    {0x00, 0x1c, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1c, 0x00}, {0x14, 0x08, 0x3e, 0x08, 0x14}, {0x08, 0x08, 0x3e, 0x08, 0x08}, {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31}, {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1e}, {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00}, {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14}, {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06},
    {0x32, 0x49, 0x79, 0x41, 0x3e}, {0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22}, {0x7f, 0x41, 0x41, 0x22, 0x1c}, {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a},
    {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40}, {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01}, {0x3f, 0x40, 0x40, 0x40, 0x3f}, {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x00}, {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x7f, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04}, {0x40, 0x40, 0x40, 0x40, 0x40},
    {0x00, 0x01, 0x02, 0x04, 0x00}, {0x20, 0x54, 0x54, 0x54, 0x78}, {0x7f, 0x48, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x20}, {0x38, 0x44, 0x44, 0x48, 0x7f}, {0x38, 0x54, 0x54, 0x54, 0x18}, {0x08, 0x7e, 0x09, 0x01, 0x02}, {0x0c, 0x52, 0x52, 0x52, 0x3e},
    {0x7f, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7d, 0x40, 0x00}, {0x20, 0x40, 0x44, 0x3d, 0x00}, {0x7f, 0x10, 0x28, 0x44, 0x00}, {0x00, 0x41, 0x7f, 0x40, 0x00}, {0x7c, 0x04, 0x18, 0x04, 0x78}, {0x7c, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38},
    {0x7c, 0x14, 0x14, 0x14, 0x08}, {0x08, 0x14, 0x14, 0x18, 0x7c}, {0x7c, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x20}, {0x04, 0x3f, 0x44, 0x40, 0x20}, {0x3c, 0x40, 0x40, 0x20, 0x7c}, {0x1c, 0x20, 0x40, 0x20, 0x1c}, {0x3c, 0x40, 0x30, 0x40, 0x3c},
    {0x44, 0x28, 0x10, 0x28, 0x44}, {0x0c, 0x50, 0x50, 0x50, 0x3c}, {0x44, 0x64, 0x54, 0x4c, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00}, {0x00, 0x00, 0x7f, 0x00, 0x00}, {0x00, 0x41, 0x36, 0x08, 0x00}, {0x08, 0x04, 0x08, 0x10, 0x08},
};

/* Header of a Request and Answers of the Bus */

#define HDR_WRITE          0b10000000 // the request is a write
#define HDR_NEXT           0b01000000 // a fetch of "the next word", which carries no address
#define HDR_SIZE_SHIFT     4          // two bits: the number of bytes is 1 shifted left by them
#define HDR_SIZE_MASK      0b11
#define HDR_FETCH          0b00001000 // the read is an instruction fetch
#define HDR_KERNEL         0b00000100 // the CPU is in kernel mode
#define HDR_OWN            0b00000010 // (only from an FPGA between) the FPGA's own request, which `paired.h` lists
#define HDR_SEQ            0b00000001 // sequence bit, which changes with every new request

#define BUS_STAT_OK         0 // the access was done
#define BUS_STAT_ERROR      1 // nothing answers at the address, or the device there refuses this kind of access
#define BUS_STAT_PROTECTION 2 // the address is for kernel mode only, or it holds no instructions and the access is a fetch
#define BUS_STAT_MISALIGNED 3 // the address is not a multiple of the access size
#define BUS_STAT_BAD_NEXT   4 // "the next word" was asked for with no earlier fetch to continue
#define BUS_STAT_STAGE      6 // (only to an FPGA between) the words of a picture are in the FPGA's memory: it brings them and asks again

/* Pictures in the FPGA's Memory */

#define PIC_WORDS_MAX      (1 + (RP_SCR_WIDTH / 32) * RP_SCR_HEIGHT) // words of the largest picture: word 0 and 64 rows of 4 words
#define PIC_NONE           0 // no picture is staged
#define PIC_WORD0          1 // the FPGA brings word 0, which tells the size
#define PIC_RUNS           2 // the FPGA brings the runs of words that lie in its memory

/* Device */

typedef struct bridge
{
    uint32_t ram_size; // bytes of RAM at address 0: `mem_size()`, or 8 MB with an FPGA between
    uint32_t ram_low;  // bytes of RAM at address 0 that the bridge keeps; an FPGA between keeps the rest
    uint8_t *rom;      // image of the boot ROM
    uint8_t *high;     // `HIGH_SIZE` bytes of the RAM in the high page
    uint32_t rom_len;  // number of bytes in `rom`, a multiple of 4; the rest of the ROM's range reads as zeros

    /* Written by core 1 */

    uint32_t scratch;    // value of the scratch register
    uint32_t irq_enable; // devices that are allowed to raise the interrupt line

    uint32_t disk_sec; // sector number for the next command
    uint32_t disk_buf; // physical address of the buffer for the next command
    uint32_t disk_cmd; // last command written

    /*
        The sums of the sectors, as the emulator's `asc.h` tells: the CPU
        writes the sum of each sector that it has got by a read, and of each
        that it is about to write. Core 0 sets `disk_sum` at the end of a
        read, while core 1 leaves the disk's registers alone.
    */
    volatile uint32_t disk_sum; // value of the sum register: the sum of the sector of the last read, or the sum that the next write must have
    bool disk_check;            // the last command was a read, and the CPU has not yet written its sum
    bool disk_sum_given;        // the CPU has written a sum for a write since the last command
    bool disk_write_checked;    // the waiting write has such a sum; a driver older than the sums gives none
    bool disk_sum_bad;          // the CPU's sum of the last read differed from the sum of the sector sent
    uint32_t read_sum_errors;   // number of reads whose sums differed
    uint32_t read_sum_time_us;  // when the last of them was found, in microseconds since the chip's reset
    uint32_t read_sum_sec;      // its sector

    volatile uint32_t disk_started; // number of commands started; the disk is busy while it differs from `disk_done`
    uint32_t disk_irq_seen;         // value of `disk_done` when the CPU last cleared the disk's interrupt request

    uint32_t fetch_addr; // physical address after the last instruction fetch, where a fetch of "the next word" reads
    bool fetch_valid;    // there was such a fetch, and it has succeeded
    uint32_t lose_cnt;   // number of accesses until the one whose answer gets lost (0 if none is planned)
    uint32_t flip_cnt;   // number of accesses until the one whose value gets bit 0 flipped (0 if none is planned)

    uint32_t btn_irq_seen;            // value of `btn_count` when the CPU last cleared the button's interrupt request
    uint32_t scr_point;               // the point that the next line starts at, as `RP_SCR_MOVE_ADDR` takes it
    uint32_t scr_src;                 // physical address of the picture for the next write to `RP_SCR_BLIT_ADDR`
    uint32_t scr_pic[RP_SCR_PICS][2]; // the pictures for user programs: the address of the start, and of the page where it goes on

#ifdef BRIDGE_PAIRED
    /*
        A picture with words at or above `ram_low` is in the FPGA's memory.
        The blit answers STAGE with the picture's number, the FPGA brings
        the words into `pic_stage`, and the same request, sent again by the
        FPGA, draws the picture. `server.h` takes the words.
    */
    uint32_t pic_state;  // `PIC_NONE`, `PIC_WORD0` or `PIC_RUNS`
    uint32_t pic_number; // number of the picture, 1 to 255
    uint32_t pic_hdr;    // the request of the blit: its header, register and value
    uint32_t pic_addr;
    uint32_t pic_value;
    uint32_t pic_src;    // the picture's address, and the page where it goes on
    uint32_t pic_next;
    uint32_t pic_answer; // the word of the answer STAGE: the number in bits 31:24, then the address of word 0, or all ones when the runs are known
    uint32_t pic_words;  // number of words of the picture, 0 if word 0 is not a picture's
    uint32_t pic_runs;   // runs of words that the FPGA brings, 0 to 2
    uint32_t pic_run[2][2]; // a run's address, and its number of words in bits 31:16 with its place in the stage in bytes in bits 15:0
    uint32_t pic_have[(PIC_WORDS_MAX + 31) / 32]; // the words of the stage that have come, a bit for each
    uint32_t pic_stage[PIC_WORDS_MAX];
#endif

    /*
        The screen is the console's until a program draws: every byte that
        the CPU prints is drawn into the frame memory as a terminal does,
        and core 0 shows the frame memory by itself when `scr_drawn` has
        changed. The emulator's `asc.h` tells the rules.
    */
    volatile uint32_t scr_console; // the screen is the console's
    volatile uint32_t scr_drawn;   // number of times that the console has drawn
    uint32_t con_row;              // place of the console's cursor
    uint32_t con_col;
    uint32_t con_esc;              // the console is inside an escape sequence: 1 after the escape byte, 2 after the bracket

    uint32_t scr[RP_SCR_SIZE / 4];      // frame memory, in words with the low byte first
    uint32_t scr_sent[RP_SCR_SIZE / 4]; // the copy of the frame memory that the last command "show" has taken; core 0 reads it while the screen is busy
    volatile uint32_t scr_started;      // number of commands "show" taken; the screen is busy while it differs from `scr_done`

    volatile uint32_t con_in_taken; // number of input bytes that the CPU has taken
    volatile uint32_t con_out_put;  // number of output bytes that the CPU has printed
    volatile uint32_t con_out_lost; // number of output bytes dropped because nobody took the earlier ones

    /* Written by core 0 */

    volatile uint32_t disk_done;     // number of commands finished
    volatile uint32_t disk_end_stat; // status of the last finished command: 0, `RP_DISK_FLAG_ERROR`, or that and `RP_DISK_FLAG_SUM`
    volatile uint32_t con_in_put;    // number of input bytes typed
    volatile uint32_t con_out_taken; // number of output bytes sent to the terminal
    volatile uint32_t btn_down;      // the button is down
    volatile uint32_t btn_count;     // number of presses
    volatile uint32_t scr_done;      // number of frames that have reached the screen
    bool is_poke_free;               // the CPU is held between two instructions, so the monitor may write all of RAM

    uint8_t con_in[CON_IN_SIZE];   // input bytes, at the index of their number modulo the size
    uint8_t con_out[CON_OUT_SIZE]; // output bytes, the same way
} bridge_t;

/* Initialization Functions */

// Puts the devices into their state after a reset of the chip. RAM and the
// ROM image are kept. Core 1 must not run meanwhile.
static inline void bridge_reset(bridge_t *b)
{
    b->scratch = 0;
    b->irq_enable = 0; // no device raises the interrupt line at boot

    b->disk_sec = 0;
    b->disk_buf = 0;
    b->disk_cmd = 0;
    b->disk_started = 0;
    b->disk_irq_seen = 0;
    b->disk_done = 0;
    b->disk_end_stat = 0;
    b->disk_sum = 0;
    b->disk_check = false;
    b->disk_sum_given = false;
    b->disk_write_checked = false;
    b->disk_sum_bad = false;
    b->read_sum_errors = 0;
    b->read_sum_time_us = 0;
    b->read_sum_sec = 0;

    b->fetch_addr = 0;
    b->fetch_valid = false;
    b->lose_cnt = 0;
    b->flip_cnt = 0;

    b->btn_irq_seen = 0;
    b->scr_point = 0;
    b->scr_src = 0;
    for (uint32_t i = 0; i < RP_SCR_PICS; ++i) {
        b->scr_pic[i][0] = 0;
        b->scr_pic[i][1] = 0;
    }
#ifdef BRIDGE_PAIRED
    b->pic_state = PIC_NONE;
#endif
    b->scr_console = 1;              // the console draws until a program does
    b->scr_drawn = b->scr_drawn + 1; // core 0 shows the empty console
    b->con_row = 0;
    b->con_col = 0;
    b->con_esc = 0;
    b->btn_down = 0;
    b->btn_count = 0;

    for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) { // the frame memory is dark at boot
        b->scr[i] = 0;
        b->scr_sent[i] = 0;
    }
    b->scr_started = 0;
    b->scr_done = 0;

    b->con_in_put = 0;
    b->con_in_taken = 0;
    b->con_out_put = 0;
    b->con_out_taken = 0;
    b->con_out_lost = 0;

    b->is_poke_free = false;
}

/* The Monitor */

/*
    Core 0: the monitor writes the FPGA's memory, at or above `ram_low`,
    only while the CPU is held between two instructions, so that no
    request of the CPU is on its way there. The debug port tells it, in
    its bit `at_rest`, once STOP is high; `is_read` says that the reading
    is the chip's, from a port with its wires and not locked.
*/
static inline void bridge_monitor_stopped(bridge_t *b, bool is_read, uint32_t at_rest, bool is_stop_held)
{
    b->is_poke_free = is_read && at_rest != 0 && is_stop_held;
}

// Core 0: the CPU goes on, or the chip is reset
static inline void bridge_monitor_resume(bridge_t *b)
{
    b->is_poke_free = false;
}

// Core 0: tells whether the monitor may write the word at `addr` of RAM
static inline bool bridge_monitor_may_poke(const bridge_t *b, uint32_t addr)
{
    if (addr < b->ram_low) {
        return true;
    }

    return addr < b->ram_size && b->is_poke_free;
}

/* Console */

// Core 0: gives the CPU a typed byte. Returns false if the queue is full; the
// sender has to wait and try again.
static inline bool bridge_put_con_input(bridge_t *b, uint8_t byte)
{
    uint32_t put = b->con_in_put;
    if (put - b->con_in_taken == CON_IN_SIZE) {
        return false;
    }

    b->con_in[put % CON_IN_SIZE] = byte;
    BRIDGE_BARRIER();
    b->con_in_put = put + 1;

    return true;
}

// Core 0: takes a byte that the CPU has printed. Returns false if there is none.
static inline bool bridge_take_con_output(bridge_t *b, uint8_t *byte)
{
    uint32_t taken = b->con_out_taken;
    if (taken == b->con_out_put) {
        return false;
    }

    *byte = b->con_out[taken % CON_OUT_SIZE];
    BRIDGE_BARRIER();
    b->con_out_taken = taken + 1;

    return true;
}

/* Disk */

// Core 0: tells whether a command is waiting for its work.
static inline bool bridge_disk_is_busy(bridge_t *b)
{
    return b->disk_started != b->disk_done;
}

// Core 0: tells whether the waiting command names a sector of the disk and a
// buffer in RAM. A running command keeps its registers.
static inline bool bridge_disk_is_valid(bridge_t *b, uint32_t disk_secs)
{
    return (b->disk_cmd == RP_DISK_CMD_READ || b->disk_cmd == RP_DISK_CMD_WRITE) &&
           b->disk_sec < disk_secs &&
           b->disk_buf % 4 == 0 &&
           b->disk_buf <= b->ram_size - RP_DISK_SEC_SIZE;
}

// Returns the sum of a sector at `sec`: the sum of its words, each taken as
// little-endian, modulo 2^32.
static inline uint32_t bridge_disk_sum(const uint8_t *sec)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; i += 4) {
        sum += (uint32_t) sec[i] | ((uint32_t) sec[i + 1] << 8) | ((uint32_t) sec[i + 2] << 16) | ((uint32_t) sec[i + 3] << 24);
    }

    return sum;
}

// Core 0: tells whether the buffer of the waiting write has the sum that the
// CPU has given for it.
static inline bool bridge_disk_has_sum(bridge_t *b)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; i += 4) {
        sum += mem_read(b->disk_buf + i, 4);
    }

    return sum == b->disk_sum;
}

// Core 0: tells whether the waiting write may write its sector: its buffer
// has the sum that the CPU has given, or the CPU has given none, as a driver
// older than the sums does.
static inline bool bridge_disk_write_ok(bridge_t *b)
{
    return !b->disk_write_checked || bridge_disk_has_sum(b);
}

// Core 0: ends the waiting command, which requests an interrupt. `stat` is
// the status that it ends with, and `sum` the sum of the sector that a read
// has sent.
static inline void bridge_disk_finish(bridge_t *b, uint32_t stat, uint32_t sum)
{
    if (stat == 0 && b->disk_cmd == RP_DISK_CMD_READ) {
        b->disk_sum = sum;
    }
    b->disk_end_stat = stat;
    BRIDGE_BARRIER();
    b->disk_done = b->disk_done + 1;
}

/* Button and Screen */

// Changes the pixels of a word of the frame memory that `bits` names in one
// of the ways to draw. `cover` names the pixels that the way "copy" sets.
BRIDGE_INLINE void bridge_draw_word(uint32_t *word, uint32_t bits, uint32_t cover, uint32_t mode)
{
    if (mode == RP_SCR_DARK) {
        *word &= ~bits;
    } else if (mode == RP_SCR_LIGHT) {
        *word |= bits;
    } else if (mode == RP_SCR_FLIP) {
        *word ^= bits;
    } else {
        *word = (*word & ~cover) | bits;
    }
}

/*
    Draws up to 32 pixels of a row of the frame memory: `bits` are the pixels
    and `cover` the places that belong to the picture, bit 0 at the column
    `x`, which may lie left of the screen. Core 1 has no 64-bit shifts, so
    the two words that the pixels may reach are worked out one by one.
*/
BRIDGE_INLINE void bridge_draw_bits(uint32_t *row, int32_t x, uint32_t bits, uint32_t cover, uint32_t mode)
{
    if (x <= -32 || x >= RP_SCR_WIDTH) {
        return;
    }
    if (x < 0) {
        bits >>= (uint32_t) -x;
        cover >>= (uint32_t) -x;
        x = 0;
    }

    uint32_t index = (uint32_t) x >> 5;
    uint32_t shift = (uint32_t) x & 31;
    bridge_draw_word(row + index, bits << shift, cover << shift, mode);
    if (shift != 0 && index + 1 < RP_SCR_WIDTH / 32) {
        bridge_draw_word(row + index + 1, bits >> (32 - shift), cover >> (32 - shift), mode);
    }
}

// Draws a rectangle into the frame memory. The way "copy" has no meaning
// for a rectangle and draws nothing. The pixels that the rectangle covers in
// each of the four words of a row are worked out once, and every row then
// changes its four words with them, so that a rectangle takes the same time
// wherever its left edge lies. Core 1 calls it, as it does the picture below:
// a rectangle of the whole screen must end well within the 110 us that the
// bus gives a request at 37.5 MHz.
_Static_assert(RP_SCR_WIDTH == 128, "a row of the screen is four words");
BRIDGE_CALLED void bridge_draw_rect(uint32_t *scr, uint32_t value)
{
    uint32_t left   = value & 0x7f;
    uint32_t top    = (value >> 7) & 0x3f;
    uint32_t width  = ((value >> 13) & 0xff) + 1;
    uint32_t height = ((value >> 21) & 0x3f) + 1;
    uint32_t mode   = (value >> 27) & 0x3;
    if (mode == RP_SCR_COPY) {
        return;
    }
    if (width > RP_SCR_WIDTH - left) {
        width = RP_SCR_WIDTH - left;
    }
    if (height > RP_SCR_HEIGHT - top) {
        height = RP_SCR_HEIGHT - top;
    }

    // The pixels of each word of a row, bit 0 at the word's first column
    uint32_t right = left + width;
    uint32_t mask[4];
    for (uint32_t w = 0; w < 4; ++w) {
        uint32_t lo = w * 32;
        uint32_t from = left > lo ? left : lo;
        uint32_t to = right < lo + 32 ? right : lo + 32;
        if (from >= to) {
            mask[w] = 0;
        } else {
            uint32_t cnt = to - from;
            mask[w] = (cnt == 32 ? 0xffffffffu : (1u << cnt) - 1) << (from - lo);
        }
    }

    uint32_t m0 = mask[0], m1 = mask[1], m2 = mask[2], m3 = mask[3];
    uint32_t *row = scr + top * 4;
    uint32_t *end = row + height * 4;
    if (mode == RP_SCR_DARK) {
        for (; row != end; row += 4) {
            row[0] &= ~m0;
            row[1] &= ~m1;
            row[2] &= ~m2;
            row[3] &= ~m3;
        }
    } else if (mode == RP_SCR_LIGHT) {
        for (; row != end; row += 4) {
            row[0] |= m0;
            row[1] |= m1;
            row[2] |= m2;
            row[3] |= m3;
        }
    } else {
        for (; row != end; row += 4) {
            row[0] ^= m0;
            row[1] ^= m1;
            row[2] ^= m2;
            row[3] ^= m3;
        }
    }
}

/*
    Draws a lit line into the frame memory, from the point `from` to the point
    `to`, with both ends; see `rp_draw_line` of the emulator. A line with an
    end outside of the points of a line draws nothing.
*/
BRIDGE_INLINE void bridge_draw_line(uint32_t *scr, uint32_t from, uint32_t to)
{
    int32_t x0 = (int16_t) (from & 0xffff);
    int32_t y0 = (int16_t) (from >> 16);
    int32_t x1 = (int16_t) (to & 0xffff);
    int32_t y1 = (int16_t) (to >> 16);
    if (x0 < RP_SCR_POINT_MIN || x0 > RP_SCR_POINT_MAX || y0 < RP_SCR_POINT_MIN || y0 > RP_SCR_POINT_MAX ||
        x1 < RP_SCR_POINT_MIN || x1 > RP_SCR_POINT_MAX || y1 < RP_SCR_POINT_MIN || y1 > RP_SCR_POINT_MAX) {
        return;
    }

    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int32_t step_x = x1 > x0 ? 1 : -1;
    int32_t step_y = y1 > y0 ? 1 : -1;
    int32_t error = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < RP_SCR_WIDTH && y0 >= 0 && y0 < RP_SCR_HEIGHT) {
            scr[y0 * (RP_SCR_WIDTH / 32) + (x0 >> 5)] |= 1u << (x0 & 31);
        }
        if (x0 == x1 && y0 == y1) {
            return;
        }
        int32_t twice = 2 * error;
        if (twice >= dy) {
            error += dy;
            x0 += step_x;
        }
        if (twice <= dx) {
            error += dx;
            y0 += step_y;
        }
    }
}

// Returns the physical address of the word `index` of a picture that starts
// at `src` and goes on, after the end of its first page, at `next` (0 if the
// pages lie one after the other).
BRIDGE_INLINE uint32_t bridge_get_picture_addr(uint32_t src, uint32_t next, uint32_t index)
{
    uint32_t in_page = (src & (RP_PAGE_SIZE - 1)) + index * 4;

    return (next != 0 && in_page >= RP_PAGE_SIZE) ? next + (in_page - RP_PAGE_SIZE) : src + index * 4;
}

// Returns the number of words of a picture whose word 0 is `first`, or 0 if
// it is empty or larger than the screen
BRIDGE_INLINE uint32_t bridge_get_picture_words(uint32_t first)
{
    uint32_t width  = first & 0xffff;
    uint32_t height = first >> 16;
    if (width == 0 || width > RP_SCR_WIDTH || height == 0 || height > RP_SCR_HEIGHT) {
        return 0;
    }

    return 1 + ((width + 31) >> 5) * height;
}

// Returns the word `index` of a picture: from `stage` if it is not NULL,
// else from RAM
BRIDGE_INLINE uint32_t bridge_get_picture_word(const uint32_t *stage, uint32_t src, uint32_t next, uint32_t index)
{
    if (stage != NULL) {
        return stage[index];
    }

    return mem_read(bridge_get_picture_addr(src, next, index), 4);
}

// Tells whether a picture at `src`, which goes on at `next`, lies in RAM by
// its addresses
BRIDGE_INLINE bool bridge_picture_is_in_ram(uint32_t ram_size, uint32_t src, uint32_t next)
{
    if ((src & 3) != 0 || src > ram_size - 4) {
        return false;
    }
    if (next != 0 && ((next & (RP_PAGE_SIZE - 1)) != 0 || next > ram_size - RP_PAGE_SIZE)) {
        return false;
    }

    return true;
}

// Draws the picture at the physical address `src` into the frame memory;
// `next` is the address of the page where the picture goes on, or 0. A
// picture that is not whole in RAM, whose address is not a multiple of 4,
// or that is empty or larger than the screen draws nothing. The words come
// from RAM, or from `stage` when the FPGA between has brought them there.
// Core 1 calls it, so that its loop has registers of its own: inlined in the
// server, a blit of 128 x 64 from RAM took 252 us of the 161 that the FPGA
// between gives a forward.
BRIDGE_CALLED void bridge_draw_picture(uint32_t *scr, uint32_t ram_size, uint32_t src, uint32_t next, uint32_t value,
                                       const uint32_t *stage)
{
    int32_t left  = (int8_t) (value & 0xff);
    int32_t top   = (int8_t) ((value >> 8) & 0xff);
    uint32_t mode = (value >> 16) & 0x3;

    if (!bridge_picture_is_in_ram(ram_size, src, next)) {
        return;
    }
    uint32_t first = bridge_get_picture_word(stage, src, next, 0);
    uint32_t width  = first & 0xffff;
    uint32_t height = first >> 16;
    uint32_t row_words = (width + 31) >> 5;
    if (width == 0 || width > RP_SCR_WIDTH || height == 0 || height > RP_SCR_HEIGHT ||
        (next == 0 && row_words * 4 * height > ram_size - 4 - src)) {
        return;
    }

    uint32_t index = 1;
    for (uint32_t j = 0; j < height; ++j, index += row_words) {
        int32_t y = top + (int32_t) j;
        if (y < 0 || y >= RP_SCR_HEIGHT) {
            continue;
        }
        uint32_t *row = scr + (uint32_t) y * (RP_SCR_WIDTH / 32);
        uint32_t rest = width;
        for (uint32_t k = 0; k < row_words; ++k) {
            uint32_t cnt = rest < 32 ? rest : 32;
            uint32_t cover = cnt == 32 ? 0xffffffffu : (1u << cnt) - 1;
            bridge_draw_bits(row, left + (int32_t) (k * 32), bridge_get_picture_word(stage, src, next, index + k) & cover, cover, mode);
            rest -= cnt;
        }
    }
}

#ifndef BRIDGE_PAIRED
// Core 1: a blit of the picture at `src`, which goes on at `next`. With no
// FPGA between, the bridge has all of RAM.
BRIDGE_INLINE uint8_t bridge_blit(bridge_t *b, uint8_t hdr, uint32_t addr, uint32_t src, uint32_t next, uint32_t *data)
{
    (void) hdr;
    (void) addr;
    bridge_draw_picture(b->scr, b->ram_size, src, next, *data, NULL);

    return BUS_STAT_OK;
}
#else
/*
    Pictures in the FPGA's memory. With an FPGA between, RAM from `ram_low`
    up is the FPGA's, and the bridge cannot read it. A blit of a picture
    with a word there answers STAGE, and the FPGA brings the words into
    `pic_stage`: word 0 first if it is the FPGA's, since it tells the size,
    then the runs of the FPGA's words. `ram_low` is a multiple of a page, so
    each of the two pages of a picture is wholly on one side, and there are
    at most two runs. The FPGA then sends the blit again, and it draws from
    the stage. The answer's word holds the picture's number in bits 31:24,
    and the address of word 0, or all ones when the runs are known.
*/

// Tells whether one of the first `words` words of a picture lies at or
// above `ram_low`. The words lie in two pieces at most, the rest of the
// first page and the start of the page where the picture goes on, each at
// rising addresses, so the last word of each piece tells: a blit must not
// spend 256 tests of its forward's time on it.
BRIDGE_INLINE bool bridge_picture_is_far(bridge_t *b, uint32_t src, uint32_t next, uint32_t words)
{
    if (words == 0) {
        return false;
    }
    uint32_t in_first = words; // words in the first page
    if (next != 0) {
        uint32_t room = (RP_PAGE_SIZE - (src & (RP_PAGE_SIZE - 1)) + 3) / 4;
        in_first = room < words ? room : words;
    }

    return bridge_get_picture_addr(src, next, in_first - 1) >= b->ram_low ||
           bridge_get_picture_addr(src, next, words - 1) >= b->ram_low;
}

// Core 1: notes that `cnt` words of the stage from word `first` on have
// come, a run of bits in each of at most three words of `pic_have`
BRIDGE_INLINE void bridge_stage_take(bridge_t *b, uint32_t first, uint32_t cnt)
{
    uint32_t end = first + cnt;
    for (uint32_t i = first; i < end; i = (i | 31) + 1) {
        uint32_t last = end - 1 < (i | 31) ? end - 1 : (i | 31);
        b->pic_have[i >> 5] |= (0xffffffffu >> (31 - (last & 31))) & (0xffffffffu << (i & 31));
    }
}

// Core 1: notes the `cnt` words of the stage from word `first` on, which
// lie in RAM from `addr` on: takes those below `ram_low` and makes a run of
// the others, or adds them to the last run when they follow it in RAM
BRIDGE_INLINE void bridge_stage_piece(bridge_t *b, uint32_t first, uint32_t cnt, uint32_t addr)
{
    uint32_t near = addr >= b->ram_low ? 0 : (b->ram_low - addr + 3) / 4;
    near = near < cnt ? near : cnt;
    for (uint32_t i = 0; i < near; ++i) {
        b->pic_stage[first + i] = mem_read(addr + 4 * i, 4);
    }
    bridge_stage_take(b, first, near);

    uint32_t far = cnt - near;
    uint32_t far_addr = addr + 4 * near;
    if (far == 0) {
        return;
    }
    uint32_t *last = b->pic_run[b->pic_runs > 0 ? b->pic_runs - 1 : 0];
    if (b->pic_runs > 0 && far_addr == last[0] + 4 * (last[1] >> 16)) {
        last[1] += far << 16;
    } else {
        b->pic_run[b->pic_runs][0] = far_addr;
        b->pic_run[b->pic_runs][1] = (far << 16) | (4 * (first + near));
        ++b->pic_runs;
    }
}

// Core 1: word 0 is in the stage. Takes the words below `ram_low` and notes
// the runs of the others. A picture that does not fit in RAM gets no words.
// The words after word 0 lie in two pieces of RAM at most, the rest of the
// first page and the start of the page where the picture goes on, and each
// piece is the bridge's, the FPGA's, or the bridge's and then the FPGA's.
BRIDGE_INLINE void bridge_stage_runs(bridge_t *b)
{
    b->pic_words = bridge_get_picture_words(b->pic_stage[0]);
    if (b->pic_next == 0 && (b->pic_words - 1) * 4 > b->ram_size - 4 - b->pic_src) {
        b->pic_words = 0;
    }

    b->pic_runs = 0;
    uint32_t in_first = b->pic_words; // words in the first page, word 0 among them
    if (b->pic_next != 0) {
        uint32_t room = (RP_PAGE_SIZE - (b->pic_src & (RP_PAGE_SIZE - 1)) + 3) / 4;
        in_first = room < b->pic_words ? room : b->pic_words;
    }
    if (in_first > 1) {
        bridge_stage_piece(b, 1, in_first - 1, b->pic_src + 4);
    }
    if (b->pic_words > in_first) {
        bridge_stage_piece(b, in_first, b->pic_words - in_first, bridge_get_picture_addr(b->pic_src, b->pic_next, in_first));
    }
    b->pic_state = PIC_RUNS;
}

// Tells whether every word of the staged picture has come
BRIDGE_INLINE bool bridge_stage_is_whole(bridge_t *b)
{
    for (uint32_t i = 0; i < b->pic_words; ++i) {
        if ((b->pic_have[i >> 5] & (1u << (i & 31))) == 0) {
            return false;
        }
    }

    return true;
}

// Core 1: a blit of the picture at `src`, which goes on at `next`, by the
// request with the header `hdr` to the register `addr`. A picture with a
// word at or above `ram_low` answers STAGE until the FPGA has brought its
// words, and the same request then draws it.
BRIDGE_INLINE uint8_t bridge_blit(bridge_t *b, uint8_t hdr, uint32_t addr, uint32_t src, uint32_t next, uint32_t *data)
{
    uint32_t value = *data;
    const uint32_t *stage = NULL;
    bool is_far = false;
    if (b->pic_state != PIC_NONE && hdr == b->pic_hdr && addr == b->pic_addr && value == b->pic_value) {
        // The FPGA sends the blit again: it draws from the stage when all the words have come
        if (b->pic_state != PIC_RUNS || !bridge_stage_is_whole(b)) {
            *data = b->pic_answer;
            return BUS_STAT_STAGE;
        }
        stage = b->pic_stage;
        src = b->pic_src;
        next = b->pic_next;
    } else if (b->ram_low < b->ram_size && bridge_picture_is_in_ram(b->ram_size, src, next)) {
        is_far = src >= b->ram_low || bridge_picture_is_far(b, src, next, bridge_get_picture_words(mem_read(src, 4)));
    }
    if (!is_far) {
        b->pic_state = PIC_NONE;
        bridge_draw_picture(b->scr, b->ram_size, src, next, value, stage);
        return BUS_STAT_OK;
    }

    b->pic_number = b->pic_number == 255 ? 1 : b->pic_number + 1;
    b->pic_hdr = hdr;
    b->pic_addr = addr;
    b->pic_value = value;
    b->pic_src = src;
    b->pic_next = next;
    for (uint32_t i = 0; i < (PIC_WORDS_MAX + 31) / 32; ++i) {
        b->pic_have[i] = 0;
    }
    if (src < b->ram_low) {
        b->pic_stage[0] = mem_read(src, 4);
        b->pic_have[0] = 1;
        bridge_stage_runs(b);
        b->pic_answer = (b->pic_number << 24) | 0xffffff;
    } else {
        b->pic_state = PIC_WORD0;
        b->pic_answer = (b->pic_number << 24) | src;
    }
    *data = b->pic_answer;

    return BUS_STAT_STAGE;
}
#endif

// Core 0: gives the level of the button. A press is counted and requests an interrupt.

static inline void bridge_set_button(bridge_t *b, bool is_down)
{
    if (is_down && !b->btn_down) {
        b->btn_count = b->btn_count + 1;
    }
    BRIDGE_BARRIER();
    b->btn_down = is_down ? 1 : 0;
}

// Core 0: tells whether a frame waits for its way to the screen; it is in `scr_sent`.
static inline bool bridge_screen_is_busy(bridge_t *b)
{
    return b->scr_started != b->scr_done;
}

// Core 0: the frame has reached the screen.
static inline void bridge_screen_finish(bridge_t *b)
{
    b->scr_done = b->scr_done + 1;
}

/* The Bridge's Side of the Bus (Core 1) */

// Draws a character into the frame memory at a column and a row of text.
// A place outside the screen draws nothing.
BRIDGE_CALLED void bridge_draw_char(uint32_t *scr, uint32_t value)
{
    uint32_t code = value & 0xff;
    uint32_t col  = (value >> 8) & 0xff;
    uint32_t row  = (value >> 16) & 0xff;
    if (col >= RP_SCR_COLS || row >= RP_SCR_ROWS) {
        return;
    }
    if (code < RP_FONT_FIRST || code > RP_FONT_LAST) {
        code = '?';
    }

    // A character lies in one word of a row or in two neighbours
    uint32_t x = col * RP_SCR_CHAR_WIDTH;
    uint32_t shift = x & 31;
    uint32_t *words = scr + row * RP_SCR_CHAR_HEIGHT * (RP_SCR_WIDTH / 32) + (x >> 5);
    uint32_t mask_low = (uint32_t) ((1u << RP_SCR_CHAR_WIDTH) - 1) << shift;
    uint32_t mask_high = shift > 32 - RP_SCR_CHAR_WIDTH ? ((1u << RP_SCR_CHAR_WIDTH) - 1) >> (32 - shift) : 0;
    for (uint32_t j = 0; j < RP_SCR_CHAR_HEIGHT; ++j) {
        uint32_t bits = 0;
        for (uint32_t i = 0; i < RP_SCR_CHAR_WIDTH - 1; ++i) {
            bits |= (uint32_t) ((BRIDGE_FONT[code - RP_FONT_FIRST][i] >> j) & 1) << i;
        }
        words[0] = (words[0] & ~mask_low) | (bits << shift);
        if (mask_high != 0) {
            words[1] = (words[1] & ~mask_high) | (bits >> (32 - shift));
        }
        words += RP_SCR_WIDTH / 32;
    }
}

// Draws or wipes out the cursor of the console.
BRIDGE_INLINE void bridge_draw_cursor(bridge_t *b, bool is_shown)
{
    if (b->con_col < RP_SCR_COLS) {
        bridge_draw_char(b->scr, b->con_row << 16 | b->con_col << 8 | (is_shown ? '_' : ' '));
    }
}

// Starts the next row of the console; the rows move up when the last one is full.
BRIDGE_INLINE void bridge_start_console_row(bridge_t *b)
{
    uint32_t row_words = RP_SCR_CHAR_HEIGHT * (RP_SCR_WIDTH / 32);

    b->con_col = 0;
    if (++b->con_row == RP_SCR_ROWS) {
        for (uint32_t i = 0; i < RP_SCR_SIZE / 4 - row_words; ++i) {
            b->scr[i] = b->scr[i + row_words];
        }
        for (uint32_t i = RP_SCR_SIZE / 4 - row_words; i < RP_SCR_SIZE / 4; ++i) {
            b->scr[i] = 0;
        }
        b->con_row = RP_SCR_ROWS - 1;
    }
}

// Draws a byte that the CPU has printed, as a terminal does. The rules are
// those of `rp_put_console_byte` of the emulator.
BRIDGE_INLINE void bridge_put_console_byte(bridge_t *b, uint8_t byte)
{
    bridge_draw_cursor(b, false);

    if (b->con_esc == 1) {
        b->con_esc = byte == '[' ? 2 : 0;
    } else if (b->con_esc == 2) {
        if (byte >= 0x40 && byte <= 0x7e) {
            b->con_esc = 0;
        }
    } else if (byte == 0x1b) {
        b->con_esc = 1;
    } else if (byte == '\n') {
        bridge_start_console_row(b);
    } else if (byte == '\r') {
        b->con_col = 0;
    } else if (byte == '\b' || byte == 0x7f) {
        if (b->con_col > 0) {
            --b->con_col;
        }
    } else if (byte >= RP_FONT_FIRST && byte <= RP_FONT_LAST) {
        if (b->con_col == RP_SCR_COLS) {
            bridge_start_console_row(b);
        }
        bridge_draw_char(b->scr, b->con_row << 16 | b->con_col << 8 | byte);
        ++b->con_col;
    }

    bridge_draw_cursor(b, true);
    b->scr_drawn = b->scr_drawn + 1;
}

// Takes the screen from the console for a program that draws: the frame memory starts dark.
BRIDGE_INLINE void bridge_leave_console(bridge_t *b)
{
    if (b->scr_console) {
        b->scr_console = 0;
        for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) {
            b->scr[i] = 0;
        }
    }
}

BRIDGE_INLINE uint32_t bridge_get_irq_stat(bridge_t *b)
{
    uint32_t stat = 0;
    if (b->con_in_put != b->con_in_taken) {
        stat |= RP_IRQ_FLAG_CON;
    }
    if (b->disk_done != b->disk_irq_seen) {
        stat |= RP_IRQ_FLAG_DISK;
    }
    if (b->btn_count != b->btn_irq_seen) {
        stat |= RP_IRQ_FLAG_BTN;
    }

    return stat;
}

// The interrupt line is high while a device requests an interrupt and is enabled.
BRIDGE_INLINE bool bridge_get_irq_line(bridge_t *b)
{
    return (bridge_get_irq_stat(b) & b->irq_enable) != 0;
}

BRIDGE_INLINE uint8_t bridge_access_reg(bridge_t *b, uint8_t hdr, uint32_t addr, bool write, uint32_t time_us, uint32_t *data)
{
    uint32_t req_addr = addr; // the address of the request, which a blit keeps to know a repeat

    // A running command keeps its sector, its buffer, and itself: writes to the disk's registers are ignored until it ends
    bool is_disk_busy = b->disk_started != b->disk_done;

    // A register of the user page works as its twin of the kernel's page, with two differences below
    bool is_user_reg = addr >= RP_USER_SCR_STAT_ADDR && addr <= RP_USER_SCR_LINE_ADDR;
    if (is_user_reg) {
        BRIDGE_TABLE uint32_t TWINS[] = {
            RP_SCR_STAT_ADDR, RP_SCR_CMD_ADDR, RP_SCR_FRAMES_ADDR, RP_SCR_CHAR_ADDR, RP_SCR_RECT_ADDR,
            RP_SCR_BLIT_ADDR, RP_BTN_STAT_ADDR, RP_BTN_COUNT_ADDR, RP_TIME_ADDR, RP_SCR_MOVE_ADDR, RP_SCR_LINE_ADDR
        };
        addr = TWINS[(addr - RP_USER_SCR_STAT_ADDR) >> 2];
    }

    if (addr == RP_ID_ADDR && !write) {
        *data = RP_ID;
    } else if (addr == RP_SCRATCH_ADDR) {
        if (write) {
            b->scratch = *data;
        } else {
            *data = b->scratch;
        }
    } else if (addr == RP_RAM_SIZE_ADDR && !write) {
        *data = b->ram_size;
    } else if (addr == RP_TIME_ADDR && !write) {
        *data = time_us;
    } else if (addr == RP_CON_STAT_ADDR && !write) {
        *data = 0;
        if (b->con_in_put != b->con_in_taken) {
            *data |= RP_CON_FLAG_INPUT;
        }
        if (b->con_out_put - b->con_out_taken != CON_OUT_SIZE) {
            *data |= RP_CON_FLAG_OUTPUT;
        }
    } else if (addr == RP_CON_DATA_ADDR) {
        if (write) {
            uint32_t put = b->con_out_put;
            if (put - b->con_out_taken == CON_OUT_SIZE) {
                ++b->con_out_lost; // the CPU has printed without a look at the status register
            } else {
                b->con_out[put % CON_OUT_SIZE] = (uint8_t) *data;
                BRIDGE_BARRIER();
                b->con_out_put = put + 1;
            }
            if (b->scr_console) {
                bridge_put_console_byte(b, (uint8_t) *data);
            }
        } else if (b->con_in_put != b->con_in_taken) {
            uint32_t taken = b->con_in_taken;
            *data = b->con_in[taken % CON_IN_SIZE];
            b->con_in_taken = taken + 1;
        } else {
            *data = RP_CON_NO_DATA;
        }
    } else if (addr == RP_IRQ_STAT_ADDR) {
        if (write) {
            if ((*data & RP_IRQ_FLAG_DISK) != 0) {
                b->disk_irq_seen = b->disk_done;
            }
            if ((*data & RP_IRQ_FLAG_BTN) != 0) {
                b->btn_irq_seen = b->btn_count;
            }
        } else {
            *data = bridge_get_irq_stat(b);
        }
    } else if (addr == RP_IRQ_ENABLE_ADDR) {
        if (write) {
            b->irq_enable = *data & RP_IRQ_FLAGS;
        } else {
            *data = b->irq_enable;
        }
    } else if (addr == RP_DISK_SEC_ADDR) {
        if (!write) {
            *data = b->disk_sec;
        } else if (!is_disk_busy) {
            b->disk_sec = *data;
        }
    } else if (addr == RP_DISK_BUF_ADDR) {
        if (!write) {
            *data = b->disk_buf;
        } else if (!is_disk_busy) {
            b->disk_buf = *data;
        }
    } else if (addr == RP_DISK_CMD_ADDR) {
        if (!write) {
            *data = is_disk_busy ? b->disk_cmd : 0;
        } else if (!is_disk_busy) {
            b->disk_cmd = *data;
            b->disk_write_checked = b->disk_sum_given;
            b->disk_sum_given = false;
            b->disk_check = b->disk_cmd == RP_DISK_CMD_READ;
            b->disk_sum_bad = false;
            BRIDGE_BARRIER();
            b->disk_started = b->disk_started + 1; // core 0 does the work and ends the command
        }
    } else if (addr == RP_DISK_STAT_ADDR && !write) {
        if (is_disk_busy) {
            *data = RP_DISK_FLAG_BUSY;
        } else {
            *data = b->disk_end_stat | (b->disk_sum_bad ? RP_DISK_FLAG_SUM : 0);
        }
    } else if (addr == RP_DISK_SUM_ADDR) {
        if (!write) {
            *data = b->disk_sum;
        } else if (!is_disk_busy) {
            // The first sum after a read that has ended well is the CPU's sum of what it has got
            if (b->disk_check && b->disk_end_stat == 0 && *data != b->disk_sum) {
                b->disk_sum_bad = true;
                ++b->read_sum_errors;
                b->read_sum_time_us = time_us;
                b->read_sum_sec = b->disk_sec;
            }
            b->disk_sum_given = !(b->disk_check && b->disk_end_stat == 0);
            b->disk_check = false;
            b->disk_sum = *data;
        }
    } else if (addr == RP_FLIP_ADDR) {
        if (write) {
            b->flip_cnt = *data;
        } else {
            *data = b->flip_cnt;
        }
    } else if (addr == RP_LOSE_ADDR) {
        if (write) {
            b->lose_cnt = *data;
        } else {
            *data = b->lose_cnt;
        }
    } else if (addr == RP_BTN_STAT_ADDR && !write) {
        *data = b->btn_down ? RP_BTN_FLAG_DOWN : 0;
    } else if (addr == RP_BTN_COUNT_ADDR && !write) {
        *data = b->btn_count;
    } else if (addr == RP_SCR_STAT_ADDR && !write) {
        *data = b->scr_started != b->scr_done ? RP_SCR_FLAG_BUSY : 0;
    } else if (addr == RP_SCR_CMD_ADDR) {
        bool is_scr_busy = b->scr_started != b->scr_done;
        if (!write) {
            *data = is_scr_busy ? RP_SCR_CMD_SHOW : 0;
        } else if (*data == RP_SCR_CMD_CLEAR) {
            bridge_leave_console(b);
            for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) {
                b->scr[i] = 0;
            }
        } else if (*data == RP_SCR_CMD_SHOW) {
            bridge_leave_console(b);
            if (!is_scr_busy) {
                for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) {
                    b->scr_sent[i] = b->scr[i];
                }
                BRIDGE_BARRIER();
                b->scr_started = b->scr_started + 1; // core 0 sends the copy to the screen
            }
        } else if (*data == RP_SCR_CMD_CONSOLE && !is_user_reg) {
            // Only a kernel gives the screen back to the console
            for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) {
                b->scr[i] = 0;
            }
            b->con_row = 0;
            b->con_col = 0;
            b->con_esc = 0;
            bridge_draw_cursor(b, true);
            b->scr_console = 1;
            b->scr_drawn = b->scr_drawn + 1;
        }
    } else if (addr == RP_SCR_FRAMES_ADDR && !write) {
        *data = b->scr_done;
    } else if (addr == RP_SCR_CHAR_ADDR && write) {
        bridge_leave_console(b);
        bridge_draw_char(b->scr, *data);
    } else if (addr == RP_SCR_RECT_ADDR && write) {
        bridge_leave_console(b);
        bridge_draw_rect(b->scr, *data);
    } else if (addr == RP_SCR_MOVE_ADDR && write) {
        b->scr_point = *data;
    } else if (addr == RP_SCR_LINE_ADDR && write) {
        bridge_leave_console(b);
        bridge_draw_line(b->scr, b->scr_point, *data);
        b->scr_point = *data;
    } else if (addr >= RP_SCR_PIC_ADDR && addr < RP_SCR_PIC_ADDR + RP_SCR_PICS * 8) {
        uint32_t *reg = &b->scr_pic[(addr - RP_SCR_PIC_ADDR) >> 3][((addr - RP_SCR_PIC_ADDR) >> 2) & 1];
        if (write) {
            *reg = *data;
        } else {
            *data = *reg;
        }
    } else if (addr == RP_SCR_SRC_ADDR) {
        if (write) {
            b->scr_src = *data;
        } else {
            *data = b->scr_src;
        }
    } else if (addr == RP_SCR_BLIT_ADDR && write) {
        bridge_leave_console(b);
        // A user program draws one of the pictures that the kernel has named
        uint32_t *pic = is_user_reg ? b->scr_pic[(*data >> 18) & (RP_SCR_PICS - 1)] : NULL;
        // A picture that the kernel has not named, with both of its addresses, draws nothing
        if (pic == NULL || (pic[0] != 0 && pic[1] != 0)) {
            return bridge_blit(b, hdr, req_addr, pic != NULL ? pic[0] : b->scr_src, pic != NULL ? pic[1] : 0, data);
        }
    } else if (addr >= RP_SCR_BASE && addr < RP_SCR_BASE + RP_SCR_SIZE) {
        if (write) {
            bridge_leave_console(b);
            b->scr[(addr - RP_SCR_BASE) >> 2] = *data;
        } else {
            *data = b->scr[(addr - RP_SCR_BASE) >> 2];
        }
    } else {
        return BUS_STAT_ERROR; // no such register, or a write to a read-only one
    }

    return BUS_STAT_OK;
}

/*
    Does one request of the chip and returns the answer. `hdr` is the header
    of the request and `addr` its address, which a fetch of "the next word"
    does not carry. `*data` holds the value of a write and takes the value of
    a read, low byte first. `*is_lost` is set if the test register has asked
    that the chip never get this answer.
*/
BRIDGE_INLINE uint8_t bridge_access(bridge_t *b, uint8_t hdr, uint32_t addr, uint32_t time_us, uint32_t *data, bool *is_lost)
{
    bool write  = (hdr & HDR_WRITE) != 0;
    bool fetch  = (hdr & HDR_FETCH) != 0 && !write;
    bool next   = (hdr & HDR_NEXT) != 0;
    bool kernel = (hdr & HDR_KERNEL) != 0;

    uint32_t size_code = (hdr >> HDR_SIZE_SHIFT) & HDR_SIZE_MASK;
    uint32_t size = (uint32_t) 1 << size_code;

    // The test registers count every access after the write that has set them
    *is_lost = b->lose_cnt > 0 && --b->lose_cnt == 0;
    uint32_t flip = b->flip_cnt > 0 && --b->flip_cnt == 0 ? 1 : 0;

    // The bridge gets a written value with the bit flipped
    if (write) {
        *data ^= flip;
    }

    uint8_t stat = BUS_STAT_OK;
    if (next) {
        if (fetch && b->fetch_valid) {
            addr = b->fetch_addr;
        } else {
            stat = BUS_STAT_BAD_NEXT;
        }
    }

    if (stat != BUS_STAT_OK) {
        // Nothing to do
    } else if (size > 4) {
        stat = BUS_STAT_ERROR;
    } else if ((addr & (size - 1)) != 0) {
        stat = BUS_STAT_MISALIGNED;
    } else if (addr < b->ram_low) {
        if (write) {
            mem_write(addr, size, *data);
        } else {
            *data = mem_read(addr, size);
        }
    } else if (addr >= BOOT_ROM_BASE && addr < BOOT_ROM_BASE + BOOT_ROM_SIZE) {
        if (write) {
            stat = BUS_STAT_ERROR;
        } else {
            uint32_t value = 0;
            if (addr - BOOT_ROM_BASE < b->rom_len) {
                uint8_t *bytes = b->rom + (addr - BOOT_ROM_BASE);
                for (uint32_t i = 0; i < size; ++i) {
                    value |= (uint32_t) bytes[i] << (8 * i);
                }
            }
            *data = value;
        }
    } else if (addr >= HIGH_BASE && addr - HIGH_BASE < HIGH_SIZE) {
        uint8_t *bytes = b->high + (addr - HIGH_BASE);
        if (write) {
            for (uint32_t i = 0; i < size; ++i) {
                bytes[i] = (uint8_t) (*data >> (8 * i));
            }
        } else {
            uint32_t value = 0;
            for (uint32_t i = 0; i < size; ++i) {
                value |= (uint32_t) bytes[i] << (8 * i);
            }
            *data = value;
        }
    } else if (addr >= RP_BASE && addr < RP_BASE + RP_SIZE) {
        // A user program reaches the page of the screen and the button, and no other
        bool is_user_page = addr >= RP_USER_BASE && addr < RP_USER_BASE + RP_USER_SIZE;
        if ((!kernel && !is_user_page) || fetch) {
            stat = BUS_STAT_PROTECTION;
        } else if (size != 4) {
            stat = BUS_STAT_ERROR;
        } else {
            stat = bridge_access_reg(b, hdr, addr, write, time_us, data);
        }
    } else {
        stat = BUS_STAT_ERROR;
    }

    if (fetch) {
        b->fetch_addr = addr + size;
        b->fetch_valid = stat == BUS_STAT_OK && b->fetch_addr != 0; // not past the end of the physical addresses
    }

    // The chip gets a read value with the bit flipped
    if (!write) {
        *data ^= flip;
    }

    return stat;
}

#endif

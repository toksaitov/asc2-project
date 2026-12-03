/*
    A bridge beside an FPGA (`BRIDGE_PAIRED`). The FPGA sits between the
    chip and the bridge and keeps 8 MB of RAM. The bridge keeps the RAM
    below `PAIRED_LOW`, the window, with the boot ROM and the devices; the
    FPGA serves RAM above it and forwards every other request of the chip
    to the bridge over the same link. It makes requests of its own there
    too, with bit 1 of the header, `HDR_OWN`, set:

        OWN_PAIR       a word write of `PAIR_WORD` pairs the bridge with the FPGA
        OWN_RETIRE     a word write: the bridge forgets the answer it keeps and the staged picture
        OWN_ORDER      a block read of 3 words: the copy order that is live, if any
        OWN_DONE       a word write of the order's number: the order has ended well
        OWN_REFUSE     the same, but the FPGA's checks refused to copy
        OWN_PICTURE    a block read of 5 words: the runs of a staged picture's words in the FPGA's RAM
        COPY_STAGE     block reads and writes of the order's stage, a sector
        PICTURE_STAGE  block writes of the staged picture's words

    The address of an own request has a number in bits 31:24, the order's
    or the picture's, and the place above in bits 23:0. A block's header has
    the size code 3, and the byte after the address gives the number of its
    words. The words of a block write follow, and those of a block read
    come in the answer, low byte first.

    Core 0 reaches the FPGA's RAM only by a copy order: it posts an order
    to copy words between that RAM and the stage, a sector in the bridge;
    the FPGA reads the order, moves the words in blocks, and ends it. One
    order lives at a time, for the disk or the monitor. The pairing, the
    order, and the stage start anew at every reset of the chip.
*/
#ifndef BRIDGE_PAIRED_H
#define BRIDGE_PAIRED_H

/* Pairing */

#define PAIR_WORD      0xa5010080u // the word of `OWN_PAIR`
#define PAIRED_RAM     0x800000    // RAM of the chip with an FPGA between: 8 MB
#define PAIRED_LOW     0x2c000     // RAM that the bridge keeps then, the window; an image's data must end below it

// The array must hold the whole window, or the chip's writes below
// `PAIRED_LOW` would land past its end
#if defined(BRIDGE_WINDOW) && (BRIDGE_WINDOW) < PAIRED_LOW
#error "BRIDGE_WINDOW must hold the window that the bridge keeps, 0x2C000 bytes"
#endif
#define PAIR_NONE      0 // no request has come since the reset of the chip
#define PAIR_FPGA      1 // an FPGA between has paired
#define PAIR_ALONE     2 // a request of the chip came first: no FPGA is between

// The first request after a reset decides: an FPGA pairs before it lets the
// chip run. An RP2040 keeps only the window and serves no chip alone
// (`BRIDGE_WINDOW`): it holds the chip in reset when a request of the chip
// comes first, or when no FPGA has paired `PAIR_WAIT_US` after the reset.
#define PAIR_WAIT_US   155345 // 2^22 clocks of the FPGA's 27 MHz

/* The Link's Times, from the Last Change of REQ */

// The FPGA waits 64 of its clocks for an ACK and its synchronizers take 128
// more each way; the bridge gives a transaction up when REQ has been still
// longer than that, 320 clocks (11.9 us at 27 MHz), and does not answer one
// whose service ran past the FPGA's wait for the status: 128 clocks for an
// own request, 4352 for a forward of the chip's, a draw of 128 by 64 pixels
#define LINK_GIVE_UP_US     11
#define OWN_SERVE_US        4
#define FORWARD_SERVE_US    161

/* Own Requests */

#define OWN_PAIR       0xfe0000
#define OWN_RETIRE     0xfe000c
#define OWN_ORDER      0xfe0010
#define OWN_DONE       0xfe0014
#define OWN_REFUSE     0xfe0018
#define OWN_PICTURE    0xfe001c
#define COPY_STAGE     0xfe1000 // to 0xfe1fff
#define PICTURE_STAGE  0xfe2000 // to 0xfe2403
#define OWN_PLACE_MASK 0xffffff
#define OWN_BLOCK      3        // the size code of a block
#define OWN_WORDS      64       // the most words of a block that the bridge takes; the FPGA moves 64

// The kinds of own requests, for the longest service of each in `own_us`
#define OWN_KIND_WORD    0 // a word write: `OWN_PAIR`, `OWN_RETIRE`, `OWN_DONE` or `OWN_REFUSE`
#define OWN_KIND_ORDER   1
#define OWN_KIND_PICTURE 2
#define OWN_KIND_READ    3 // a block read of the copy stage
#define OWN_KIND_WRITE   4 // a block write into the copy stage
#define OWN_KIND_STAGE   5 // a block write into the picture stage
#define OWN_KINDS        6

/* The Copy Order */

#define STAGE_WORDS    (RP_DISK_SEC_SIZE / 4)
#define ORDER_LIVE     0 // the FPGA has not ended it yet
#define ORDER_DONE     1
#define ORDER_FAILED   2 // its time ran out, and core 0 has cancelled it
#define ORDER_REFUSED  3
#define ORDER_DISK     1 // who has the stage
#define ORDER_MONITOR  2

// An order ends `ORDER_WAIT_US` after it was posted at the latest: 2^23 of
// the FPGA's clocks. After core 0 has cancelled a failed order, the FPGA's
// last write of it into its RAM lands within 2^15 of its clocks, 1214 us,
// and the last word of a block into the stage within its 256 bytes, each
// at most `LINK_GIVE_UP_US` and 2 us of the timer's ticks after the one
// before, 3328 us. `ORDER_LATE_US` is the longer.
#define ORDER_WAIT_US  310690
#define ORDER_LATE_US  3328

// States of a disk command whose buffer reaches the FPGA's RAM (`disk.h`)
#define DISK_DIRECT    0 // no such command
#define DISK_ORDER     1 // the order copies the part of the buffer in the FPGA's RAM
#define DISK_LATE      2 // the order failed: the command ends with an error when the FPGA can write no more

/* Shared by the Cores */

static volatile uint32_t pair_state;    // `PAIR_NONE`, `PAIR_FPGA` or `PAIR_ALONE`; core 1 writes it
static volatile bool is_hold_asked;     // core 1 has seen the chip with no FPGA paired, on an RP2040 that keeps only the window

// The longest service on the link since the chip last started to run, in
// microseconds from the last byte of a request to its answer, the time that
// the server holds against `OWN_SERVE_US` or `FORWARD_SERVE_US`. Like the
// counts of `stat`, they stay when the chip stops, until it runs again.
static volatile uint32_t own_us[OWN_KINDS]; // of each kind of own request
static volatile uint32_t forward_us;        // of a forward of the chip's

/*
    The order. Core 0 writes the order's fields and then `ord_posted`, its
    number. Core 1 writes `ord_end` and then `ord_ended`, the number, when
    the FPGA ends it. Core 0 writes the number to `ord_cancel` when the
    order's time runs out, and the order is failed then, also if core 1
    ends it at the same moment. Each word has one writer, and the order is
    live while neither `ord_ended` nor `ord_cancel` is the posted number.
*/
static volatile uint32_t ord_posted;
static volatile uint32_t ord_dir;   // 0 from the stage into the FPGA's RAM, 1 from that RAM into the stage
static volatile uint32_t ord_addr;  // the address in RAM of the first word
static volatile uint32_t ord_count; // the number of words, 1 to 1024
static volatile uint32_t ord_from;  // the place of the first word in the stage, in bytes
static volatile uint32_t ord_end;   // `ORDER_DONE` or `ORDER_REFUSED`
static volatile uint32_t ord_ended;
static volatile uint32_t ord_cancel;
static uint32_t stage[STAGE_WORDS];

/* Core 0 Only */

static uint32_t ord_seq;      // the number of the last order: 1 to 2^31 - 1, and then 1 again
static uint32_t ord_time;     // timer value when it was posted
static uint32_t ord_cancel_time; // timer value when it was cancelled
static uint32_t ord_wait_us = ORDER_WAIT_US;
static uint32_t stage_user;   // 0, `ORDER_DISK` or `ORDER_MONITOR`
static uint32_t disk_state;   // `DISK_DIRECT`, `DISK_ORDER` or `DISK_LATE`
static uint32_t disk_read_sum; // the sum of the sector that a read through the stage sends

/* Core 1 */

static __force_inline bool order_is_live(uint32_t number)
{
    return number != 0 && ord_ended != number && ord_cancel != number;
}

// The FPGA has paired. RAM is 8 MB from now on, and the bridge keeps the window.
static __force_inline void pair_fpga(void)
{
    bridge.ram_size = PAIRED_RAM;
    bridge.ram_low = PAIRED_LOW;
    BRIDGE_BARRIER();
    pair_state = PAIR_FPGA;
}

// Keeps the longest service of the request with the header `hdr` and the
// address `addr`, an own request if `own`, that took `took` microseconds
static __force_inline void link_note_service(bool own, uint32_t hdr, uint32_t addr, uint32_t took)
{
    uint32_t place = addr & OWN_PLACE_MASK;
    uint32_t kind = OWN_KIND_WORD;
    if (place >= PICTURE_STAGE) {
        kind = OWN_KIND_STAGE;
    } else if (place >= COPY_STAGE) {
        kind = (hdr & HDR_WRITE) != 0 ? OWN_KIND_WRITE : OWN_KIND_READ;
    } else if (place == OWN_PICTURE) {
        kind = OWN_KIND_PICTURE;
    } else if (place == OWN_ORDER) {
        kind = OWN_KIND_ORDER;
    }

    volatile uint32_t *longest = own ? &own_us[kind] : &forward_us;
    if (took > *longest) {
        *longest = took;
    }
}

static uint32_t own_in[OWN_WORDS]; // the words of an own write that has no place in a stage
static uint32_t own_out[5];

/*
    The words of a stage that an own block of `cnt` words with the header
    `hdr` and the address `addr` reads or writes: the copy stage under the
    live order, or the picture stage under the live picture. NULL if the
    bridge refuses the block. The server puts the words of a block write
    there as they come: a copy of 64 words after the last byte takes longer
    than `OWN_SERVE_US` on an RP2350.
*/
static __force_inline uint32_t *own_place(uint32_t hdr, uint32_t addr, uint32_t cnt)
{
    bool write = (hdr & HDR_WRITE) != 0;
    uint32_t number = addr >> 24;
    uint32_t place = addr & OWN_PLACE_MASK;
    if (((hdr >> HDR_SIZE_SHIFT) & HDR_SIZE_MASK) != OWN_BLOCK || cnt > OWN_WORDS || pair_state != PAIR_FPGA) {
        return NULL;
    }

    uint32_t posted = ord_posted;
    BRIDGE_BARRIER();
    if (place >= COPY_STAGE && place < COPY_STAGE + RP_DISK_SEC_SIZE) {
        uint32_t off = place - COPY_STAGE;
        if (!order_is_live(posted) || number != (posted & 0xff) || write != (ord_dir != 0) ||
            (off & 3) != 0 || off + 4 * cnt > RP_DISK_SEC_SIZE) {
            return NULL;
        }
        return &stage[off >> 2];
    }
    if (place >= PICTURE_STAGE && place < PICTURE_STAGE + 4 * PIC_WORDS_MAX && write) {
        uint32_t off = place - PICTURE_STAGE;
        if (bridge.pic_state == PIC_NONE || number != bridge.pic_number || (off & 3) != 0 || (off >> 2) + cnt > PIC_WORDS_MAX) {
            return NULL;
        }
        return &bridge.pic_stage[off >> 2];
    }

    return NULL;
}

/*
    Serves an own request of the FPGA with the header `hdr` and the address
    `addr`. `cnt` is the number of words of a block, and `words` holds the
    words of a write, a single one or the block's; those of a block are at
    their place already if `words` is that place. The words of the answer
    are at `*out`, and their number goes to `*out_cnt`.
*/
static uint32_t __not_in_flash_func(own_serve)(uint32_t hdr, uint32_t addr, uint32_t cnt, const uint32_t *words,
                                               const uint32_t **out, uint32_t *out_cnt)
{
    bool write = (hdr & HDR_WRITE) != 0;
    bool block = ((hdr >> HDR_SIZE_SHIFT) & HDR_SIZE_MASK) == OWN_BLOCK;
    uint32_t number = addr >> 24;
    uint32_t place = addr & OWN_PLACE_MASK;

    *out = own_out;
    *out_cnt = 0;
    if (block && cnt > OWN_WORDS) {
        return BUS_STAT_ERROR;
    }
    if (place == OWN_PAIR && write && !block) {
        if (pair_state == PAIR_ALONE || words[0] != PAIR_WORD) {
            return BUS_STAT_ERROR;
        }
        pair_fpga();
        return BUS_STAT_OK;
    }
    if (pair_state != PAIR_FPGA) {
        return BUS_STAT_ERROR;
    }

    uint32_t posted = ord_posted;
    BRIDGE_BARRIER();
    if (place == OWN_RETIRE && write && !block) {
        bridge.pic_state = PIC_NONE; // the server forgets its kept answer too
    } else if (place == OWN_ORDER && !write && block && cnt == 3) {
        own_out[0] = order_is_live(posted) ? posted | (ord_dir << 31) : 0;
        own_out[1] = ord_addr;
        own_out[2] = (ord_count << 16) | ord_from;
        *out_cnt = 3;
    } else if ((place == OWN_DONE || place == OWN_REFUSE) && write && !block) {
        // An order that has ended takes its end again: the first answer was lost
        if (words[0] != posted) {
            return BUS_STAT_ERROR;
        }
        if (order_is_live(posted)) {
            ord_end = place == OWN_DONE ? ORDER_DONE : ORDER_REFUSED;
            BRIDGE_BARRIER();
            ord_ended = posted;
        }
    } else if (place == OWN_PICTURE && !write && block && cnt == 5) {
        if (bridge.pic_state != PIC_RUNS || number != bridge.pic_number) {
            return BUS_STAT_ERROR;
        }
        own_out[0] = number | (bridge.pic_runs << 8);
        for (uint32_t i = 0; i < 2; ++i) {
            own_out[1 + 2 * i] = i < bridge.pic_runs ? bridge.pic_run[i][0] : 0;
            own_out[2 + 2 * i] = i < bridge.pic_runs ? bridge.pic_run[i][1] : 0;
        }
        *out_cnt = 5;
    } else if (place >= COPY_STAGE && block) {
        uint32_t *at = own_place(hdr, addr, cnt);
        if (at == NULL) {
            return BUS_STAT_ERROR;
        }
        if (!write) {
            *out = at;
            *out_cnt = cnt;
            return BUS_STAT_OK;
        }
        if (at != words) {
            for (uint32_t i = 0; i < cnt; ++i) {
                at[i] = words[i];
            }
        }
        if (place >= PICTURE_STAGE) {
            bridge_stage_take(&bridge, (place - PICTURE_STAGE) >> 2, cnt);
            // Word 0 tells the size, and the runs of the other words follow from it
            if (bridge.pic_state == PIC_WORD0 && place == PICTURE_STAGE) {
                bridge_stage_runs(&bridge);
            }
        }
    } else {
        return BUS_STAT_ERROR;
    }

    return BUS_STAT_OK;
}

/* Core 0 */

// Starts the pairing, the order and the stage anew; core 1 must not run
static void paired_reset(void)
{
    pair_state = PAIR_NONE;
    is_hold_asked = false;
    bridge.ram_size = mem_size();
    bridge.ram_low = mem_size();
    ord_posted = 0;
    ord_ended = 0;
    ord_cancel = 0;
    ord_end = 0;
    ord_seq = 0;
    stage_user = 0;
    disk_state = DISK_DIRECT;
}

// Clears the longest services, when the chip starts to run (`chip_run`)
static void paired_stats_clear(void)
{
    for (uint32_t i = 0; i < OWN_KINDS; ++i) {
        own_us[i] = 0;
    }
    forward_us = 0;
}

// Posts an order to copy `count` words between RAM at `addr` and the stage
// at `from` bytes: from RAM into the stage if `dir` is 1
static void order_post(uint32_t dir, uint32_t addr, uint32_t count, uint32_t from)
{
    ord_seq = ord_seq >= 0x7fffffffu ? 1 : ord_seq + 1;
    ord_dir = dir;
    ord_addr = addr;
    ord_count = count;
    ord_from = from;
    ord_time = timer_hw->timerawl;
    BRIDGE_BARRIER();
    ord_posted = ord_seq;
}

// Tells how the last order stands: `ORDER_LIVE`, `ORDER_DONE`,
// `ORDER_FAILED` or `ORDER_REFUSED`. An order whose time has run out is
// cancelled here.
static uint32_t order_state(void)
{
    uint32_t posted = ord_posted;
    if (ord_cancel == posted) {
        return ORDER_FAILED;
    }
    if (ord_ended == posted) {
        BRIDGE_BARRIER();
        return ord_end;
    }
    if (timer_hw->timerawl - ord_time >= ord_wait_us) {
        ord_cancel = posted;
        BRIDGE_BARRIER(); // core 1 has seen the order live only before this time
        ord_cancel_time = timer_hw->timerawl;
        return ORDER_FAILED;
    }

    return ORDER_LIVE;
}

// Tells whether the FPGA may still write for the last order, which has
// failed: into its RAM, or a block into the stage that came in while the
// order was live
static bool order_is_late(void)
{
    return timer_hw->timerawl - ord_cancel_time < ORDER_LATE_US;
}

#ifdef BRIDGE_WINDOW
// Tells whether the chip must be held in reset: it has run with no FPGA
// paired, and the bridge keeps only the window
static bool pair_is_missing(uint32_t now)
{
    return is_hold_asked || (is_server_running && pair_state == PAIR_NONE && now - time_base > PAIR_WAIT_US);
}
#endif

#endif

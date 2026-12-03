// Tests the stages of a bridge beside an FPGA (`devices.h`, `paired.h`,
// `disk.h`): the picture stage takes words only under the live picture's
// number and only into words 0 to 256, the sums of the disk catch a
// flipped bit in either part of a sector that lies across the window, and
// a failed order keeps the copy stage until a block that came in while it
// was live has landed.
//
// The test plays the FPGA and both cores of the bridge in turn. The FPGA's
// server answers RAM from the window up and the flip register, and forwards
// the rest of the chip's requests to the bridge; its copier moves the runs
// of the orders and the pictures with own requests, which the bridge serves
// with `own_serve`. Core 0 does the disk's work with `disk_work`, on a model
// of the flash. The Makefile builds the test again against copies of the
// headers with a fault planted in each.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "devices.h"

// What `paired.h` and `disk.h` take from the Pico SDK and from `bridge.c`
#define __not_in_flash_func(name) name
#define __force_inline            inline
#define DISK_SECS                 8
#define DISK_FLASH_OFF            0

static struct {
    uint32_t timerawl;
} timer_model; // the microcontroller's timer, which stands still but where a test moves it
#define timer_hw (&timer_model)

static bridge_t bridge;
static volatile uint32_t time_base;
static volatile bool is_server_stopped;
static uint8_t flash[DISK_SECS * RP_DISK_SEC_SIZE];

static bool flash_write_sector(uint32_t off, const uint8_t *bytes)
{
    memcpy(&flash[off], bytes, RP_DISK_SEC_SIZE);
    return true;
}

static bool flash_write_ram_sector(uint32_t off, uint32_t addr)
{
    mem_copy_out(&flash[off], addr, RP_DISK_SEC_SIZE);
    return true;
}

static bool flash_has_ram_sector(const uint8_t *sec, uint32_t addr)
{
    uint8_t bytes[RP_DISK_SEC_SIZE];
    mem_copy_out(bytes, addr, RP_DISK_SEC_SIZE);
    return memcmp(sec, bytes, RP_DISK_SEC_SIZE) == 0;
}

static const uint8_t *flash_bytes(uint32_t off)
{
    return &flash[off];
}

#include "paired.h"
#include "disk.h"

#define LOW_BYTES  0x2C000  // RAM below this is the bridge's, the FPGA's from here
#define RAM_BYTES  0x800000 // RAM of the machine
#define SEED       0x7f4a7c15

#define SIZE_WORD  (2 << HDR_SIZE_SHIFT)
#define SIZE_BLOCK (OWN_BLOCK << HDR_SIZE_SHIFT)

#define PICTURE_STAGE_WORDS 257             // word 0 and 64 rows of 4 words
#define ORDER_TO_STAGE 0x80000000u          // bit 31 of word 0 of the order: from RAM into the stage
#define BLOCK_WORDS    8                    // words of a move of the copier
#define BLIT_VALUE     (RP_SCR_COPY << 16)  // a blit at the top left corner that copies the picture's pixels

static uint8_t high[HIGH_SIZE];
static uint32_t sdram[RAM_BYTES / 4]; // the FPGA's memory; the test uses the part from the window up
static uint32_t server_flip;          // the server's flip register
static uint8_t chip_seq;              // the sequence bit of the chip's last request

static uint32_t expected_scr[RP_SCR_SIZE / 4];
static uint32_t rnd_state = SEED;
static const char *test_case = "";

static uint32_t rnd(void)
{
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 17;
    rnd_state ^= rnd_state << 5;

    return rnd_state;
}

static void fail(const char *what, uint32_t value)
{
    fprintf(stderr, "FAILED: stage_test, %s: %s (0x%08x)\n", test_case, what, (unsigned) value);
    exit(EXIT_FAILURE);
}

/* The FPGA's Server */

// A request of the chip for a word, as the FPGA's server takes it. The flip
// register counts every request after the write that sets it, as the
// server's does, and the request that it names gets bit 0 of its value
// flipped, on either side of the window.
static uint8_t chip_request(uint8_t hdr, uint32_t addr, uint32_t *data)
{
    bool write = (hdr & HDR_WRITE) != 0;
    uint32_t flip = server_flip > 0 && --server_flip == 0 ? 1 : 0;
    if (write) {
        *data ^= flip;
    }

    uint8_t stat = BUS_STAT_OK;
    if (addr == RP_FLIP_ADDR) {
        if (write) {
            server_flip = *data;
        } else {
            *data = server_flip;
        }
    } else if (addr >= LOW_BYTES && addr < RAM_BYTES) {
        if (write) {
            sdram[addr / 4] = *data;
        } else {
            *data = sdram[addr / 4];
        }
    } else {
        bool is_lost;
        stat = bridge_access(&bridge, hdr, addr, 0, data, &is_lost);
    }

    if (!write) {
        *data ^= flip;
    }

    return stat;
}

static void chip_write(uint32_t addr, uint32_t value)
{
    chip_seq ^= HDR_SEQ;
    if (chip_request(HDR_WRITE | HDR_KERNEL | SIZE_WORD | chip_seq, addr, &value) != BUS_STAT_OK) {
        fail("a write of the chip was refused", addr);
    }
}

static uint32_t chip_read(uint32_t addr)
{
    uint32_t value = 0;
    chip_seq ^= HDR_SEQ;
    if (chip_request(HDR_KERNEL | SIZE_WORD | chip_seq, addr, &value) != BUS_STAT_OK) {
        fail("a read of the chip was refused", addr);
    }

    return value;
}

/* The FPGA's Own Requests */

// An own request for `n` words at `place` under `number`: a word with the
// size code of a word, a block with that of a block. A write's words are
// taken from `words` and put where the server puts them, at their place in
// a stage if `own_place` gives one, and a read's answer is put in `words`.
static uint8_t own_request(uint8_t size, bool write, uint32_t place, uint32_t number, uint32_t n, uint32_t *words)
{
    uint8_t hdr = (write ? HDR_WRITE : 0) | HDR_KERNEL | HDR_OWN | size;
    uint32_t addr = ((number & 0xff) << 24) | place;
    uint32_t *to = own_in;
    if (write) {
        uint32_t *at = size == SIZE_BLOCK ? own_place(hdr, addr, n) : NULL;
        to = at != NULL ? at : own_in;
        memcpy(to, words, 4 * n);
    }

    const uint32_t *out;
    uint32_t out_cnt;
    uint8_t stat = (uint8_t) own_serve(hdr, addr, n, to, &out, &out_cnt);
    if (stat == BUS_STAT_OK && !write) {
        if (out_cnt != n) {
            fail("a read was answered with another number of words", out_cnt);
        }
        memcpy(words, out, 4 * n);
    }

    return stat;
}

static uint8_t own_word(uint32_t place, uint32_t number, uint32_t value)
{
    return own_request(SIZE_WORD, true, place, number, 1, &value);
}

static uint8_t own_block(bool write, uint32_t place, uint32_t number, uint32_t n, uint32_t *words)
{
    return own_request(SIZE_BLOCK, write, place, number, n, words);
}

static void expect_stat(uint8_t stat, uint8_t want, const char *what, uint32_t value)
{
    if (stat != want) {
        fail(what, value);
    }
}

// Resets the chip as `bridge.c` does, and pairs the FPGA again
static void chip_reset(void)
{
    bridge_reset(&bridge);
    paired_reset();
    expect_stat(own_word(OWN_PAIR, 0, PAIR_WORD), BUS_STAT_OK, "the pairing was refused", PAIR_WORD);
    if (bridge.ram_low != LOW_BYTES || bridge.ram_size != RAM_BYTES) {
        fail("the pairing did not give the bridge the window", bridge.ram_low);
    }
}

// The copier: takes the live order, moves its run in blocks between the
// FPGA's memory and the copy stage, and tells the bridge that it is done.
// Returns the order's number.
static uint32_t copier_move(void)
{
    uint32_t order[3];
    expect_stat(own_block(false, OWN_ORDER, 0, 3, order), BUS_STAT_OK, "the order could not be read", 0);

    bool to_stage = (order[0] & ORDER_TO_STAGE) != 0;
    uint32_t number = order[0] & ~ORDER_TO_STAGE;
    uint32_t addr = order[1];
    uint32_t count = order[2] >> 16;
    uint32_t from = order[2] & 0xffff;
    if (number == 0) {
        fail("no order is live", order[0]);
    }

    uint32_t words[BLOCK_WORDS];
    for (uint32_t i = 0; i < count; i += BLOCK_WORDS) {
        uint32_t n = count - i < BLOCK_WORDS ? count - i : BLOCK_WORDS;
        if (to_stage) {
            for (uint32_t k = 0; k < n; ++k) {
                words[k] = sdram[(addr + 4 * (i + k)) / 4];
            }
            expect_stat(own_block(true, COPY_STAGE + from + 4 * i, number, n, words), BUS_STAT_OK,
                        "a move into the copy stage was refused", from + 4 * i);
        } else {
            expect_stat(own_block(false, COPY_STAGE + from + 4 * i, number, n, words), BUS_STAT_OK,
                        "a move out of the copy stage was refused", from + 4 * i);
            for (uint32_t k = 0; k < n; ++k) {
                sdram[(addr + 4 * (i + k)) / 4] = words[k];
            }
        }
    }

    // A move under another number is refused
    expect_stat(own_block(to_stage, COPY_STAGE + from, number + 1, BLOCK_WORDS, words), BUS_STAT_ERROR,
                "the copy stage took a move under another number", number + 1);

    expect_stat(own_word(OWN_DONE, number, number), BUS_STAT_OK, "the end of the order was refused", number);

    // An order that has ended takes no more moves
    expect_stat(own_block(to_stage, COPY_STAGE + from, number, BLOCK_WORDS, words), BUS_STAT_ERROR,
                "the copy stage took a move after the order's end", number);

    return number;
}
/* The Picture Stage */

// Puts a picture of `width` x `height` at `src`, each word on its side of
// the window, and returns the number of its words, which are in `words`
static uint32_t put_picture(uint32_t src, uint32_t width, uint32_t height, uint32_t *words)
{
    uint32_t n = bridge_get_picture_words((height << 16) | width);
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t addr = src + 4 * i;
        words[i] = i == 0 ? (height << 16) | width : rnd();
        if (addr < LOW_BYTES) {
            mem_write(addr, 4, words[i]);
        } else {
            sdram[addr / 4] = words[i];
        }
    }

    return n;
}

// The blit of the picture whose address the chip has written; the same
// header makes the same request again
static uint8_t blit(uint8_t hdr, uint32_t *answer)
{
    bool is_lost;
    *answer = BLIT_VALUE;

    return bridge_access(&bridge, hdr, RP_SCR_BLIT_ADDR, 0, answer, &is_lost);
}

static uint8_t new_blit(uint32_t src, uint32_t *answer)
{
    chip_write(RP_SCR_SRC_ADDR, src);
    chip_seq ^= HDR_SEQ;

    return blit(HDR_WRITE | HDR_KERNEL | SIZE_WORD | chip_seq, answer);
}

// Brings the picture's runs into the stage in blocks of 64 words, as the
// copier does
static void copier_bring_runs(uint32_t number, const uint32_t *words, uint32_t runs_want)
{
    uint32_t runs[5];
    expect_stat(own_block(false, OWN_PICTURE, number, 5, runs), BUS_STAT_OK, "the picture's runs could not be read", number);
    if ((runs[0] & 0xff) != (number & 0xff) || ((runs[0] >> 8) & 0xff) != runs_want) {
        fail("the picture's runs have another number or count", runs[0]);
    }

    for (uint32_t r = 0; r < runs_want; ++r) {
        uint32_t addr = runs[1 + 2 * r];
        uint32_t count = runs[2 + 2 * r] >> 16;
        uint32_t from = runs[2 + 2 * r] & 0xffff;
        if (addr < LOW_BYTES || from % 4 != 0 || count == 0 || from / 4 + count > PICTURE_STAGE_WORDS) {
            fail("a run of the picture does not lie in the FPGA's memory and the stage", addr);
        }
        for (uint32_t i = 0; i < count; i += 64) {
            uint32_t n = count - i < 64 ? count - i : 64;
            uint32_t block[64];
            for (uint32_t k = 0; k < n; ++k) {
                block[k] = sdram[(addr + 4 * (i + k)) / 4];
                if (block[k] != words[from / 4 + i + k]) {
                    fail("a run names a word that is not the picture's", addr + 4 * (i + k));
                }
            }
            expect_stat(own_block(true, PICTURE_STAGE + from + 4 * i, number, n, block), BUS_STAT_OK,
                        "the picture stage refused a block of a run", from + 4 * i);
        }
    }
}

// Writes into the picture stage what it must refuse: a block under every
// other number, and blocks that reach past word 256
static void refuse_picture_blocks(uint32_t number)
{
    uint32_t junk[64];
    for (uint32_t k = 0; k < 64; ++k) {
        junk[k] = rnd();
    }

    for (uint32_t other = 0; other < 256; ++other) {
        if (other != (number & 0xff)) {
            expect_stat(own_block(true, PICTURE_STAGE + 4, other, 64, junk), BUS_STAT_ERROR,
                        "the picture stage took a block under another number", other);
        }
    }
    expect_stat(own_block(true, PICTURE_STAGE + 4 * 256, number, 2, junk), BUS_STAT_ERROR,
                "the picture stage took words 256 and 257", number);
    expect_stat(own_block(true, PICTURE_STAGE + 4 * 257, number, 1, junk), BUS_STAT_ERROR,
                "the picture stage took word 257", number);
    expect_stat(own_block(true, PICTURE_STAGE + 4 * 194, number, 64, junk), BUS_STAT_ERROR,
                "the picture stage took words 194 to 257", number);
    expect_stat(own_block(true, PICTURE_STAGE + 0x3FF, number, 1, junk), BUS_STAT_ERROR,
                "the picture stage took a word at an address that is not a multiple of 4", number);
}

// Draws `words` as the bridge must have drawn them, and compares
static void check_drawn(const uint32_t *words)
{
    memset(expected_scr, 0, sizeof(expected_scr));
    bridge_draw_picture(expected_scr, RAM_BYTES, 0, 0, BLIT_VALUE, words);
    for (uint32_t i = 0; i < RP_SCR_SIZE / 4; ++i) {
        if (bridge.scr[i] != expected_scr[i]) {
            fail("the frame memory differs from the picture", i);
        }
    }
}

// A picture of 128 x 64 whose word 0 lies in the FPGA's memory: STAGE names
// word 0, then the runs; the stage takes the picture's own blocks alone
static void test_far_picture(void)
{
    test_case = "a picture in the FPGA's memory";
    uint32_t words[PICTURE_STAGE_WORDS];
    uint32_t src = LOW_BYTES + 0x40;
    uint32_t n = put_picture(src, RP_SCR_WIDTH, RP_SCR_HEIGHT, words);
    if (n != PICTURE_STAGE_WORDS) {
        fail("the largest picture does not have 257 words", n);
    }

    uint32_t answer;
    chip_write(RP_SCR_SRC_ADDR, src);
    chip_seq ^= HDR_SEQ;
    uint8_t hdr = HDR_WRITE | HDR_KERNEL | SIZE_WORD | chip_seq;
    expect_stat(blit(hdr, &answer), BUS_STAT_STAGE, "the blit was not answered STAGE", hdr);
    uint32_t number = answer >> 24;
    if (number == 0 || (answer & 0xffffff) != src) {
        fail("STAGE does not name a number and word 0", answer);
    }

    // Word 0 alone, and nothing under another number
    expect_stat(own_block(true, PICTURE_STAGE, number + 1, 1, words), BUS_STAT_ERROR,
                "the picture stage took word 0 under another number", number + 1);
    expect_stat(own_block(true, PICTURE_STAGE, number, 1, words), BUS_STAT_OK,
                "the picture stage refused word 0", number);

    // The request again before the runs have come: the same STAGE
    uint32_t again;
    expect_stat(blit(hdr, &again), BUS_STAT_STAGE, "the blit drew before the runs came", hdr);
    if (again != answer) {
        fail("the blit again got another STAGE", again);
    }

    copier_bring_runs(number, words, 1);
    refuse_picture_blocks(number);

    expect_stat(blit(hdr, &again), BUS_STAT_OK, "the blit did not draw when the runs had come", hdr);
    check_drawn(words);
}

// A picture whose word 0 lies below the window and whose rest lies above:
// STAGE carries all ones, and the runs are known at once
static void test_split_picture(void)
{
    test_case = "a picture across the window";
    uint32_t words[PICTURE_STAGE_WORDS];
    uint32_t src = LOW_BYTES - 0x200;
    put_picture(src, RP_SCR_WIDTH, RP_SCR_HEIGHT, words);

    uint32_t answer;
    chip_write(RP_SCR_SRC_ADDR, src);
    chip_seq ^= HDR_SEQ;
    uint8_t hdr = HDR_WRITE | HDR_KERNEL | SIZE_WORD | chip_seq;
    expect_stat(blit(hdr, &answer), BUS_STAT_STAGE, "the blit was not answered STAGE", hdr);
    uint32_t number = answer >> 24;
    if (number == 0 || (answer & 0xffffff) != 0xffffff) {
        fail("STAGE does not carry all ones for a word 0 below the window", answer);
    }

    copier_bring_runs(number, words, 1);
    refuse_picture_blocks(number);

    uint32_t again;
    expect_stat(blit(hdr, &again), BUS_STAT_OK, "the blit did not draw when the runs had come", hdr);
    check_drawn(words);
}

// A new blit, `OWN_RETIRE` and the reset each end the live picture, whose
// number the stage refuses from then on; the numbers are never 0. The new
// blits follow each other with no other request between, as when the chip
// has given each up, so that each has the other sequence bit.
static void test_picture_ends(void)
{
    test_case = "the end of a picture";
    uint32_t words[PICTURE_STAGE_WORDS];
    uint32_t src = LOW_BYTES + 0x1000;
    put_picture(src, 32, 8, words);

    uint32_t answer;
    uint32_t last = 0;
    chip_write(RP_SCR_SRC_ADDR, src);
    for (uint32_t i = 0; i < 600; ++i) {
        chip_seq ^= HDR_SEQ;
        expect_stat(blit(HDR_WRITE | HDR_KERNEL | SIZE_WORD | chip_seq, &answer), BUS_STAT_STAGE,
                    "the blit was not answered STAGE", src);
        uint32_t number = answer >> 24;
        if (number == 0 || number == last) {
            fail("a new picture got the number 0 or the number before it", number);
        }
        if (last != 0) {
            expect_stat(own_block(true, PICTURE_STAGE, last, 1, words), BUS_STAT_ERROR,
                        "the stage took a block of the picture before", last);
        }
        last = number;
    }

    expect_stat(own_word(OWN_RETIRE, 0, 0), BUS_STAT_OK, "OWN_RETIRE was refused", 0);
    expect_stat(own_block(true, PICTURE_STAGE, last, 1, words), BUS_STAT_ERROR,
                "the stage took a block after OWN_RETIRE", last);

    expect_stat(new_blit(src, &answer), BUS_STAT_STAGE, "the blit was not answered STAGE", src);
    chip_reset();
    expect_stat(own_block(true, PICTURE_STAGE, answer >> 24, 1, words), BUS_STAT_ERROR,
                "the stage took a block after the reset", answer >> 24);
}


/* The Sums of a Sector Across the Window */

// Puts random bytes in sector `sec` of the flash and returns them
static const uint8_t *fill_sector(uint32_t sec)
{
    uint8_t *bytes = &flash[DISK_FLASH_OFF + sec * RP_DISK_SEC_SIZE];
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; ++i) {
        bytes[i] = (uint8_t) rnd();
    }

    return bytes;
}

// Has the chip give the command `cmd` for sector `sec` and the buffer at
// `buf`, and core 0 and the copier do it
static void disk_command(uint32_t cmd, uint32_t sec, uint32_t buf)
{
    chip_write(RP_DISK_SEC_ADDR, sec);
    chip_write(RP_DISK_BUF_ADDR, buf);
    chip_write(RP_DISK_CMD_ADDR, cmd);
    if (!bridge_disk_is_busy(&bridge)) {
        fail("the command did not start", cmd);
    }

    disk_work(); // the part below the window in place, the order for the rest
    copier_move();
    disk_work(); // the end of the command
    if (bridge_disk_is_busy(&bridge)) {
        fail("the command did not end with its order", cmd);
    }
}

// Reads a sector into a buffer across the window and has the chip write the
// sum of what it has got. `flip` names the word whose read gets bit 0
// flipped, or is -1.
static void read_sector(uint32_t buf, int flip)
{
    const uint8_t *sector = fill_sector(3);
    disk_command(RP_DISK_CMD_READ, 3, buf);

    if (flip >= 0) {
        chip_write(RP_FLIP_ADDR, (uint32_t) flip + 1);
    }
    uint32_t sum = 0;
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; i += 4) {
        uint32_t value = chip_read(buf + i);
        uint32_t want = (uint32_t) sector[i] | ((uint32_t) sector[i + 1] << 8) | ((uint32_t) sector[i + 2] << 16) |
                        ((uint32_t) sector[i + 3] << 24);
        if (value != (i / 4 == (uint32_t) flip ? want ^ 1 : want)) {
            fail("the chip read another word than the sector's", buf + i);
        }
        sum += value;
    }
    chip_write(RP_DISK_SUM_ADDR, sum);

    uint32_t stat = chip_read(RP_DISK_STAT_ADDR);
    if (stat != (flip >= 0 ? RP_DISK_FLAG_SUM : 0)) {
        fail("the read's sum was judged wrongly", stat);
    }
}

// Writes a sector from a buffer across the window, whose sum the chip gives
// first; `flip` names the word whose write gets bit 0 flipped, or is -1.
// The bridge must refuse the write if a word was flipped, and leave the
// sector as it was.
static void write_sector(uint32_t buf, int flip)
{
    uint8_t before[RP_DISK_SEC_SIZE];
    uint8_t *sector = &flash[DISK_FLASH_OFF + 5 * RP_DISK_SEC_SIZE];
    memcpy(before, fill_sector(5), RP_DISK_SEC_SIZE);

    uint32_t words[RP_DISK_SEC_SIZE / 4];
    uint32_t sum = 0;
    if (flip >= 0) {
        chip_write(RP_FLIP_ADDR, (uint32_t) flip + 1);
    }
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE / 4; ++i) {
        words[i] = rnd();
        sum += words[i];
        chip_write(buf + 4 * i, words[i]);
    }
    chip_write(RP_DISK_SUM_ADDR, sum);
    disk_command(RP_DISK_CMD_WRITE, 5, buf);

    uint32_t stat = chip_read(RP_DISK_STAT_ADDR);
    if (flip >= 0) {
        if (stat != (RP_DISK_FLAG_ERROR | RP_DISK_FLAG_SUM)) {
            fail("a write with a flipped word was not refused", stat);
        }
        if (memcmp(sector, before, RP_DISK_SEC_SIZE) != 0) {
            fail("a refused write changed the sector", (uint32_t) flip);
        }
    } else if (stat != 0 || memcmp(sector, words, RP_DISK_SEC_SIZE) != 0) {
        fail("a write whose sum is right did not write the sector", stat);
    }
}

// Writes a sector from a buffer across the window as a driver older than the
// sums does, with no sum since the command before it. The bridge must write it.
static void write_sector_unsummed(uint32_t buf)
{
    fill_sector(5);
    uint8_t *sector = &flash[DISK_FLASH_OFF + 5 * RP_DISK_SEC_SIZE];

    uint32_t words[RP_DISK_SEC_SIZE / 4];
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE / 4; ++i) {
        words[i] = rnd();
        chip_write(buf + 4 * i, words[i]);
    }
    disk_command(RP_DISK_CMD_WRITE, 5, buf);

    uint32_t stat = chip_read(RP_DISK_STAT_ADDR);
    if (stat != 0 || memcmp(sector, words, RP_DISK_SEC_SIZE) != 0) {
        fail("a write with no sum did not write the sector", stat);
    }
}

static void test_sums(void)
{
    uint32_t buf = LOW_BYTES - 0x800;
    uint32_t low_words = (LOW_BYTES - buf) / 4;
    const int flips[] = { -1, 0, (int) low_words - 1, (int) low_words, RP_DISK_SEC_SIZE / 4 - 1 };

    for (size_t k = 0; k < sizeof(flips) / sizeof(flips[0]); ++k) {
        test_case = "the sum of a read across the window";
        read_sector(buf, flips[k]);
        test_case = "the sum of a write across the window";
        write_sector(buf, flips[k]);
    }

    test_case = "a write with no sum after a read whose sum was checked";
    read_sector(buf, -1);
    write_sector_unsummed(buf);
    test_case = "a write with no sum after a read with no sum, as from a driver older than the sums";
    disk_command(RP_DISK_CMD_READ, 3, buf);
    write_sector_unsummed(buf);
}


/* A Block Late for Its Order */

// A write across the window whose order fails while a block of the FPGA's
// comes into the copy stage. Core 0 cancels the order 5 ms after its time
// ran out, as when it was busy, and must keep the stage until
// `ORDER_LATE_US` after the cancel, by when the block has landed.
static void test_late_block(void)
{
    test_case = "a block that came in as its order failed";
    uint32_t buf = LOW_BYTES - 0x800;
    fill_sector(5);
    chip_write(RP_DISK_SEC_ADDR, 5);
    chip_write(RP_DISK_BUF_ADDR, buf);
    chip_write(RP_DISK_CMD_ADDR, RP_DISK_CMD_WRITE);
    disk_work(); // the part below the window into the stage, the order for the rest

    // The copier reads the order, and the count of its first block comes
    // in while the order is live: the server puts the words in the stage
    uint32_t order[3];
    expect_stat(own_block(false, OWN_ORDER, 0, 3, order), BUS_STAT_OK, "the order could not be read", 0);
    uint32_t number = order[0] & ~ORDER_TO_STAGE;
    uint8_t hdr = HDR_WRITE | HDR_KERNEL | HDR_OWN | SIZE_BLOCK;
    uint32_t addr = ((number & 0xff) << 24) | (COPY_STAGE + (order[2] & 0xffff));
    uint32_t *at = own_place(hdr, addr, BLOCK_WORDS);
    if (at == NULL) {
        fail("the copy stage took no block of the live order", number);
    }

    timer_model.timerawl += ord_wait_us + 5000;
    disk_work(); // the cancel
    timer_model.timerawl += ORDER_LATE_US - 1;
    disk_work();
    if (!bridge_disk_is_busy(&bridge)) {
        fail("the command ended while a block could still land in the stage", ORDER_LATE_US - 1);
    }

    // The block lands, and its answer is an error
    for (uint32_t k = 0; k < BLOCK_WORDS; ++k) {
        at[k] = rnd();
    }
    const uint32_t *out;
    uint32_t out_cnt;
    expect_stat((uint8_t) own_serve(hdr, addr, BLOCK_WORDS, at, &out, &out_cnt), BUS_STAT_ERROR,
                "the copy stage took a block after its order failed", number);

    timer_model.timerawl += 1;
    disk_work();
    if (bridge_disk_is_busy(&bridge)) {
        fail("the command did not end ORDER_LATE_US after its order failed", ORDER_LATE_US);
    }
    if ((chip_read(RP_DISK_STAT_ADDR) & RP_DISK_FLAG_ERROR) == 0) {
        fail("the failed order did not end the command with an error", number);
    }
}

int main(void)
{
    bridge.rom = NULL;
    bridge.high = high;
    bridge.rom_len = 0;
    chip_reset();

    test_far_picture();
    test_split_picture();
    test_picture_ends();
    test_sums();
    test_late_block();

    printf("stage_test: the picture stage took only its picture's words 0 to 256, the sums caught every flipped word of a sector across the window, a write with no sum was written as an older driver needs, and a failed order kept the stage until its last block had landed\n");

    return EXIT_SUCCESS;
}

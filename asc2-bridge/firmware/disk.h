/*
    The disk's work on core 0: a command copies a sector between the flash
    and the buffer in RAM, while core 1 serves the bus. With an FPGA between
    (`BRIDGE_PAIRED`), the part of the buffer at or above `ram_low` is in the
    FPGA's RAM, and a copy order moves it through the stage.

    The includer gives the flash: `flash_bytes` for the bytes of the flash at
    an offset, `flash_write_sector`, `flash_write_ram_sector` and
    `flash_has_ram_sector`.
*/
#ifndef BRIDGE_DISK_H
#define BRIDGE_DISK_H

static uint32_t disk_reads;
static uint32_t disk_writes;
static uint32_t disk_errors;
static uint32_t write_sum_errors; // writes refused since the buffer did not have the sum that the CPU gave
static uint32_t write_sum_time_us; // when the last of them was, in microseconds since the chip's reset
static uint32_t write_sum_sec;    // its sector

/*
    The last disk errors, for the monitor's `faults`: the command, the sector,
    the buffer and the case of each. Error `n` of `disk_errors`, counted from
    0, is entry `n % DISK_ERROR_LOG_SIZE`. An RP2040 keeps four: its RAM is
    full with the RAM of the chip and the image of its program
    (`CMakeLists.txt`), and eight left it 20 bytes short.
*/
#if PICO_RP2040
#define DISK_ERROR_LOG_SIZE 4u
#else
#define DISK_ERROR_LOG_SIZE 8u
#endif
#define DISK_ERROR_INVALID  0u // no such command or sector, or the buffer is not in RAM
#define DISK_ERROR_SUM      1u // the buffer of a write did not have the sum that the CPU gave
#define DISK_ERROR_FLASH    2u // the flash did not take the sector
#define DISK_ERROR_REFUSED  3u // the FPGA refused the copy order
#define DISK_ERROR_ORDER    4u // the copy order did not end in its time

typedef struct disk_error
{
    uint32_t time_us; // microseconds since the chip's reset
    uint32_t kind;    // one of the `DISK_ERROR_` numbers
    uint32_t cmd;
    uint32_t sec;
    uint32_t buf;
} disk_error_t;

static disk_error_t disk_error_log[DISK_ERROR_LOG_SIZE];

// Counts a command that ends with an error and notes it in the log
static void disk_note_error(uint32_t kind)
{
    disk_error_t *entry = &disk_error_log[disk_errors % DISK_ERROR_LOG_SIZE];
    entry->time_us = timer_hw->timerawl - time_base;
    entry->kind = kind;
    entry->cmd = bridge.disk_cmd;
    entry->sec = bridge.disk_sec;
    entry->buf = bridge.disk_buf;
    ++disk_errors;
}

// Notes a write refused for its sum
static void disk_note_sum_error(void)
{
    ++write_sum_errors;
    write_sum_time_us = timer_hw->timerawl - time_base;
    write_sum_sec = bridge.disk_sec;
}

#ifdef BRIDGE_PAIRED

// The number of the buffer's first word at or above `ram_low`; all its
// words if none is
static uint32_t disk_first_far(void)
{
    uint32_t buf = bridge.disk_buf;
    if (buf >= bridge.ram_low) {
        return 0;
    }
    if (bridge.ram_low - buf >= RP_DISK_SEC_SIZE) {
        return STAGE_WORDS;
    }

    return (bridge.ram_low - buf) / 4;
}

// Starts a command whose buffer reaches the FPGA's RAM. A read puts the
// sector in the stage and the words below `ram_low` in place; a write puts
// those words in the stage. The order moves the rest.
static void disk_order_start(const uint8_t *sec)
{
    uint32_t first = disk_first_far();
    uint32_t buf = bridge.disk_buf;
    bool is_read = bridge.disk_cmd == RP_DISK_CMD_READ;

    if (is_read) {
        memcpy(stage, sec, RP_DISK_SEC_SIZE);
        disk_read_sum = bridge_disk_sum(sec);
        mem_copy_in(buf, stage, 4 * first);
    } else {
        mem_copy_out(stage, buf, 4 * first);
    }
    stage_user = ORDER_DISK;
    disk_state = DISK_ORDER;
    order_post(is_read ? 0 : 1, buf + 4 * first, STAGE_WORDS - first, 4 * first);
}

// Follows the order of a command and ends the command with it. A failed
// order ends the command only when the FPGA can no longer write into the
// buffer.
static void disk_order_work(void)
{
    uint32_t stat = 0;
    uint32_t kind = 0;
    uint32_t sum = 0;

    if (disk_state == DISK_ORDER) {
        uint32_t end = order_state();
        if (end == ORDER_LIVE) {
            return;
        }
        if (end == ORDER_FAILED) {
            disk_state = DISK_LATE;
            return;
        }

        uint32_t off = DISK_FLASH_OFF + (bridge.disk_sec * RP_DISK_SEC_SIZE);
        if (end == ORDER_REFUSED) {
            stat = RP_DISK_FLAG_ERROR;
            kind = DISK_ERROR_REFUSED;
        } else if (bridge.disk_cmd == RP_DISK_CMD_READ) {
            sum = disk_read_sum;
            ++disk_reads;
        } else if (bridge.disk_write_checked && bridge_disk_sum((const uint8_t *) stage) != bridge.disk_sum) {
            stat = RP_DISK_FLAG_ERROR | RP_DISK_FLAG_SUM;
            kind = DISK_ERROR_SUM;
            disk_note_sum_error();
        } else {
            if (!flash_write_sector(off, (const uint8_t *) stage) ||
                memcmp(flash_bytes(off), stage, RP_DISK_SEC_SIZE) != 0) {
                stat = RP_DISK_FLAG_ERROR;
                kind = DISK_ERROR_FLASH;
            } else {
                ++disk_writes; // a refused write counts as an error, not as a write
            }
        }
    } else if (order_is_late()) {
        return;
    } else {
        stat = RP_DISK_FLAG_ERROR;
        kind = DISK_ERROR_ORDER;
    }
    if (stat != 0) {
        disk_note_error(kind);
    }

    stage_user = 0;
    disk_state = DISK_DIRECT;
    bridge_disk_finish(&bridge, stat, sum);
}

#endif

// Does the work of a disk command: copies a sector between the flash and the
// buffer in RAM. The bus is served meanwhile.
static void disk_work(void)
{
    // A server that the watch has stopped is started anew first
    if (!bridge_disk_is_busy(&bridge) || is_server_stopped) {
        return;
    }
#ifdef BRIDGE_PAIRED
    if (disk_state != DISK_DIRECT) {
        disk_order_work();
        return;
    }
#endif

    uint32_t stat = 0;
    uint32_t kind = 0;
    uint32_t sum = 0;
    if (!bridge_disk_is_valid(&bridge, DISK_SECS)) {
        stat = RP_DISK_FLAG_ERROR;
        kind = DISK_ERROR_INVALID;
    } else {
        uint32_t off = DISK_FLASH_OFF + (bridge.disk_sec * RP_DISK_SEC_SIZE);
        const uint8_t *sec = flash_bytes(off);
#ifdef BRIDGE_PAIRED
        if (bridge.disk_buf + RP_DISK_SEC_SIZE > bridge.ram_low) {
            disk_order_start(sec);
            return;
        }
#endif
        if (bridge.disk_cmd == RP_DISK_CMD_READ) {
            mem_copy_in(bridge.disk_buf, sec, RP_DISK_SEC_SIZE);
            sum = bridge_disk_sum(sec);
            ++disk_reads;
        } else if (!bridge_disk_write_ok(&bridge)) {
            // The CPU has read another buffer than the bridge has in RAM
            stat = RP_DISK_FLAG_ERROR | RP_DISK_FLAG_SUM;
            kind = DISK_ERROR_SUM;
            disk_note_sum_error();
        } else {
            if (!flash_write_ram_sector(off, bridge.disk_buf) ||
                !flash_has_ram_sector(sec, bridge.disk_buf)) { // or the flash did not take the bytes
                stat = RP_DISK_FLAG_ERROR;
                kind = DISK_ERROR_FLASH;
            } else {
                ++disk_writes; // a refused write counts as an error, not as a write
            }
        }
    }
    if (stat != 0) {
        disk_note_error(kind);
    }

    bridge_disk_finish(&bridge, stat, sum);
}

#ifdef BRIDGE_PAIRED

// Reads `count` words of the FPGA's RAM at `addr` into `words` by a copy
// order, after the disk's order if one runs. False if the order fails, when
// the FPGA can no longer write into the stage.
static bool order_read(uint32_t addr, uint32_t count, uint32_t *words)
{
    while (disk_state != DISK_DIRECT) {
        if (is_server_stopped) {
            return false; // the main loop starts the server anew, which ends the disk's order
        }
        disk_work();
    }
    stage_user = ORDER_MONITOR;
    order_post(1, addr, count, 0);

    uint32_t end = order_state();
    while (end == ORDER_LIVE) {
        end = order_state();
    }
    if (end == ORDER_DONE) {
        memcpy(words, stage, 4 * count);
    }
    while (end == ORDER_FAILED && order_is_late()) {
    }
    stage_user = 0;

    return end == ORDER_DONE;
}

// Writes `count` words from `words` into the FPGA's RAM at `addr` by a copy
// order, after the disk's order if one runs. False if the order fails, when
// the FPGA can no longer write into its RAM.
static bool order_write(uint32_t addr, uint32_t count, const uint32_t *words)
{
    while (disk_state != DISK_DIRECT) {
        if (is_server_stopped) {
            return false; // the main loop starts the server anew, which ends the disk's order
        }
        disk_work();
    }
    stage_user = ORDER_MONITOR;
    memcpy(stage, words, 4 * count);
    order_post(0, addr, count, 0);

    uint32_t end = order_state();
    while (end == ORDER_LIVE) {
        end = order_state();
    }
    while (end == ORDER_FAILED && order_is_late()) {
    }
    stage_user = 0;

    return end == ORDER_DONE;
}

#endif

#endif

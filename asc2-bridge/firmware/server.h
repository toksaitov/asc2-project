/*
    Core 1 of the bridge: the bus server, and what core 0 shares with it.
    `bridge.c` includes this file after its `bridge`, and a bench on another
    computer includes it with registers of its own in the place of the
    RP2040's. With an FPGA between (`BRIDGE_PAIRED`), the server takes the
    FPGA's own requests too, which `paired.h` serves.
*/
#ifndef BRIDGE_SERVER_H
#define BRIDGE_SERVER_H

/* Times of the Bus */

#define QUIET_CLOCKS       4096   // chip clocks without a sign of the chip after which the bridge gives a transaction up
#define ACK_REPAIR_FACTOR  24     // times the quiet time until the bridge sets ACK right again, see `bus_recover`
#define ACK_REPAIR_FRESH_US 20    // the level of REQ that an ACK repair goes by is not older than this
#define BUS_ATTEMPTS       4      // number of times that the chip sends a transaction before it gives up

/* PIO */

#define SM               0 // state machine of PIO block 0 that runs the handshake
#define FSTAT_RX_EMPTY   (1u << (PIO_FSTAT_RXEMPTY_LSB + SM))
#define FSTAT_TX_FULL    (1u << (PIO_FSTAT_TXFULL_LSB + SM))
#define CTRL_SM_ENABLE   (1u << (PIO_CTRL_SM_ENABLE_LSB + SM))
#define CTRL_SM_RESTART  (1u << (PIO_CTRL_SM_RESTART_LSB + SM))

// Command words of the handshake, see `rpbus.pio`
#define RX_SHIFT         24 // a sample of the state machine has the byte of the bus on top: its IN pins start at REQ and wrap around
#define CMD_RECV         0u
#define CMD_DRIVE(byte)  ((uint32_t) (byte) | 0x100u | (0xffu << 9))

/* Records for the Monitor */

#define TRACE_SIZE       32     // requests that `trace` shows
#define FAULT_LOG_SIZE   8      // faults kept for the monitor, a power of 2
#define FAULT_QUIET      0u     // the chip went quiet in the middle of a request
#define FAULT_LATE       1u     // the answer was ready too late
#define FAULT_ANSWER     2u     // the chip went quiet in the middle of the answer
#define FAULT_GUARD      3u     // the chip drove the bus when the bridge was about to answer
#define FAULT_IDLE_GUARD 4u     // the same while the bridge waited for a header

typedef struct bus_stats
{
    volatile uint32_t requests;    // transactions answered
    volatile uint32_t repeats;     // requests that repeated the one before and got its kept answer
    volatile uint32_t recoveries;  // transactions given up, for any of the reasons below
    volatile uint32_t quiet;       // the chip went quiet in the middle of a request
    volatile uint32_t late;        // the answer was ready too late to be sent safely
    volatile uint32_t lost;        // answers held back on the order of the test register
    volatile uint32_t guard;       // the chip said that it drives when the bridge was about to
    volatile uint32_t ack_repairs; // ACK set equal to REQ after an unanswered change of REQ
} bus_stats_t;

typedef struct trace_entry
{
    uint32_t hdr;
    uint32_t addr;
    uint32_t data; // value written, or value read
    uint32_t stat; // answer
} trace_entry_t;

// A transaction that the bridge gave up, as the bridge saw it
typedef struct fault_entry
{
    uint32_t request;  // number of requests served before it
    uint32_t kind;     // one of the `FAULT_` numbers
    uint32_t hdr;
    uint32_t addr;
    uint32_t wdata;
    uint32_t done;     // bytes after the header that came, or steps of the answer that the chip took
    uint32_t wanted;
    uint32_t pins;     // levels of the pins at that moment
    uint32_t flash;    // 1: core 0 had the flash off then, erasing or programming it
    uint32_t next_hdr; // the request that followed
    uint32_t next_addr;
    uint32_t next_wdata;
    uint32_t has_next;
} fault_entry_t;

/* Shared by the Cores */

static volatile bool is_server_running;
static volatile uint32_t quiet_us;  // `QUIET_CLOCKS` in microseconds
static volatile uint32_t ack_repair_us;
static volatile uint32_t time_base; // timer value at the reset of the chip

static volatile bool is_broken;       // a transaction was given up, and no request has come since
static volatile uint32_t broken_time; // timer value when it was

// Core 0 raises `flash_req` before it turns the flash off, and core 1 copies
// it to `flash_ack` at a place where it runs from RAM
static volatile uint32_t flash_req;
static volatile uint32_t flash_ack;

// The bus server counts in `server_beat` at every turn of each of its
// loops. A timer interrupt of core 0 watches the count while
// `is_server_watched` is set. A count that stands still means a server that
// has stopped, maybe in the middle of an answer with the bus driven, where
// the chip would drive against it at its next try. The interrupt then
// stops the state machine, turns the outputs of the bus off, and sets
// `is_server_stopped`; the main loop resets the chip and starts the server
// again. The chip tries again 131072 clocks after its last change of REQ,
// 2.6 ms at 50 MHz; the bus is off within 0.75 ms.
static volatile uint32_t server_beat;
static volatile bool is_server_watched;
static volatile bool is_server_stopped;
static volatile uint32_t server_stop_why; // 0: the server stood still; 1: requests got no answer
static volatile uint32_t watch_time;      // timer value of the watch's last look
static volatile bool is_hang_asked;       // the test of the monitor: the server stops in its next answer
static volatile bool is_deaf_asked;       // the test of the monitor: the state machine stays off, also through a recovery
static volatile uint32_t hang_time;       // timer value when it did
static volatile uint32_t hang_off_us;     // time from then until the bus was off

// Core 0 sets `is_step_armed` for a step, and core 1 raises STOP at the next
// instruction fetch and clears it
static volatile bool is_step_armed;
static volatile uint32_t fetch_cnt; // instruction fetches since the reset of the chip

// Core 1 sets `is_button_reset` when it sees the line of the reset low: the reset button of the demo board is down
static volatile bool is_button_reset;

static bus_stats_t bus_stats;
static trace_entry_t trace[TRACE_SIZE];
static volatile uint32_t trace_cnt;
static fault_entry_t faults[FAULT_LOG_SIZE];
static volatile uint32_t fault_cnt;

// Instructions that core 1 gives the state machine when it recovers. Core 0
// encodes them, so that core 1 calls nothing in the flash.
static uint32_t pio_offset;
static uint32_t inst_clear_osr;
static uint32_t inst_release;
static uint32_t inst_jmp_rise;
static uint32_t inst_jmp_fall;
static uint32_t inst_ack_low;
static uint32_t inst_ack_high;

#ifdef BRIDGE_PAIRED
#include "paired.h"
#endif

/*
    Core 1: The Bus Server

    Everything in this part runs from RAM and calls nothing in the flash: no
    `switch`, no division, no library call. Core 0 turns the flash off while
    it erases and programs a sector of the disk.
*/

static __force_inline void flash_sync(void)
{
    server_beat = server_beat + 1u;

    uint32_t req = flash_req;
    if (req != flash_ack) {
        __dmb();
        flash_ack = req;
#ifdef BRIDGE_PSRAM
        // The PSRAM is out of reach while the flash is written: wait,
        // beating for the watch of core 0, until core 0 is done. The CPU
        // stands at rest with STOP high meanwhile and asks for nothing. With
        // the RAM in the array instead, the server goes on.
        while (is_ram_in_psram && req != 0 && (req = flash_req) != 0) {
            server_beat = server_beat + 1u;
        }
        __dmb();
        flash_ack = req;
#endif
    }
}

static __force_inline void irq_line_update(void)
{
    if (bridge_get_irq_line(&bridge)) {
        sio_hw->gpio_set = IRQ_MASK;
    } else {
        sio_hw->gpio_clr = IRQ_MASK;
    }
}

// Takes a sample of the state machine: the byte of the bus
static __force_inline uint32_t rx_take(void)
{
    return pio0_hw->rxf[SM] >> RX_SHIFT;
}

/*
    The reset button of the demo board is down, or was for a moment. The chip
    starts anew when it goes up and drives the bus 15 clocks later, so the
    state machine stops and releases the bus at once. ACK keeps its level,
    which the chip takes as the start. Core 0 resets the machine when the
    button is up, and this core waits until then.
*/
static void __not_in_flash_func(button_reset)(void)
{
    hw_clear_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
    pio0_hw->sm[SM].instr = inst_clear_osr;
    pio0_hw->sm[SM].instr = inst_release; // the pins of the bus become inputs
    is_button_reset = true;

    for (;;) {
        flash_sync();
    }
}

// Core 0 has taken the bus from this core (`server_watch`): the core
// touches the state machine no more and waits for its reset
static void __not_in_flash_func(server_park)(void)
{
    for (;;) {
        __asm volatile ("nop");
    }
}

#ifdef BRIDGE_WINDOW
// The chip runs with no FPGA between, and the bridge keeps only the window.
// The state machine stops and releases the bus, and core 0 holds the chip in
// reset.
static void __not_in_flash_func(server_hold)(void)
{
    hw_clear_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
    pio0_hw->sm[SM].instr = inst_clear_osr;
    pio0_hw->sm[SM].instr = inst_release;
    is_hold_asked = true;

    for (;;) {
        flash_sync();
    }
}
#endif

// Starts the state machine anew with empty FIFOs, waiting for REQ to leave
// `level`, and with a receive for the next header, unless core 0 has taken
// the bus
static __force_inline void bus_restart(uint32_t level)
{
    if (is_server_stopped) {
        server_park();
    }
    hw_set_bits(&pio0_hw->ctrl, CTRL_SM_RESTART);
    hw_xor_bits(&pio0_hw->sm[SM].shiftctrl, PIO_SM0_SHIFTCTRL_FJOIN_RX_BITS);
    hw_xor_bits(&pio0_hw->sm[SM].shiftctrl, PIO_SM0_SHIFTCTRL_FJOIN_RX_BITS);
    pio0_hw->sm[SM].instr = level ? inst_jmp_fall : inst_jmp_rise;
    if (!is_deaf_asked) {
        hw_set_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
    }
    pio0_hw->txf[SM] = CMD_RECV;
}

/*
    Gives a transaction up. The state machine stops and releases the bus at
    once, and ACK keeps its level. When REQ has been still for the quiet
    time, the handshake starts again at the level that REQ has, with a
    receive waiting, so that the next change of REQ is taken as a header.
    The chip repeats a request that got no answer.

    The state machine answers an event by setting ACK to the new level of
    REQ, so between transactions the two are equal. If the bridge gave up
    without an answer to the last change of REQ, they differ, and the first
    answer after the restart would set ACK to the level it has: the chip
    would see nothing. ACK is then set equal to REQ first, in the middle of
    the time in which the chip does not listen: the chip waits 65536 clocks
    for the missing answer and then stays quiet for 65536 clocks, in which
    it takes the level of ACK as it is. `ACK_REPAIR_FACTOR` quiet times
    after the last change of REQ is that middle. A change of REQ during the
    wait is one more attempt without an answer and starts the wait again.

    On the link to an FPGA (`is_link`) the bridge waits for nothing. The
    FPGA gives a transaction up 64 of its clocks after its last change of
    REQ, and its synchronizers see ACK 128 clocks after that change at the
    earliest, so the bridge, which gives up later, sets ACK equal to REQ at
    once and takes the next change as a header: the FPGA's next try.
*/
static void __not_in_flash_func(bus_recover)(bool is_link)
{
    broken_time = timer_hw->timerawl;
    __dmb();
    is_broken = true;

    if (is_server_stopped) {
        server_park();
    }
    hw_clear_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
    pio0_hw->sm[SM].instr = inst_clear_osr;
    pio0_hw->sm[SM].instr = inst_release; // the pins of the bus become inputs

    uint32_t level = REQ_LEVEL();
    if (is_link) {
        uint32_t ack = (sio_hw->gpio_in >> PIN_ACK) & 1u;
        if (ack != level && !is_deaf_asked) {
            pio0_hw->sm[SM].instr = level ? inst_ack_high : inst_ack_low;
            ++bus_stats.ack_repairs;
        }
        bus_restart(level);
        ++bus_stats.recoveries;
        return;
    }

    uint32_t still_since = timer_hw->timerawl;
    for (;;) {
        uint32_t req = REQ_LEVEL();
        uint32_t now = timer_hw->timerawl;
        if (CHIP_IS_RESET()) {
            button_reset();
        }
        if (req != level) {
            level = req;
            still_since = now;
        }

        uint32_t ack = (sio_hw->gpio_in >> PIN_ACK) & 1u;
        if (ack == level) {
            if (now - still_since >= quiet_us) {
                break;
            }
        } else if (now - still_since >= ack_repair_us && !is_deaf_asked) {
            // The repair goes by the level that REQ has now, read a moment
            // ago: a core that stood still between the look and this line
            // looks again and does not write a level of the past
            if (is_server_stopped) {
                server_park();
            }
            if (REQ_LEVEL() == level && timer_hw->timerawl - now < ACK_REPAIR_FRESH_US) {
                pio0_hw->sm[SM].instr = level ? inst_ack_high : inst_ack_low;
                ++bus_stats.ack_repairs;
                break;
            }
        }

        flash_sync();
    }

    bus_restart(level);
    ++bus_stats.recoveries;
}

// Keeps what the bridge knows about a transaction that it gives up
static __force_inline void fault_note(uint32_t kind, uint32_t hdr, uint32_t addr, uint32_t wdata, uint32_t done, uint32_t wanted)
{
    fault_entry_t *entry = &faults[fault_cnt & (FAULT_LOG_SIZE - 1u)];
    entry->request = bus_stats.requests;
    entry->kind = kind;
    entry->hdr = hdr;
    entry->addr = addr;
    entry->wdata = wdata;
    entry->done = done;
    entry->wanted = wanted;
    entry->pins = PIN_LEVELS();
    entry->flash = flash_ack;
    entry->has_next = 0;
    fault_cnt = fault_cnt + 1u;
}

// The state machine found the chip driving the bus when the bridge was about
// to, and has stopped with its outputs off. The request gets no answer, and
// the chip repeats it.
static void __not_in_flash_func(guard_recover)(bool is_link)
{
    ++bus_stats.guard;
    pio0_hw->irq = 1u;
    bus_recover(is_link);
}

// Tells whether the transactions run by the rules of the link to an FPGA
static __force_inline bool link_is_on(void)
{
#ifdef BRIDGE_PAIRED
    return pair_state == PAIR_FPGA;
#else
    return false;
#endif
}

// The far side's silence after which the bridge gives a transaction up. The
// quiet time is read anew each time: core 0 sets it with the chip's clock.
static __force_inline uint32_t give_up_us(bool is_link)
{
#ifdef BRIDGE_PAIRED
    if (is_link) {
        return LINK_GIVE_UP_US;
    }
#else
    (void) is_link;
#endif
    return quiet_us;
}

// The longest time from the last sign of the far side to the answer
static __force_inline uint32_t serve_us(bool own, bool is_link)
{
#ifdef BRIDGE_PAIRED
    if (is_link) {
        return own ? OWN_SERVE_US : FORWARD_SERVE_US;
    }
#else
    (void) own;
    (void) is_link;
#endif
    return quiet_us;
}

// Waits for the header of the next request. The interrupt line follows the
// devices meanwhile, so that a byte typed while the CPU sleeps wakes it.
static __force_inline uint32_t wait_for_header(void)
{
    while (pio0_hw->fstat & FSTAT_RX_EMPTY) {
        flash_sync();
        irq_line_update();
        if (CHIP_IS_RESET()) {
            button_reset();
        }
        if (pio0_hw->irq & 1u) {
            fault_note(FAULT_IDLE_GUARD, 0, 0, 0, 0, 0);
            guard_recover(link_is_on());
        }
    }

    return rx_take();
}

static void __not_in_flash_func(server)(void)
{
    // The last request with its answer. A request that is equal to it byte
    // for byte is a repeat: the chip never got the answer. It gets the same
    // answer, and the access is not done twice.
    bool has_last = false;
    uint32_t last_hdr = 0;
    uint32_t last_addr = 0;
    uint32_t last_wdata = 0;
    uint32_t last_stat = 0;
    uint32_t last_rdata = 0;
    uint32_t last_lost_left = 0; // attempts at the last request that still get no answer, as the test register asked

    pio0_hw->txf[SM] = CMD_RECV; // for the first header

    for (;;) {
        uint32_t hdr = wait_for_header();

        bool write = (hdr & HDR_WRITE) != 0;
        bool next = (hdr & HDR_NEXT) != 0;
        uint32_t size = 1u << ((hdr >> HDR_SIZE_SHIFT) & HDR_SIZE_MASK);

        uint32_t addr_cnt = next ? 0u : 4u;
        uint32_t recv_cnt = addr_cnt + (write ? size : 0u);
        bool own = false;
        bool is_link = false;

#ifdef BRIDGE_PAIRED
        // A request of the chip that comes first after the reset has no
        // FPGA between: no FPGA pairs once the chip runs
        own = (hdr & HDR_OWN) != 0;
        bool block = size == 8u;
        uint32_t own_cnt = 0;
        uint32_t *own_to = own_in; // where the words of an own write go
        uint32_t own_word = 0;
        if (!own && pair_state == PAIR_NONE) {
#ifdef BRIDGE_WINDOW
            server_hold();
#else
            pair_state = PAIR_ALONE;
#endif
        }
        if (own) {
            addr_cnt = 4u;
            recv_cnt = 4u + (block ? 1u : write ? 4u : 0u);
        }
        is_link = own || pair_state == PAIR_FPGA;
#endif

        /*
            The address and the bytes of a write. The state machine has
            acknowledged the header and waits at each later byte for a
            receive. The FPGA waits for the acknowledgement of a byte only
            64 of its clocks, 2.4 us, from its change of REQ, so the first
            receives go out before this core reads the timer: between the
            header and them it touches only the state machine and RAM.
        */
        uint32_t asked = 0;
        while (asked < recv_cnt && !(pio0_hw->fstat & FSTAT_TX_FULL)) {
            pio0_hw->txf[SM] = CMD_RECV;
            ++asked;
        }
        uint32_t last_sign = timer_hw->timerawl; // time of the last sign of the chip
        is_broken = false;

        uint32_t addr = 0;
        uint32_t wdata = 0;
        uint32_t got = 0;
        bool is_quiet = false;
        while (got < recv_cnt) {
            uint32_t fstat = pio0_hw->fstat;
            if (asked < recv_cnt && !(fstat & FSTAT_TX_FULL)) {
                pio0_hw->txf[SM] = CMD_RECV;
                ++asked;
            }

            if (!(fstat & FSTAT_RX_EMPTY)) {
                uint32_t byte = rx_take();
                if (got < addr_cnt) {
                    addr |= byte << (8u * got);
                } else if (got - addr_cnt < 4u) {
                    wdata |= byte << (8u * (got - addr_cnt));
                }
#ifdef BRIDGE_PAIRED
                // A block of the FPGA: the number of words, then the words
                // of a write, each put at its place in a stage when it is whole
                if (own && block && got == 4u) {
                    own_cnt = byte;
                    recv_cnt += write ? 4u * byte : 0u;
                    uint32_t *at = write ? own_place(hdr, addr, own_cnt) : NULL;
                    own_to = at != NULL ? at : own_in;
                } else if (own && block && got >= 5u && (got - 5u) < 4u * OWN_WORDS) {
                    uint32_t d = got - 5u;
                    own_word = (d & 3u) == 0 ? byte : own_word | (byte << (8u * (d & 3u)));
                    if ((d & 3u) == 3u) {
                        own_to[d >> 2] = own_word;
                    }
                }
#endif
                ++got;
                last_sign = timer_hw->timerawl;
            } else {
                flash_sync();
                if (CHIP_IS_RESET()) {
                    button_reset();
                }
                if (timer_hw->timerawl - last_sign > give_up_us(is_link)) {
                    is_quiet = true;
                    break;
                }
            }
        }
        if (is_quiet) {
            ++bus_stats.quiet;
            fault_note(FAULT_QUIET, hdr, addr, wdata, got, recv_cnt);
            bus_recover(is_link);
            continue;
        }
        if (fault_cnt != 0 && !faults[(fault_cnt - 1u) & (FAULT_LOG_SIZE - 1u)].has_next) {
            fault_entry_t *entry = &faults[(fault_cnt - 1u) & (FAULT_LOG_SIZE - 1u)];
            entry->next_hdr = hdr;
            entry->next_addr = addr;
            entry->next_wdata = wdata;
            entry->has_next = 1;
        }

        /* The access. The next change of REQ hands the bus over, and the state machine holds the chip there. */

        uint32_t stat;
        uint32_t data;
        uint32_t read_cnt = 0; // bytes of the answer after the status
        bool is_lost = false;
#ifdef BRIDGE_PAIRED
        const uint32_t *out = &data; // its words
        if (own) {
            uint32_t out_cnt;
            if (!block) {
                own_in[0] = wdata;
            }
            stat = own_serve(hdr, addr, own_cnt, own_to, &out, &out_cnt);
            if (stat == BUS_STAT_OK && (addr & OWN_PLACE_MASK) == OWN_RETIRE) {
                has_last = false; // the FPGA has given the chip its answer
            }
            read_cnt = stat == BUS_STAT_OK ? 4u * out_cnt : 0u;
        } else
#endif
        if (has_last && hdr == last_hdr && addr == last_addr && wdata == last_wdata) {
            stat = last_stat;
            data = last_rdata;
            is_lost = last_lost_left > 0;
            if (is_lost && --last_lost_left == 0) {
                has_last = false; // after the last attempt the same request is a new transaction
            }
            ++bus_stats.repeats;
        } else {
            data = wdata;
            stat = bridge_access(&bridge, (uint8_t) hdr, addr, timer_hw->timerawl - time_base, &data, &is_lost);
            irq_line_update();

            // A picture that the FPGA brings is answered again when it is in
            // the stage, so the answer STAGE is not kept
            if (stat != BUS_STAT_STAGE) {
                has_last = true;
                last_hdr = hdr;
                last_addr = addr;
                last_wdata = wdata;
                last_stat = stat;
                last_rdata = data;
                last_lost_left = is_lost ? BUS_ATTEMPTS - 1u : 0;
            }

            trace_entry_t *entry = &trace[trace_cnt & (TRACE_SIZE - 1u)];
            entry->hdr = hdr;
            entry->addr = next ? bridge.fetch_addr - size : addr;
            entry->data = data;
            entry->stat = stat;
            trace_cnt = trace_cnt + 1u;

            // A step waits for this fetch. STOP is high before the answer
            // goes out, so the CPU runs the instruction and waits again.
            if ((hdr & (HDR_WRITE | HDR_FETCH)) == HDR_FETCH) {
                fetch_cnt = fetch_cnt + 1u;
                if (is_step_armed) {
                    sio_hw->gpio_set = STOP_MASK;
                    is_step_armed = false;
                }
            }
        }
        if (!own) {
            read_cnt = (stat == BUS_STAT_OK && !write) ? size : 0u;
#ifdef BRIDGE_PAIRED
            read_cnt = stat == BUS_STAT_STAGE ? 4u : read_cnt;
#endif
        }

        // The test register has asked that the chip never get this answer, nor the answer to a repeat
        if (is_lost) {
            ++bus_stats.lost;
            bus_recover(is_link);
            continue;
        }

        // A chip that has waited this long may give up and start again at any moment, and an answer now could meet its next header
        uint32_t took = timer_hw->timerawl - last_sign;
#ifdef BRIDGE_PAIRED
        if (is_link) {
            link_note_service(own, hdr, addr, took);
        }
#endif
        if (took > serve_us(own, is_link)) {
            ++bus_stats.late;
            fault_note(FAULT_LATE, hdr, addr, wdata, 0, 0);
            bus_recover(is_link);
            continue;
        }

        /*
            The answer: the status with the sequence bit of the header and
            its opposite, the bytes of a read that went well, the release of
            the bus, and a receive for the next header. The state machine
            pushes a sample for every one of these events. All are thrown
            away except the next header.

            The status goes out at once, and each later command is made
            when the FIFO has room for it: making the 258 commands of a
            block read first takes over 20 us on an RP2350 at 150 MHz, and
            the FPGA waits 256 of its clocks, 9.5 us, for the status.
        */

        uint32_t cmd_stat = CMD_DRIVE(((hdr & HDR_SEQ) ? 0x80u : 0x40u) | stat);

        // The test of the monitor: the status goes out, the bus stays
        // driven, and this core does nothing more
        if (is_hang_asked) {
            is_hang_asked = false;
            pio0_hw->txf[SM] = cmd_stat;
            hang_time = timer_hw->timerawl;
            for (;;) {
                __asm volatile ("nop");
            }
        }

        uint32_t cmds_cnt = 1u + read_cnt + 2u; // the status, the bytes, the release and the next header
        uint32_t sent = 0;
        uint32_t to_drop = read_cnt + 2u;
        bool is_guarded = false;
        while (sent < cmds_cnt || to_drop != 0) {
            uint32_t fstat = pio0_hw->fstat;
            if (sent < cmds_cnt && !(fstat & FSTAT_TX_FULL)) {
                uint32_t cmd = CMD_RECV;
                if (sent == 0) {
                    cmd = cmd_stat;
                } else if (sent <= read_cnt) {
                    uint32_t i = sent - 1u;
#ifdef BRIDGE_PAIRED
                    cmd = CMD_DRIVE((out[i >> 2] >> (8u * (i & 3u))) & 0xffu);
#else
                    cmd = CMD_DRIVE((data >> (8u * i)) & 0xffu);
#endif
                }
                pio0_hw->txf[SM] = cmd;
                ++sent;
            }

            if (to_drop != 0) {
                if (!(fstat & FSTAT_RX_EMPTY)) {
                    (void) rx_take();
                    --to_drop;
                    last_sign = timer_hw->timerawl;
                } else if (timer_hw->timerawl - last_sign > give_up_us(is_link)) {
                    is_quiet = true;
                    break;
                }
            }

            if (pio0_hw->irq & 1u) {
                is_guarded = true;
                break;
            }
            if (CHIP_IS_RESET()) {
                button_reset();
            }

            flash_sync();
        }
        if (is_guarded) {
            fault_note(FAULT_GUARD, hdr, addr, wdata, read_cnt + 2u - to_drop, read_cnt + 2u);
            guard_recover(is_link);
            continue;
        }
        if (is_quiet) {
            ++bus_stats.quiet;
            fault_note(FAULT_ANSWER, hdr, addr, wdata, read_cnt + 2u - to_drop, read_cnt + 2u);
            bus_recover(is_link);
            continue;
        }

        ++bus_stats.requests;
    }
}

#endif

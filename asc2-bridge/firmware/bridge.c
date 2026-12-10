/*
    The bridge: the firmware of the microcontroller next to the chip of
    Almurut II: the RP2040 or the RP2350 of the bench, or the RP2350 of the
    demo board of Tiny Tapeout.

    The bridge is the chip's link to memory, storage, and peripherals. It
    gives the chip its clock and reset and answers every access of the CPU
    on the bus: RAM, the boot ROM, and the registers of a console, a disk, a
    clock, a screen, and a button (`devices.h`). `asc2-kb/bus-protocol-v1.md`
    describes the bus, and `asc2-kb/bridge-design.md` this program.

    Core 1 serves the bus and does nothing else. It runs from RAM and never
    touches the flash, so a transaction never waits for a flash operation.
    Core 0 does the rest: the USB serial port with the console of the chip
    and the monitor, the work of the disk in the flash, and the watchdog.

    Pins of a Pico on the bench (`pins.h` has those of the other boards):
        GP0     out  reset of the chip, low to reset
        GP1     out  clock of the chip: the system clock divided, from a PWM slice
        GP2-GP9 both bytes of the bus, driven only in the bridge's part of a transaction
        GP10    in   REQ, the strobe of the chip
        GP11    out  ACK, the strobe of the bridge
        GP12    out  IRQ, high while a device requests an interrupt and is enabled
        GP13    out  STOP: while high, the CPU of the chip waits between two instructions
        GP14    out  high while the bridge drives the bytes of the bus
        GP15    in   high while the chip drives them
        GP16    out  clock line of the keyboard that the bridge plays
        GP17    out  data line of that keyboard
        GP18    out  clock of the debug port of the chip
        GP19    out  data input of the debug port
        GP20    in   data output of the debug port
        GP21    out  RST of a display with six pins
        GP22    in   a push button to ground, for the check of the bench
        GP26    both SDA of an SSD1306 display, for the same check
        GP27    out  SCL of that display
        GP28    out  D/C of a display with six pins

    Flash: the firmware from the start, the disk in the last 256 KB (64
    sectors of 4 KB).

    What is typed on the serial port goes to the console of the chip, and
    what the chip prints comes back. The bridge keeps a kilobyte of typed
    bytes for a program that does not read yet, so the lines of a whole
    session can be sent at once. Ctrl-A starts one line for the monitor,
    which answers with a line that begins with "ok" or "err":
        load N         takes a firmware image of N bytes, which follow the answer "ok send"
        run            resets the chip and lets it run
        run stopped    resets the chip and holds its CPU before the first instruction
        save           writes the loaded image into the flash, where the bridge finds it and runs it at power-up
        forget         erases the image that `save` wrote, so that the bridge starts with no image
        halt           holds the chip in reset
        wires          holds the chip in reset and tests the wires to it, as at power-on (`wires.h`); after a
                       failure the chip stays in reset until a test passes
        stop           holds the CPU after the instruction that it runs
        step [N]       lets a stopped CPU run N instructions (1) and shows the requests of each
        go             lets a stopped CPU run
        regs           reads the debug port of the chip: ip, the instruction, cr5, flags, cr0, the state,
                       and every register: r0 to r7, fp, ksp, lr, usp, cr1 to cr4; of a port that the
                       kernel has locked it shows the lock and nothing else
        key B...       sends the bytes B, given in hex, as a keyboard does
        clock N        sets the clock of the chip to the system clock divided by N; the chip must be held
        peek A [N]     shows N words of RAM or of the boot ROM from the physical address A
        poke A V       writes the word V to RAM at the physical address A; the chip must be held
        stat           numbers about the bus and the devices, and the place of the disk in the flash
        trace          the last requests of the chip with their answers
        faults         the last transactions that the bridge gave up, and the last disk errors
        raw            passes every byte unchanged both ways, Ctrl-A and the carriage return too, until the
                       host closes the serial port: for GDB on the console of a kernel with kgdb
        watchdog 0|1   turns the watchdog off or on
        hang           a test: stops the bus server in the middle of an answer, with the bus driven
        deaf           a test: stops the state machine of the bus, so that the requests of the chip get no answer
        oled [TEXT]    shows TEXT on the display, and the button on its last row until the chip shows a frame; with no TEXT a line around the screen
        shift N        tells the display that column N of its memory is the leftmost one on the glass (0 for an SSD1306, 2 for an SH1106)
        button         shows whether the button is down and how often it was pressed
        stepper on|off the button steps the stopped CPU one instruction at a press, and the display shows the address, the instruction, and the flags
        press [MS]     holds the button down for MS milliseconds (100) as a finger does
        frame          shows the frame that went to the display last, a line for a row, `#` for a lit pixel
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/pwm.h"
#include "hardware/structs/io_bank0.h"
#include "hardware/structs/pads_bank0.h"
#include "hardware/structs/pads_qspi.h"
#include "hardware/structs/sio.h"
#include "hardware/structs/timer.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/vreg.h"
#include "pico/bootrom.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/unique_id.h"

#define BRIDGE_INLINE    static __force_inline
#define BRIDGE_CALLED    static __noinline __not_in_flash("server")
#define BRIDGE_TABLE     static __not_in_flash("bridge_tables")
#define BRIDGE_BARRIER() __dmb()

#include "console.h"
#include "devices.h"
#include "pins.h"
#include "rpbus.pio.h"
#include "wires.h"

#define PROGRAM_NAME "bridge"

/* Clocks and Times */

#define SYS_CLOCK_KHZ      150000  // system clock, the one of the RP2350 on a Tiny Tapeout board
#define CHIP_CLOCK_DIV     4       // default divider of the chip's clock: 37.5 MHz
#ifndef BRIDGE_SAFE_START
#define BRIDGE_SAFE_START  0       // 1 makes the chip on the demo board take the safe start (the pin SAFE_N low at its reset)
#endif
#define RESET_CLOCKS       32      // chip clocks of a reset; the bus asks for 20 at least
#define RESET_EDGE_US      200     // time for the line of the reset to fall or to rise on the demo board
#define WIRE_WAIT_US       50      // time for a wire to follow a pull of the bridge: some 50 kilohm against tens of pF
#define MUX_RESET_MS       10      // time of each step of a reset of the demo board's multiplexer
#define MUX_HALF_US        100     // half of the time of a pulse to it
#define WATCHDOG_US        1000000 // time without a new request after a broken transaction until the chip is reset
#define SERVER_WATCH_US    250     // period in which core 0 looks whether the bus server on core 1 still runs
#define SERVER_STILL_TICKS 2       // such looks without a sign of it after which core 0 turns the bus off
#ifndef SERVER_DEAF_TRIES
#define SERVER_DEAF_TRIES  3       // changes of REQ in a row without any change of ACK after which core 0 does the same
#endif
#define WATCH_ALARM        2       // alarm of the timer that calls the watch; the SDK's own alarms use number 3
#define WATCH_IRQ          TIMER_ALARM_IRQ_NUM(timer_hw, WATCH_ALARM)
#define FLASH_WAIT_US      20000   // longest wait of core 0 for core 1's word that it keeps out of the flash
#define LOAD_TIMEOUT_US    2000000 // longest wait for the next byte of an image
#define TYPED_WAIT_US      500000  // longest wait of the serial port for a program that does not take its input
#define STOP_TIMEOUT_US    1000000 // longest wait for a stopped CPU to end its instruction
#define STEP_TIMEOUT_US    1000000 // longest wait for the fetch of a step: a halted CPU fetches when an interrupt comes
#define KBD_HALF_BIT_US    40      // half of the time of a bit of the keyboard: 12.5 kHz
#define DBG_HALF_CLOCKS    6       // chip clocks of half a clock of the debug port; the chip needs 3 to see a level
#define BUTTON_STABLE_US   500     // time that the button keeps a new level before the level counts
#define BUTTON_QUIET_US    20000   // time after it in which the contact may bounce
#define OLED_TIMEOUT_US    20000   // longest time of one message to the display
#define CONSOLE_FRAME_US   40000   // shortest time between two frames of the console on the display

/* Memory */

// The image of a program: the bytes of the boot ROM and then the bytes that
// RAM gets at every reset. An RP2040 has room for 44 KB next to RAM and the frame memory of the screen, an
// RP2350 for the whole ROM.
#if PICO_RP2040
#define IMAGE_SIZE       0xB000
#else
#define IMAGE_SIZE       0x44000
#endif

#define BIN_FMT_MAGIC    0x61736232 /* "asb2" */
#define IMAGE_DATA_ADDR  0x1000     // physical address in RAM of the data section of an image

// The end of the RAM that an image's data may fill: with an FPGA between, the bridge keeps only the window
#ifdef BRIDGE_PAIRED
#define LOAD_END         PAIRED_LOW
#else
#define LOAD_END         mem_size()
#endif

// The disk is the last sectors of the flash, 256 KB. A build may give it
// more: `-DDISK_SECS=920` in CMake gives an RP2350 board with 4 MB of flash
// the disk of Linux that `make board-disk` in `asc2-tests/linux-mmu` writes,
// a kernel of 856 sectors and a file system of 64.
#ifndef DISK_SECS
#define DISK_SECS        64
#endif
#define DISK_FLASH_OFF   (PICO_FLASH_SIZE_BYTES - (DISK_SECS * RP_DISK_SEC_SIZE))

// The image that the bridge keeps in its flash and runs at power-up lies below the disk: a sector with a note about it, then its bytes
#define KEPT_FLASH_OFF   (DISK_FLASH_OFF - IMAGE_SIZE - RP_DISK_SEC_SIZE)
#define KEPT_MAGIC       0x6b657074 /* "kept" */

_Static_assert(DISK_SECS > 0 && (uint64_t) DISK_SECS * RP_DISK_SEC_SIZE + IMAGE_SIZE + RP_DISK_SEC_SIZE < PICO_FLASH_SIZE_BYTES,
               "DISK_SECS leaves no room in the flash for the kept image and the firmware");

// The end of the firmware in the flash, from the SDK's linker script
extern char __flash_binary_end;

// Tells whether the firmware ends below the kept image and the disk. A build
// with more sectors of the disk (`DISK_SECS`) than the flash has room for
// would have them over the firmware, and a write would erase it.
static inline bool flash_fits(void)
{
    return (uintptr_t) &__flash_binary_end - XIP_BASE <= KEPT_FLASH_OFF;
}

// The same check at the link: fits.ld fails the build when the firmware
// reaches past `bridge_kept_off`, the offset of the kept image, which this
// sets. It is never called; its assembler line only defines the symbol.
__attribute__((used)) static void bridge_kept_off_symbol(void)
{
    __asm__ volatile(".globl bridge_kept_off\n.set bridge_kept_off, %c0" : : "i"(KEPT_FLASH_OFF));
}

/* Monitor */

#define MAX_LINE_LEN     64
#define TYPED_SIZE       512  // typed bytes kept for a program that does not read yet
#define MAX_STEPS        256  // instructions of one `step`
#define MAX_KEYS         16   // bytes of one `key`
#define KBD_FRAME_BITS   11   // a start bit, 8 bits of the byte, a parity bit, a stop bit
#define DBG_BITS         644  // bits of the debug port
#define DBG_WORDS        ((DBG_BITS + 31) / 32)
#define DBG_AT_REST      127  // the bit that is set while the CPU is between two instructions
#define DBG_LOCKED       640  // the bit that is set while the kernel has locked the port
#define DBG_SAFE         643  // the bit that is set when the chip has taken the safe start at its reset

/* The Display */

#define OLED_I2C         i2c1
#define OLED_BAUD        400000
#define OLED_ADDR        0x3c // the usual address of an SSD1306; some boards have 0x3d
#define OLED_ADDR_OTHER  0x3d
#define OLED_RAM_WIDTH   132  // columns of the memory of an SH1106; an SSD1306 has 128
#define OLED_SHIFT       2    // first column on the glass: 0 for an SSD1306, 2 for an SH1106, which the bench has
#define OLED_RESET_US    100  // length of the reset pulse, and of the wait after it
#define OLED_HALF_CYCLES 18   // clocks of the Pico in half a clock of the display: 240 ns for a whole one, and an SH1106 needs 250 with the instructions around it
#define OLED_PAGES       8    // bands of 8 rows
#define OLED_COMMAND     0x00 // first byte of a message with commands
#define OLED_DATA        0x40 // first byte of a message with pixels

typedef struct bin_fmt_header
{
    uint32_t magic;
    uint32_t data_sec_size;
    uint32_t text_sec_size;
} bin_fmt_header_t;

static uint8_t image[IMAGE_SIZE] __attribute__((aligned(4)));
static uint8_t high[HIGH_SIZE] __attribute__((aligned(4)));
static uint32_t image_data_off; // offset of the data section in `image`
static uint32_t image_data_size;
static bool has_image;

static bridge_t bridge;

#ifdef BRIDGE_PSRAM
// Whether the RAM of the chip is in the PSRAM, which the flash shuts out
// while it is written. A board where none was found keeps the RAM in its own
// memory and writes the flash as the other builds do. Set at power-up, and
// kept here in RAM for core 1 to read while the flash is off.
static bool is_ram_in_psram;
#endif

#include "server.h"

/* Core 0 Only */

static uint32_t chip_clock_div;
static bool is_watchdog_on = true;
static uint32_t watchdog_resets;
static uint32_t server_stops;            // times that the bus server stopped and core 0 turned the bus off
static uint32_t deaf_stops;              // times that the chip's requests got no answer and core 0 turned the bus off
static uint32_t bus_offs;                // times that the chip gave the bus up (its pin BUS_OFF) and was reset
static bool is_stopped;                  // the monitor holds STOP high
static uint8_t __scratch_x("typed") typed[TYPED_SIZE]; // in the free half of the bank of core 1's stack: typed bytes that wait for room in the console's queue, at their number modulo the size
static uint32_t typed_put;               // number of bytes put there
static uint32_t typed_taken;             // number of bytes that have gone on to the console
static uint32_t typed_lost;              // typed bytes dropped because the program did not take the earlier ones
static bool is_raw;                      // the raw mode of the console, until the host closes the serial port
static bool is_wires_good = true;        // the last test of the wires has passed; the chip runs only then
static bool is_wires_told;               // the host has seen the failure of the test at power-on
static char wires_why[96];               // that failure
static bool is_oled_started;             // the display has taken its first commands
static uint8_t oled_addr;
static bool is_oled_serial;              // the display takes its bytes over a clock and a data line, with no answer
static uint32_t oled_shift = OLED_SHIFT; // column of the display's memory that is the leftmost one on the glass
static uint32_t oled_frames;             // frames sent to the display
static bool is_monitor_frame;            // the display shows that picture
static bool is_button_down;              // the level of the button that has counted last
static bool is_button_valid;             // a level has counted
static bool button_last;                 // the level read last
static uint32_t button_since;            // timer value when that level began
static uint32_t button_counted;          // timer value when a level counted last
static uint32_t button_presses;
static bool is_stepper_on;               // the button steps the stopped CPU, and the display shows where it is
static uint32_t stepper_steps;           // instructions that the button has run
static bool is_press_played;             // the monitor holds the button down
static uint32_t press_end;               // timer value when it lets go

/* Core 0: The Flash */

/*
    Takes the flash from core 1, which may be serving the bus. Core 1 says
    that it keeps out of the flash within one turn of its loops. A server
    that the watch has stopped, or one that says nothing for
    `FLASH_WAIT_US`, never will: the flash is then not touched, and the
    function tells so with false.

    While the flash is off, core 0 takes no interrupt but the watch's, whose
    code and data are in RAM. The watch therefore runs through an erase too,
    and turns the bus off in time if the server stops just then.
*/
static uint32_t flash_irqs[(NUM_IRQS + 31u) / 32u]; // the interrupts that were on before

#if PICO_RP2040
/*
    The SDK's `flash_range_erase` and `flash_range_program` end with a copy
    of the second stage of the boot loader, which puts the flash back into
    the mode in which code runs from it. That code sends its commands with
    no hold of the chip select, so the watch's interrupt between two bytes
    of a command cut the command in two: the flash was left out of that
    mode, and the next fetch from it hung core 0 and with it the bridge.
    These two functions do what the SDK's do, with every interrupt off for
    the boot loader's code only. The ROM's calls hold the chip select by
    hand and bear the watch's interrupt.
*/
static uint32_t __scratch_x("flash_boot2") flash_boot2[64]; // the boot loader's code, copied from the flash
static rom_connect_internal_flash_fn flash_rom_connect;
static rom_flash_exit_xip_fn flash_rom_exit_xip;
static rom_flash_range_erase_fn flash_rom_erase;
static rom_flash_range_program_fn flash_rom_program;
static rom_flash_flush_cache_fn flash_rom_flush;

// Finds the ROM's calls and copies the boot loader's code, before the
// first write and while code runs from the flash
static void flash_calls_init(void)
{
    flash_rom_connect = (rom_connect_internal_flash_fn) rom_func_lookup(ROM_FUNC_CONNECT_INTERNAL_FLASH);
    flash_rom_exit_xip = (rom_flash_exit_xip_fn) rom_func_lookup(ROM_FUNC_FLASH_EXIT_XIP);
    flash_rom_erase = (rom_flash_range_erase_fn) rom_func_lookup(ROM_FUNC_FLASH_RANGE_ERASE);
    flash_rom_program = (rom_flash_range_program_fn) rom_func_lookup(ROM_FUNC_FLASH_RANGE_PROGRAM);
    flash_rom_flush = (rom_flash_flush_cache_fn) rom_func_lookup(ROM_FUNC_FLASH_FLUSH_CACHE);
    for (uint32_t i = 0; i < 64u; ++i) {
        flash_boot2[i] = ((const volatile uint32_t *) XIP_BASE)[i];
    }
}

// Erases `len` bytes of the flash at `off` if `bytes` is NULL, and programs
// them from `bytes` otherwise. It checks the range as the SDK does, and puts
// the pads and the cache's control back as the SDK puts them.
static void __no_inline_not_in_flash_func(flash_call)(uint32_t off, const uint8_t *bytes, uint32_t len)
{
#ifdef PICO_FLASH_SIZE_BYTES
    hard_assert(off + len <= PICO_FLASH_SIZE_BYTES);
#endif
    invalid_params_if(HARDWARE_FLASH, off & ((bytes == NULL ? FLASH_SECTOR_SIZE : FLASH_PAGE_SIZE) - 1u));
    invalid_params_if(HARDWARE_FLASH, len & ((bytes == NULL ? FLASH_SECTOR_SIZE : FLASH_PAGE_SIZE) - 1u));

    volatile uint32_t pads[6];
    for (uint32_t i = 0; i < 6u; ++i) {
        pads[i] = pads_qspi_hw->io[i];
    }
    uint32_t xip_ctrl = xip_ctrl_hw->ctrl;

    flash_rom_connect();
    flash_rom_exit_xip();
    if (bytes == NULL) {
        flash_rom_erase(off, len, FLASH_BLOCK_SIZE, 0xd8u);
    } else {
        flash_rom_program(off, bytes, len);
    }
    flash_rom_flush();

    uint32_t irqs = save_and_disable_interrupts();
    ((void (*)(void)) ((uintptr_t) flash_boot2 + 1u))();
    restore_interrupts(irqs);

    for (uint32_t i = 0; i < 6u; ++i) {
        pads_qspi_hw->io[i] = pads[i];
    }
    xip_ctrl_hw->ctrl = xip_ctrl;
}

#define flash_range_erase(off, len) flash_call(off, NULL, len)
#define flash_range_program(off, bytes, len) flash_call(off, bytes, len)
#endif

#ifdef BRIDGE_PSRAM
// Tells whether the chip asks for nothing while the flash is written. The
// PSRAM hangs on the QSPI bus with the flash, and the bus server cannot reach
// it then: a write of the flash takes tens of milliseconds, and the chip gives
// a request up after 1.3 ms and four tries. So this build writes the flash
// only while the chip is halted or at rest with STOP held; when it runs, the
// bridge raises STOP itself for the write and lowers it after.
static bool flash_is_free(void)
{
    return !is_ram_in_psram || !is_server_running || bridge.is_poke_free;
}

static bool chip_wait_still(void);
static bool chip_is_at_rest(void);
static bool is_flash_stop; // flash_begin raised STOP, and flash_end lowers it

static void flash_go(void)
{
    if (is_flash_stop) {
        gpio_put(PIN_STOP, false);
        is_flash_stop = false;
        bridge_monitor_resume(&bridge);
    }
}
#endif

static bool flash_begin(void)
{
    if (!flash_fits()) {
        return false; // nothing is written over the firmware
    }
    // A release that timed out may have left core 1's acknowledgement up: a
    // new write waits for it to drop, so that the one it waits for is fresh
    if (is_server_running) {
        uint32_t since = timer_hw->timerawl;
        while (flash_ack) {
            if (is_server_stopped || timer_hw->timerawl - since > FLASH_WAIT_US) {
                return false;
            }
        }
    }
#ifdef BRIDGE_PSRAM
    if (!flash_is_free()) {
        if (!is_stopped) {
            gpio_put(PIN_STOP, true);
            is_flash_stop = true;
        }
        if (!chip_wait_still() || !chip_is_at_rest()) {
            flash_go();
            return false;
        }
    }
#endif
    flash_req = 1;
    __dmb();
    if (is_server_running) {
        uint32_t since = timer_hw->timerawl;
        while (!flash_ack) {
            if (is_server_stopped || timer_hw->timerawl - since > FLASH_WAIT_US) {
                flash_req = 0;
                __dmb();
#ifdef BRIDGE_PSRAM
                flash_go();
#endif
                return false;
            }
        }
    }
    __dmb();

    for (uint32_t irq = 0; irq < NUM_IRQS; ++irq) {
        if (irq != WATCH_IRQ && irq_is_enabled(irq)) {
            flash_irqs[irq / 32u] |= 1u << (irq % 32u);
            irq_set_enabled(irq, false);
        }
    }
    return true;
}

static void flash_end(void)
{
    for (uint32_t irq = 0; irq < NUM_IRQS; ++irq) {
        if (flash_irqs[irq / 32u] & (1u << (irq % 32u))) {
            irq_set_enabled(irq, true);
        }
    }
    memset(flash_irqs, 0, sizeof(flash_irqs));

    __dmb();
    flash_req = 0;
    if (is_server_running) {
        uint32_t since = timer_hw->timerawl;
        while (flash_ack && !is_server_stopped && timer_hw->timerawl - since <= FLASH_WAIT_US) {
            tight_loop_contents();
        }
    }
#ifdef BRIDGE_PSRAM
    flash_go();
#endif
}

static bool flash_write_sector(uint32_t off, const uint8_t *bytes)
{
    if (!flash_begin()) {
        return false;
    }
    flash_range_erase(off, RP_DISK_SEC_SIZE);
    flash_range_program(off, bytes, RP_DISK_SEC_SIZE);
    flash_end();
    return true;
}

// Writes the sector of RAM at `addr` into the flash at `off`, a page at a
// time: the bytes of RAM need not be in the address space while the flash is
// written, and the stack holds only a page. False if the flash cannot be
// taken from core 1 (`flash_begin`).
static bool flash_write_ram_sector(uint32_t off, uint32_t addr)
{
    uint8_t page[FLASH_PAGE_SIZE];

    if (!flash_begin()) {
        return false;
    }
    flash_range_erase(off, RP_DISK_SEC_SIZE);
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; i += sizeof(page)) {
        mem_copy_out(page, addr + i, sizeof(page));
        flash_range_program(off + i, page, sizeof(page));
    }
    flash_end();
    return true;
}

// Tells whether the sector of the flash at `sec` holds the bytes of RAM at
// `addr`
static bool flash_has_ram_sector(const uint8_t *sec, uint32_t addr)
{
    uint8_t page[FLASH_PAGE_SIZE];

    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; i += sizeof(page)) {
        mem_copy_out(page, addr + i, sizeof(page));
        if (memcmp(sec + i, page, sizeof(page)) != 0) {
            return false;
        }
    }

    return true;
}

// The bytes of the flash at `off`, read past the cache
static const uint8_t *flash_bytes(uint32_t off)
{
    return (const uint8_t *) (XIP_NOCACHE_NOALLOC_BASE + off);
}

#include "disk.h"

/* Core 0: The Pins, the Clock, and the Reset */

static void pins_init(void)
{
    for (uint32_t pin = PINS_FIRST; pin < PINS_END; ++pin) {
        gpio_init(pin);
        gpio_set_pulls(pin, false, true);
        gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_4MA);
        gpio_set_slew_rate(pin, GPIO_SLEW_RATE_SLOW);
    }

#if TT_DEMOBOARD_V3
    // The reset lies beside the other pins, and the board pulls it up with its button or its inverter
    gpio_init(PIN_RST);
    gpio_disable_pulls(PIN_RST);
    gpio_set_drive_strength(PIN_RST, GPIO_DRIVE_STRENGTH_8MA);

    // SAFE_N, which the chip reads at its reset: high for the chip as it
    // is. A build with BRIDGE_SAFE_START holds it low, and the chip then
    // takes the safe start: no instruction cache and every fetch with its
    // address, whatever a program asks for. The pin is driven before the
    // first reset ends and never changes.
    gpio_put(PIN_SAFE_N, !BRIDGE_SAFE_START);
    gpio_set_dir(PIN_SAFE_N, GPIO_OUT);
    gpio_init(PIN_BUS_OFF);
    gpio_set_dir(PIN_BUS_OFF, GPIO_IN);
    gpio_pull_down(PIN_BUS_OFF);
#endif

    // STOP is low, and the two lines of the keyboard rest high
    gpio_put(PIN_STOP, false);
    gpio_set_dir(PIN_STOP, GPIO_OUT);
    gpio_put(PIN_KBD_CLK, true);
    gpio_set_dir(PIN_KBD_CLK, GPIO_OUT);
    gpio_put(PIN_KBD_DATA, true);
    gpio_set_dir(PIN_KBD_DATA, GPIO_OUT);

    // The two inputs of the debug port rest low, and its output is read
    gpio_put(PIN_DBG_CK, false);
    gpio_set_dir(PIN_DBG_CK, GPIO_OUT);
    gpio_put(PIN_DBG_DI, false);
    gpio_set_dir(PIN_DBG_DI, GPIO_OUT);

    // The button joins its pin to ground
    gpio_init(PIN_BUTTON);
    gpio_set_pulls(PIN_BUTTON, true, false);

    // The lines of the display; `oled_start` gives the clock and the data
    // line their function. A board with a display has its own pull-ups too.
    i2c_init(OLED_I2C, OLED_BAUD);
    gpio_set_pulls(PIN_OLED_SDA, true, false);
    gpio_set_pulls(PIN_OLED_SCL, true, false);
    gpio_init(PIN_OLED_RST);
    gpio_put(PIN_OLED_RST, true);
    gpio_set_dir(PIN_OLED_RST, GPIO_OUT);
    gpio_init(PIN_OLED_DC);
    gpio_put(PIN_OLED_DC, false);
    gpio_set_dir(PIN_OLED_DC, GPIO_OUT);
}

static void clock_start(uint32_t div)
{
    uint32_t slice = pwm_gpio_to_slice_num(PIN_CLK);

    pwm_set_enabled(slice, false);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_wrap(slice, (uint16_t) (div - 1));
    pwm_set_chan_level(slice, pwm_gpio_to_channel(PIN_CLK), (uint16_t) (div / 2));
    gpio_set_function(PIN_CLK, GPIO_FUNC_PWM);
    pwm_set_counter(slice, 0);
    pwm_set_enabled(slice, true);

    chip_clock_div = div;

    // The times that the bus counts in clocks of the chip, in microseconds and rounded up
    uint64_t clock_hz = clock_get_hz(clk_sys) / div;
    quiet_us = (uint32_t) ((((uint64_t) QUIET_CLOCKS * 1000000u) + clock_hz - 1u) / clock_hz);
    ack_repair_us = ACK_REPAIR_FACTOR * quiet_us;
}

#if TT_DEMOBOARD_V3

static void chip_clock_stop(void)
{
    gpio_init(PIN_CLK);
    gpio_put(PIN_CLK, false);
    gpio_set_dir(PIN_CLK, GPIO_OUT);
    pwm_set_enabled(pwm_gpio_to_slice_num(PIN_CLK), false);
}

/*
    Chooses the chip among the designs of the shuttle: a reset of the
    multiplexer and one pulse for each design that comes before ours, with
    the chip held in reset. A design that is not chosen has no clock, and
    its inputs are low. The board pulls the three lines up, and the carrier
    of the chip pulls the enable and the reset down with 1 kOhm.
*/
static void design_select(void)
{
    static const uint8_t pins[] = {PIN_CTRL_ENA, PIN_CTRL_RST, PIN_CTRL_INC};
    for (uint32_t i = 0; i < sizeof(pins); ++i) {
        gpio_init(pins[i]);
        gpio_disable_pulls(pins[i]);
        gpio_set_drive_strength(pins[i], GPIO_DRIVE_STRENGTH_8MA);
        gpio_put(pins[i], false);
        gpio_set_dir(pins[i], GPIO_OUT);
    }

    sleep_ms(MUX_RESET_MS);
    gpio_put(PIN_CTRL_RST, true);
    sleep_ms(MUX_RESET_MS);
    for (uint32_t i = 0; i < TT_DESIGN; ++i) {
        gpio_put(PIN_CTRL_INC, true);
        busy_wait_us(MUX_HALF_US);
        gpio_put(PIN_CTRL_INC, false);
        busy_wait_us(MUX_HALF_US);
    }
    gpio_put(PIN_CTRL_ENA, true);
    sleep_ms(MUX_RESET_MS);
}

#endif

static uint32_t chip_clock_hz(void)
{
    return clock_get_hz(clk_sys) / chip_clock_div;
}

static void server_setup(void)
{
    pio_sm_config config = rpbus_program_get_default_config(pio_offset);

    sm_config_set_in_pins(&config, PIN_REQ);
    sm_config_set_out_pins(&config, PIN_UIO, 8);
    sm_config_set_set_pins(&config, PIN_ACK, 1);
    sm_config_set_sideset_pins(&config, PIN_BRIDGE_DRIVES);
    sm_config_set_jmp_pin(&config, PIN_CHIP_DRIVES);
    sm_config_set_in_shift(&config, false, true, 32);
    sm_config_set_out_shift(&config, true, false, 32);
    sm_config_set_clkdiv(&config, 1.0f);
    // The chip is in reset and holds REQ low, so the machine starts in the
    // wait for a rise: the first byte of the first header. A start in the
    // wait for a fall would take the low level of the reset for an event
    // and answer it.
    pio_sm_init(pio0, SM, pio_offset + rpbus_offset_rise, &config);

    // The bus pins are inputs, and ACK and the pin that tells of the bridge's driving are low
    uint64_t mask = UIO_MASK | ACK_MASK | BRIDGE_DRIVES_MASK;
    pio_sm_set_pins_with_mask64(pio0, SM, 0, mask);
    pio_sm_set_pindirs_with_mask64(pio0, SM, ACK_MASK | BRIDGE_DRIVES_MASK, mask);
    for (uint32_t pin = PIN_UIO; pin < PIN_UIO + 8; ++pin) {
        pio_gpio_init(pio0, pin);
        gpio_set_pulls(pin, BUS_PULL_UP, !BUS_PULL_UP);
    }
    pio_gpio_init(pio0, PIN_ACK);
    pio_gpio_init(pio0, PIN_BRIDGE_DRIVES);
    pio0_hw->irq = 1u;

    inst_clear_osr = pio_encode_mov(pio_osr, pio_null);
    inst_release = pio_encode_out(pio_pindirs, 8) | pio_encode_sideset_opt(1, 0);
    inst_jmp_rise = pio_encode_jmp(pio_offset + rpbus_offset_rise);
    inst_jmp_fall = pio_encode_jmp(pio_offset + rpbus_offset_fall);
    inst_ack_low = pio_encode_set(pio_pins, 0);
    inst_ack_high = pio_encode_set(pio_pins, 1);
}

// Holds the chip in reset. The bus server stops, and the bridge drives no pin of the bus.
static void chip_halt(void)
{
    gpio_put(PIN_RST, false);
    gpio_set_dir(PIN_RST, GPIO_OUT);

    // The watch is off first, so that its interrupt sets nothing anew; a
    // restart that it has asked for and a hang that the monitor has armed
    // do not outlive the halt
    is_server_watched = false;
    is_server_stopped = false;
    is_hang_asked = false;
    is_deaf_asked = false;
    multicore_reset_core1();
    is_server_running = false;
    is_broken = false;
    pio_sm_set_enabled(pio0, SM, false);

    for (uint32_t pin = PIN_UIO; pin < PIN_UIO + 8; ++pin) {
        gpio_init(pin);
        gpio_set_pulls(pin, BUS_PULL_UP, !BUS_PULL_UP);
        hw_clear_bits(&pads_bank0_hw->io[pin], PADS_BANK0_GPIO0_OD_BITS); // the watch may have shut the pad
    }
    // ACK is pulled low, not driven, until the test of the wires: that test
    // drives it only once it has followed both pulls, so a wire held high is
    // not driven against, and leaves it driven low when the wires are good
    gpio_init(PIN_ACK);
    gpio_set_pulls(PIN_ACK, false, true);
    gpio_init(PIN_BRIDGE_DRIVES);
    gpio_put(PIN_BRIDGE_DRIVES, false);
    gpio_set_dir(PIN_BRIDGE_DRIVES, GPIO_OUT);
    gpio_put(PIN_IRQ, false);
    gpio_set_dir(PIN_IRQ, GPIO_OUT);

    is_step_armed = false;
    is_button_reset = false;
    gpio_put(PIN_STOP, false);
    is_stopped = false;
    is_stepper_on = false;
    bridge_monitor_resume(&bridge);

    flash_req = 0;
    flash_ack = 0;
#ifdef BRIDGE_PAIRED
    paired_reset();
#endif
}

/*
    Resets the chip and lets it run. The reset lasts `RESET_CLOCKS` clocks,
    during which the bridge neither drives the bus nor listens: the chip's
    own outputs have their levels of the reset only after some clocks of it.
    The devices start anew, and RAM keeps its bytes except for the data
    section of the image, which is put in place again. With `is_held` set,
    STOP is high from the start, and the CPU waits before its first
    instruction. After a failed test of the wires the chip stays in reset.
*/
static void chip_run(bool is_held)
{
    chip_halt();
    if (!is_wires_good) {
        return;
    }

    bridge_reset(&bridge);
    mem_copy_in(IMAGE_DATA_ADDR, image + image_data_off, image_data_size);
    memset(&bus_stats, 0, sizeof(bus_stats));
#ifdef BRIDGE_PAIRED
    paired_stats_clear();
#endif
    write_sum_errors = 0;
    write_sum_time_us = 0;
    write_sum_sec = 0;
    trace_cnt = 0;
    fault_cnt = 0;
    fetch_cnt = 0;

    gpio_put(PIN_STOP, is_held);
    is_stopped = is_held;

#if TT_DEMOBOARD_V3
    // One version of the board has 100 nF on the line of the reset, which
    // falls slowly. The clocks of the reset count from its low level.
    busy_wait_us(RESET_EDGE_US);
#endif

    busy_wait_us((uint32_t) ((((uint64_t) RESET_CLOCKS * 1000000u) / chip_clock_hz()) + 1u));

#if TT_DEMOBOARD_V3
    // The line of the reset rises slowly on one version of the board. The
    // clock stands meanwhile, so that the filter of the chip sees the end of
    // it only. Then the bridge lets go of the line, which the board holds
    // high and its button can pull low.
    chip_clock_stop();
    gpio_put(PIN_RST, true);
    busy_wait_us(RESET_EDGE_US);
    gpio_set_dir(PIN_RST, GPIO_IN);
#endif

    server_setup();
    pio_sm_set_enabled(pio0, SM, true);
    time_base = timer_hw->timerawl;
    is_server_running = true;
    multicore_launch_core1(server);
    is_server_stopped = false;
    is_server_watched = true;

#if TT_DEMOBOARD_V3
    clock_start(chip_clock_div);
#else
    gpio_put(PIN_RST, true);
#endif
}

#ifdef BRIDGE_WINDOW
// Holds the chip in reset when it runs with no FPGA between: the bridge
// keeps only the window of its RAM
static void pair_work(void)
{
    if (pair_is_missing(timer_hw->timerawl)) {
        chip_halt();
        printf("\n" PROGRAM_NAME ": no FPGA has paired; the chip is held in reset\n");
    }
}
#endif

// Resets the machine after the reset button of the demo board, when the button is up again
static void button_reset_work(void)
{
    if (!is_button_reset || !is_server_running || CHIP_IS_RESET()) {
        return;
    }

    printf("\n" PROGRAM_NAME ": the reset button was pressed\n");
    chip_run(false);
}

// Resets a chip that has stopped in the middle of its work: a chip in order
// repeats a request that got no answer well within the time of the watchdog.
// A CPU that the monitor holds sends nothing and is left alone.
static void watchdog_work(void)
{
    if (!is_watchdog_on || !is_server_running || !is_broken || is_stopped) {
        return;
    }
    if (timer_hw->timerawl - broken_time < WATCHDOG_US) {
        return;
    }

    ++watchdog_resets;
    printf("\n" PROGRAM_NAME ": the chip went quiet in the middle of a transaction and is reset\n");
    chip_run(false);
}

// The changes of a pin since this function was called for it last. The
// chip keeps them whether or not an interrupt is asked for.
static __force_inline uint32_t pin_changes_take(uint32_t pin)
{
    io_rw_32 *reg = &io_bank0_hw->intr[pin / 8u];
    uint32_t bits = *reg & (0xcu << (4u * (pin % 8u)));
    *reg = bits;
    return bits;
}

/*
    The interrupt of core 0 that watches the bus server, every
    `SERVER_WATCH_US`, from an alarm of the timer that nothing else uses.
    Its code and its data are in RAM, and it is the one interrupt that core
    0 takes while the flash is off, so the watch has no blind time.

    It turns the bus off in two cases. The server's count stands still for
    `SERVER_STILL_TICKS` looks: the server has stopped. Or REQ has changed
    in `SERVER_DEAF_TRIES` looks with no change of ACK in or between them:
    the chip sends requests that nobody answers, though the server runs,
    and a chip of the second revision would soon give the bus up for good.
    In traffic every look sees changes of both.

    Turning the bus off: the state machine stops and lets go of the bus;
    the pads of the bus are shut at the pads themselves, ACK keeps its
    level as a plain output, and the line of the bridge's driving goes low
    the same way. Core 1 has no code that undoes any of the three, so a
    server that wakes up again cannot drive the bus or change ACK. The main
    loop then resets the chip and starts the server anew (`chip_run`).
*/
static void __not_in_flash_func(server_watch)(void)
{
    static uint32_t last_beat;
    static uint32_t still_ticks;
    static uint32_t deaf_tries;

    hw_clear_bits(&timer_hw->intr, 1u << WATCH_ALARM);
    uint32_t now = timer_hw->timerawl;
    timer_hw->alarm[WATCH_ALARM] = now + SERVER_WATCH_US;
    watch_time = now;

    bool has_req_changed = pin_changes_take(PIN_REQ) != 0;
    bool has_ack_changed = pin_changes_take(PIN_ACK) != 0;
    uint32_t beat = server_beat;
    if (!is_server_watched) {
        last_beat = beat;
        still_ticks = 0;
        deaf_tries = 0;
        return;
    }

    uint32_t why;
    if (has_ack_changed) {
        deaf_tries = 0;
    } else if (has_req_changed) {
        ++deaf_tries;
    }
    if (beat != last_beat) {
        last_beat = beat;
        still_ticks = 0;
    } else {
        ++still_ticks;
    }
    if (still_ticks >= SERVER_STILL_TICKS) {
        why = 0;
    } else if (SERVER_DEAF_TRIES != 0 && deaf_tries >= SERVER_DEAF_TRIES) {
        why = 1;
    } else {
        return;
    }

    hw_clear_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
    pio0_hw->sm[SM].instr = inst_clear_osr;
    pio0_hw->sm[SM].instr = inst_release; // the pins of the bus become inputs
    for (uint32_t pin = PIN_UIO; pin < PIN_UIO + 8; ++pin) {
        hw_set_bits(&pads_bank0_hw->io[pin], PADS_BANK0_GPIO0_OD_BITS);
    }
    if (sio_hw->gpio_in & ACK_MASK) {
        sio_hw->gpio_set = ACK_MASK;
    } else {
        sio_hw->gpio_clr = ACK_MASK;
    }
    sio_hw->gpio_oe_set = ACK_MASK;
    io_bank0_hw->io[PIN_ACK].ctrl = GPIO_FUNC_SIO;
#if PIN_BRIDGE_DRIVES >= 32
    sio_hw->gpio_hi_clr = 1u << (PIN_BRIDGE_DRIVES - 32);
    sio_hw->gpio_hi_oe_set = 1u << (PIN_BRIDGE_DRIVES - 32);
#else
    sio_hw->gpio_clr = 1u << PIN_BRIDGE_DRIVES;
    sio_hw->gpio_oe_set = 1u << PIN_BRIDGE_DRIVES;
#endif
    io_bank0_hw->io[PIN_BRIDGE_DRIVES].ctrl = GPIO_FUNC_SIO;

    hang_off_us = timer_hw->timerawl - hang_time;
    still_ticks = 0;
    deaf_tries = 0;
    server_stop_why = why;
    is_server_watched = false;
    is_server_stopped = true;
}

// Starts the watch, and starts it again if its alarm was ever missed: an
// alarm set to a time that has passed would come an hour later
static void watch_work(void)
{
    static bool is_started;

    if (!is_started) {
        hardware_alarm_claim(WATCH_ALARM);
        irq_set_exclusive_handler(WATCH_IRQ, server_watch);
        hw_set_bits(&timer_hw->inte, 1u << WATCH_ALARM);
        irq_set_enabled(WATCH_IRQ, true);
        is_started = true;
    } else if (timer_hw->timerawl - watch_time < 16u * SERVER_WATCH_US) {
        return;
    }

    uint32_t irqs = save_and_disable_interrupts();
    watch_time = timer_hw->timerawl;
    timer_hw->alarm[WATCH_ALARM] = watch_time + SERVER_WATCH_US;
    restore_interrupts(irqs);
}

// The second revision of the chip raises BUS_OFF when it has given the bus
// up: three tries in a row found the bridge deaf. It then sends no request
// until a reset, so the bridge, which lives again, resets it and says so.
// The level must hold over 64 looks in a row. The first revision keeps the
// pin low; the bench boards have no pin for it.
static void bus_off_work(void)
{
#ifdef PIN_BUS_OFF
    static uint32_t high_cnt;

    if (!is_server_running || CHIP_IS_RESET() || !gpio_get(PIN_BUS_OFF)) {
        high_cnt = 0;
        return;
    }
    if (++high_cnt < 64) {
        return;
    }

    high_cnt = 0;
    ++bus_offs;
    printf("\n" PROGRAM_NAME ": the chip gave the bus up (BUS_OFF is high) and is reset\n");
    chip_run(false);
#endif
}

// Starts the machine again after the bus server has stopped
static void server_stop_work(void)
{
    if (!is_server_stopped) {
        return;
    }

    if (server_stop_why == 0) {
        ++server_stops;
        printf("\n" PROGRAM_NAME ": the bus server of the bridge stopped; the bus was turned off (%lu us after the test stopped it) and the chip is reset\n",
               (unsigned long) hang_off_us);
    } else {
        ++deaf_stops;
        printf("\n" PROGRAM_NAME ": %d requests of the chip in a row got no answer; the bus was turned off and the chip is reset\n",
               SERVER_DEAF_TRIES);
    }
    chip_run(false);
}

/* Core 0: The Test of the Wires */

/*
    The pins for the test of `wires.h`. The input of a pad is off while its
    pull changes and on only to read it: erratum E9 of the RP2350 can hold
    a pad with the input on near 2.2 V after a high level, against its
    pull-down.
*/
static void wire_pull(uint32_t pin, bool is_up)
{
    gpio_set_input_enabled(pin, false);
    gpio_set_dir(pin, GPIO_IN);
    gpio_set_pulls(pin, is_up, !is_up);
}

static void wire_drive(uint32_t pin, bool level)
{
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

static bool wire_read(uint32_t pin)
{
    gpio_set_input_enabled(pin, true);
    busy_wait_us(1); // the input passes two flops of the system clock
    return gpio_get(pin);
}

static void wire_wait(void)
{
    busy_wait_us(WIRE_WAIT_US);
}

/*
    Tests the wires to the chip, which `chip_halt` has put in reset. The
    chip's outputs have their levels of the reset only after some clocks of
    it, as in `chip_run`. Every input is on again at the end, for the bus
    server and the watch.
*/
static bool wires_check(void)
{
#if TT_DEMOBOARD_V3
    busy_wait_us(RESET_EDGE_US);
#endif
    busy_wait_us((uint32_t) ((((uint64_t) RESET_CLOCKS * 1000000u) / chip_clock_hz()) + 1u));

    is_wires_good = wires_test(wires_why, sizeof(wires_why));
    wire_wait();
    for (uint32_t i = 0; i < WIRES; ++i) {
        gpio_set_input_enabled(wires[i].pin, true);
    }

    return is_wires_good;
}

// Tells the host once that the test at power-on has failed, as soon as it opens the serial port
static void wires_work(void)
{
    if (is_wires_good || is_wires_told || !stdio_usb_connected()) {
        return;
    }

    printf("\n" PROGRAM_NAME ": the test of the wires has failed, and the chip stays in reset: %s\n", wires_why);
    is_wires_told = true;
}

/* Core 0: Stopping and Stepping */

/*
    Waits until a CPU that sees STOP high has ended its instruction: the
    chip has then sent nothing for two quiet times of the bus, and no
    transaction waits to be repeated. An instruction leaves a few clocks
    between its requests, and a quiet time is thousands. Returns false if
    the chip goes on for `STOP_TIMEOUT_US`.
*/
static bool chip_wait_still(void)
{
    uint32_t start = timer_hw->timerawl;
    uint32_t requests = trace_cnt;
    uint32_t still_since = start;
    for (;;) {
        uint32_t now = timer_hw->timerawl;
        uint32_t cnt = trace_cnt;
        if (cnt != requests || is_broken) {
            requests = cnt;
            still_since = now;
        } else if (now - still_since > 2u * quiet_us) {
            return true;
        }

        if (now - start > STOP_TIMEOUT_US) {
            return false;
        }
    }
}

// Shows a request as a step shows it: what it was, its address, and its value.
static void print_request(const trace_entry_t *entry)
{
    uint32_t hdr = entry->hdr;
    uint32_t size = 1u << ((hdr >> HDR_SIZE_SHIFT) & HDR_SIZE_MASK);
    const char *kind = (hdr & HDR_WRITE) ? "write" : ((hdr & HDR_FETCH) ? "fetch" : "read");

    printf("%s %08lx: ", kind, (unsigned long) entry->addr);
    if (entry->stat == BUS_STAT_OK) {
        printf("%0*lx\n", (int) (2u * size), (unsigned long) entry->data);
    } else {
        printf("refused with the answer %lu\n", (unsigned long) entry->stat);
    }
}

/*
    One clock of the debug port: a rise with the data input high selects
    bit 0, and a rise with the input low the next bit. The chip takes both
    lines through two flops of its own clock, so each level stays for some
    clocks of the chip.
*/
static void debug_clock(bool di)
{
    uint32_t half_us = (DBG_HALF_CLOCKS * 1000000u / chip_clock_hz()) + 1u;

    gpio_put(PIN_DBG_DI, di);
    busy_wait_us(half_us);
    gpio_put(PIN_DBG_CK, true);
    busy_wait_us(half_us);
    gpio_put(PIN_DBG_CK, false);
    busy_wait_us(half_us);
}

// Selects bit 0 of the debug port. The chip empties its instruction cache then.
static void debug_restart(void)
{
    debug_clock(true);
    gpio_put(PIN_DBG_DI, false);
}

/*
    Lets a stopped CPU run one instruction and shows its requests. STOP goes
    low, and core 1 raises it again when the fetch has come, before it sends
    the answer. A CPU that takes an interrupt first reads the vector of the
    interrupt and then fetches the first instruction of the handler; the
    step shows both. Returns NULL, or what went wrong.
*/
static const char *chip_step(bool is_quiet)
{
    debug_restart(); // the cache is empty, so the instruction is a fetch on the bus

    uint32_t first = trace_cnt;
    uint32_t fetches = fetch_cnt;

    bridge_monitor_resume(&bridge);
    is_step_armed = true;
    __dmb();
    gpio_put(PIN_STOP, false);

    uint32_t start = timer_hw->timerawl;
    while (is_step_armed && timer_hw->timerawl - start < STEP_TIMEOUT_US) {
        tight_loop_contents();
    }

    // Core 1 has raised STOP already if a fetch came
    gpio_put(PIN_STOP, true);
    is_step_armed = false;
    bool is_still = chip_wait_still();

    uint32_t cnt = trace_cnt;
    for (uint32_t i = (cnt - first > TRACE_SIZE) ? cnt - TRACE_SIZE : first; i != cnt && !is_quiet; ++i) {
        print_request(&trace[i & (TRACE_SIZE - 1u)]);
    }

    if (fetch_cnt == fetches) {
        return "no instruction came; the CPU is halted and waits for an interrupt";
    }
    if (!is_still) {
        return "the chip goes on with STOP high";
    }

    return NULL;
}

/* Core 0: The Keyboard */

/*
    Sends a byte as a PS/2 keyboard does: a start bit that is 0, the 8 bits
    from the lowest one up, a parity bit that makes the number of ones in
    the 9 bits odd, and a stop bit that is 1. A bit is put on the data line
    while the clock line is high, and the chip takes it when the clock line
    falls.
*/
static void kbd_send(uint8_t byte)
{
    uint32_t parity = ~(uint32_t) __builtin_popcount(byte) & 1u;
    uint32_t frame = ((uint32_t) byte << 1) | (parity << 9) | (1u << 10);

    for (uint32_t i = 0; i < KBD_FRAME_BITS; ++i) {
        gpio_put(PIN_KBD_DATA, (frame >> i) & 1u);
        busy_wait_us(KBD_HALF_BIT_US);
        gpio_put(PIN_KBD_CLK, false);
        busy_wait_us(KBD_HALF_BIT_US);
        gpio_put(PIN_KBD_CLK, true);
    }
}

/* Core 0: The Debug Port */

// Reads the bits of the debug port of the chip, the lowest first.
static void debug_read(uint32_t words[DBG_WORDS])
{
    memset(words, 0, DBG_WORDS * sizeof(words[0]));
    for (uint32_t i = 0; i < DBG_BITS; ++i) {
        debug_clock(i == 0);
        if (gpio_get(PIN_DBG_DO)) {
            words[i / 32] |= 1u << (i % 32);
        }
    }
    gpio_put(PIN_DBG_DI, false);
}

// The bits from `high` down to `low` of what the debug port has shown; a field has 32 bits at most.
static uint32_t debug_field(const uint32_t words[DBG_WORDS], uint32_t high, uint32_t low)
{
    uint64_t pair = words[low / 32];
    if (low / 32 + 1u < DBG_WORDS) {
        pair |= (uint64_t) words[low / 32 + 1u] << 32;
    }

    return (uint32_t) ((pair >> (low % 32)) & ((1ull << (high - low + 1u)) - 1u));
}

/*
    Shows what the debug port shows; the comment of `asc_soc.sv` gives the
    place of each field. The bits belong to one moment only while the CPU
    is stopped, and the answer says whether it is.
*/
static void monitor_regs(void)
{
    uint32_t words[DBG_WORDS];
    debug_read(words);

    // Without its wires the output reads as ones or as zeros. An open port always has some bit of cr0
    // or of its state set, and a port that the kernel has locked shows one bit, the one of the lock.
    uint32_t all_and = words[0] & words[1] & words[2] & words[3];
    uint32_t all_or = words[0] | words[1] | words[2] | words[3];
    if (all_and == 0xffffffffu) {
        printf("err regs: the debug port shows only ones; check its three wires\n");
        return;
    }
    if (debug_field(words, DBG_LOCKED, DBG_LOCKED)) {
        printf("ok regs locked=1 stopped=%d\n", is_stopped ? 1 : 0);
        return;
    }
    if (all_or == 0) {
        printf("err regs: the debug port shows only zeros; check its three wires\n");
        return;
    }

    // cr0 has its bits 3 to 0 among the first bits of the port and its bits 5 and 4 at the end
    uint32_t cr0 = debug_field(words, 100, 97) | (debug_field(words, 642, 641) << 4);

    printf("ok regs locked=0 ip=%08lx inst=%08lx cr5=%07lx flags=%02lx cr0=%02lx state=%lu halted=%lu double_fault=%lu "
           "bus_status=%lu bus_state=%04lx at_rest=%lu stopped=%d",
           (unsigned long) debug_field(words, 31, 0), (unsigned long) debug_field(words, 63, 32),
           (unsigned long) debug_field(words, 90, 64), (unsigned long) debug_field(words, 96, 91),
           (unsigned long) cr0, (unsigned long) debug_field(words, 105, 101),
           (unsigned long) debug_field(words, 106, 106), (unsigned long) debug_field(words, 107, 107),
           (unsigned long) debug_field(words, 110, 108), (unsigned long) debug_field(words, 126, 111),
           (unsigned long) debug_field(words, DBG_AT_REST, DBG_AT_REST), is_stopped ? 1 : 0);

    // The registers follow in words of 32 bits from bit 128 on, in this order
    static const char *const NAMES[] = {
        "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "fp", "ksp", "lr", "usp", "cr1", "cr2", "cr3", "cr4"
    };
    for (uint32_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); ++i) {
        printf(" %s=%08lx", NAMES[i], (unsigned long) words[4u + i]);
    }
    printf(" safe=%lu\n", (unsigned long) debug_field(words, DBG_SAFE, DBG_SAFE));
}

/*
    Reads the debug port with STOP held and tells the devices whether the
    CPU is between two instructions: `poke` writes the FPGA's RAM only then.
    A port without its wires shows only ones or only zeros, and a locked
    one only its lock; neither shows `at_rest`.
*/
// Tells whether words of the debug port are a real reading: not all ones or
// all zeros, as a port that does not answer gives, and not locked
static bool debug_words_read(const uint32_t *words)
{
    uint32_t all_and = words[0] & words[1] & words[2] & words[3];
    uint32_t all_or = words[0] | words[1] | words[2] | words[3];
    return all_and != 0xffffffffu && all_or != 0 && !debug_field(words, DBG_LOCKED, DBG_LOCKED);
}

static void monitor_rest_read(void)
{
    uint32_t words[DBG_WORDS];
    debug_read(words);
    bridge_monitor_stopped(&bridge, debug_words_read(words), debug_field(words, DBG_AT_REST, DBG_AT_REST), is_stopped);
}

#ifdef BRIDGE_PSRAM
// Tells whether the debug port reads the CPU at rest, as STOP holds it, so
// that it asks for nothing while the flash is written
static bool chip_is_at_rest(void)
{
    uint32_t words[DBG_WORDS];
    debug_read(words);
    return debug_words_read(words) && debug_field(words, DBG_AT_REST, DBG_AT_REST) != 0;
}
#endif

/* Core 0: The Screen and the Button */

// Sends the display one message: `first` says whether commands or pixels follow.
static bool oled_send(uint8_t first, const uint8_t *bytes, uint32_t len)
{
    uint8_t message[1 + OLED_RAM_WIDTH];

    if (is_oled_serial) {
        // The line D/C says what the bytes are; the display takes each bit at a rise of the clock
        gpio_put(PIN_OLED_DC, first == OLED_DATA);
        for (uint32_t i = 0; i < len; ++i) {
            uint32_t byte = bytes[i];
            for (uint32_t bit = 0x80; bit != 0; bit >>= 1) {
                gpio_put(PIN_OLED_SCL, false);
                gpio_put(PIN_OLED_SDA, (byte & bit) != 0);
                busy_wait_at_least_cycles(OLED_HALF_CYCLES);
                gpio_put(PIN_OLED_SCL, true);
                busy_wait_at_least_cycles(OLED_HALF_CYCLES);
            }
        }
        return true;
    }

    message[0] = first;
    memcpy(message + 1, bytes, len);

    return i2c_write_timeout_us(OLED_I2C, oled_addr, message, len + 1u, false, OLED_TIMEOUT_US) == (int) (len + 1u);
}

/*
    Starts the display. The commands are those of the data sheet of the
    SSD1306 for a display of 128 by 64 pixels with its own charge pump; an
    SH1106 takes them too.

    A display with four pins answers on the two lines at one of two
    addresses. A display with six pins (RST and D/C) may instead take its
    bytes over the same two lines as a clock and a data line, and then it
    cannot answer: if no display answers, the bytes are sent that way.
*/
static void oled_start(void)
{
    static const uint8_t start[] = {
        0xae,       // display off
        0xd5, 0x80, // clock divider
        0xa8, 0x3f, // 64 rows
        0xd3, 0x00, // no offset
        0x40,       // first row 0
        0x8d, 0x14, // charge pump on
        0x20, 0x02, // rows are addressed one at a time
        0xa1, 0xc8, // columns and rows the usual way round
        0xda, 0x12, // layout of the row pins
        0x81, 0xcf, // contrast
        0xd9, 0xf1, // precharge
        0xdb, 0x40, // level of a row that is off
        0xa4, 0xa6, // show the memory, not inverted
        0xaf        // display on
    };

    // A reset; D/C is low, which also chooses the first address
    gpio_put(PIN_OLED_DC, false);
    gpio_put(PIN_OLED_RST, false);
    busy_wait_us_32(OLED_RESET_US);
    gpio_put(PIN_OLED_RST, true);
    busy_wait_us_32(OLED_RESET_US);

    is_oled_serial = false;
    gpio_set_function(PIN_OLED_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_OLED_SCL, GPIO_FUNC_I2C);
    oled_addr = OLED_ADDR;
    if (!oled_send(OLED_COMMAND, start, sizeof(start))) {
        oled_addr = OLED_ADDR_OTHER;
        if (!oled_send(OLED_COMMAND, start, sizeof(start))) {
            is_oled_serial = true;
            gpio_put(PIN_OLED_SCL, true);
            gpio_put(PIN_OLED_SDA, false);
            gpio_set_dir(PIN_OLED_SCL, GPIO_OUT);
            gpio_set_dir(PIN_OLED_SDA, GPIO_OUT);
            gpio_set_function(PIN_OLED_SCL, GPIO_FUNC_SIO);
            gpio_set_function(PIN_OLED_SDA, GPIO_FUNC_SIO);

            /*
                A display that listens this way has counted the clocks of
                the two questions above as bits, 18 of them, and would take
                every byte from here on two bits late: it has no line that
                marks the start of a byte. A second reset makes it count
                from zero.
            */
            gpio_put(PIN_OLED_RST, false);
            busy_wait_us_32(OLED_RESET_US);
            gpio_put(PIN_OLED_RST, true);
            busy_wait_us_32(OLED_RESET_US);
            oled_send(OLED_COMMAND, start, sizeof(start));
        }
    }

    // The memory of the display holds anything after power on; an SH1106 has columns that no frame reaches
    uint8_t dark[OLED_RAM_WIDTH];
    memset(dark, 0, sizeof(dark));
    for (uint32_t page = 0; page < OLED_PAGES; ++page) {
        uint8_t place[] = {(uint8_t) (0xb0u | page), 0x00, 0x10};
        oled_send(OLED_COMMAND, place, sizeof(place));
        oled_send(OLED_DATA, dark, sizeof(dark));
    }
    is_oled_started = true;
}

/*
    Sends a frame to the display. The frame has a bit per pixel in rows; the
    display takes bytes of eight pixels one above the other, a band of eight
    rows at a time. Returns false if a display that answers has stopped
    doing so.
*/
static bool oled_frame(const uint32_t *frame)
{
    if (!is_oled_started) {
        oled_start();
    }

    for (uint32_t page = 0; page < OLED_PAGES; ++page) {
        uint8_t pixels[RP_SCR_WIDTH];
        memset(pixels, 0, sizeof(pixels));
        for (uint32_t j = 0; j < 8; ++j) {
            const uint32_t *row = frame + (page * 8 + j) * (RP_SCR_WIDTH / 32);
            for (uint32_t x = 0; x < RP_SCR_WIDTH; ++x) {
                pixels[x] |= (uint8_t) (((row[x >> 5] >> (x & 31)) & 1u) << j);
            }
        }
        uint8_t place[] = {(uint8_t) (0xb0u | page), (uint8_t) (oled_shift & 0xfu), (uint8_t) (0x10u | (oled_shift >> 4))};
        if (!oled_send(OLED_COMMAND, place, sizeof(place)) || !oled_send(OLED_DATA, pixels, sizeof(pixels))) {
            is_oled_started = false; // the next frame starts the display anew
            return false;
        }
    }
    ++oled_frames;

    return true;
}

// Draws a text into a frame from a column of a row of text on.
static void frame_text(uint32_t *frame, uint32_t row, uint32_t col, const char *text)
{
    for (; *text != '\0' && row < RP_SCR_ROWS; ++text) {
        bridge_draw_char(frame, row << 16 | col << 8 | (uint8_t) *text);
        if (++col == RP_SCR_COLS) {
            col = 0;
            ++row;
        }
    }
}

// Draws the state of the button on the last row of the monitor's frame.
static void monitor_button_line(void)
{
    char text[RP_SCR_COLS + 1];
    snprintf(text, sizeof(text), "button %-4s %-9lu", is_button_down ? "down" : "up", (unsigned long) button_presses);
    frame_text(bridge.scr_sent, RP_SCR_ROWS - 1u, 0, text);
}

/*
    The monitor's own picture, for a check of the display and the button
    with no program: a text, or with no text a line around the whole screen,
    which shows whether all 128 columns are where they belong. The last row
    follows the button until the chip shows a frame of its own. The picture
    is drawn where the chip's frames wait for the display, so the chip must
    be held meanwhile.
*/
static bool monitor_show(const char *text)
{
    memset(bridge.scr_sent, 0, sizeof(bridge.scr_sent));
    if (text[0] != '\0') {
        frame_text(bridge.scr_sent, 0, 0, text);
    } else {
        for (uint32_t y = 0; y < RP_SCR_HEIGHT; ++y) {
            uint32_t *row = bridge.scr_sent + y * (RP_SCR_WIDTH / 32);
            bool is_edge = y == 0 || y == RP_SCR_HEIGHT - 1u;
            for (uint32_t i = 0; i < RP_SCR_WIDTH / 32; ++i) {
                row[i] = is_edge ? 0xffffffffu : 0;
            }
            row[0] |= 1u;
            row[RP_SCR_WIDTH / 32 - 1] |= 0x80000000u;
        }
        char line[RP_SCR_COLS + 1];
        frame_text(bridge.scr_sent, 2, 5, "Almurut II");
        snprintf(line, sizeof(line), "shift %lu", (unsigned long) oled_shift);
        frame_text(bridge.scr_sent, 4, 7, line);
    }
    is_monitor_frame = true;
    if (text[0] != '\0') {
        monitor_button_line();
    }

    return oled_frame(bridge.scr_sent);
}

// Sends the frame that the chip has shown to the display. While the button
// steps the CPU the display is the stepper's, and the frame is dropped.
static void screen_work(void)
{
    if (!bridge_screen_is_busy(&bridge)) {
        return;
    }

    if (!is_stepper_on) {
        is_monitor_frame = false;
        oled_frame(bridge.scr_sent);
    }
    bridge_screen_finish(&bridge);
}

/*
    Shows the console on the display while no program draws: the bridge's
    core 1 draws every printed byte into the frame memory, and this sends
    the frame memory when it has changed, a limited number of times a
    second, so that the terminal is served between the frames. The frame
    memory is sent as it is, with no copy: a byte drawn in the middle of
    the way shows up whole with the next frame.
*/
static void console_screen_work(void)
{
    static uint32_t shown; // value of `bridge.scr_drawn` at the last frame
    static uint32_t shown_time;

    uint32_t drawn = bridge.scr_drawn;
    uint32_t now = timer_hw->timerawl;
    if (!bridge.scr_console || drawn == shown || is_stepper_on || now - shown_time < CONSOLE_FRAME_US) {
        return;
    }

    shown = drawn;
    is_monitor_frame = false;
    oled_frame(bridge.scr);
    shown_time = timer_hw->timerawl;
}

/*
    The stepper: a debugger of one button. The CPU is stopped; each press
    runs one instruction, and the display shows what the debug port of the
    chip tells: the address of the next instruction, the instruction that
    has run, the flags, and the state. No computer is needed for it.
*/
static void stepper_show(const char *note)
{
    static const char FLAGS[] = "CZSOIU";
    uint32_t words[DBG_WORDS];
    char line[RP_SCR_COLS + 1];

    debug_read(words);
    memset(bridge.scr_sent, 0, sizeof(bridge.scr_sent));

    // A port that the kernel has locked shows no register
    if (debug_field(words, DBG_LOCKED, DBG_LOCKED)) {
        frame_text(bridge.scr_sent, 0, 0, "the debug port");
        frame_text(bridge.scr_sent, 1, 0, "is locked");
        snprintf(line, sizeof(line), "step %lu", (unsigned long) stepper_steps);
        frame_text(bridge.scr_sent, 6, 0, line);
        frame_text(bridge.scr_sent, 7, 0, note);
        is_monitor_frame = false;
        oled_frame(bridge.scr_sent);
        return;
    }

    snprintf(line, sizeof(line), "next %08lx", (unsigned long) debug_field(words, 31, 0));
    frame_text(bridge.scr_sent, 0, 0, line);
    snprintf(line, sizeof(line), "ran  %08lx", (unsigned long) debug_field(words, 63, 32));
    frame_text(bridge.scr_sent, 1, 0, line);

    // A letter for a flag that is set, a dot for one that is clear
    uint32_t flags = debug_field(words, 96, 91);
    char letters[sizeof(FLAGS)];
    for (uint32_t i = 0; i < sizeof(FLAGS) - 1u; ++i) {
        letters[i] = ((flags >> i) & 1u) ? FLAGS[i] : '.';
    }
    letters[sizeof(FLAGS) - 1u] = '\0';
    snprintf(line, sizeof(line), "flags %s", letters);
    frame_text(bridge.scr_sent, 2, 0, line);

    snprintf(line, sizeof(line), "cause %07lx", (unsigned long) debug_field(words, 90, 64));
    frame_text(bridge.scr_sent, 3, 0, line);
    snprintf(line, sizeof(line), "%s%s", debug_field(words, 106, 106) ? "halted " : "",
             debug_field(words, 107, 107) ? "double fault" : "");
    frame_text(bridge.scr_sent, 4, 0, line);
    snprintf(line, sizeof(line), "step %lu", (unsigned long) stepper_steps);
    frame_text(bridge.scr_sent, 6, 0, line);
    frame_text(bridge.scr_sent, 7, 0, note);

    is_monitor_frame = false;
    oled_frame(bridge.scr_sent);
}

// A press of the button while the stepper is on.
static void stepper_press(void)
{
    if (!is_server_running || !is_stopped) {
        stepper_show("the CPU is not held");
        return;
    }

    const char *error = chip_step(true);
    ++stepper_steps;
    stepper_show(error == NULL ? "press: next step" : "waits for interrupt");
}

/*
    Reads the button, which joins its pin to ground while it is down. A new
    level counts when it has stayed for `BUTTON_STABLE_US`, and after it has
    counted the pin is not looked at for `BUTTON_QUIET_US`, so the bounces of
    the contact are not presses and a press is seen within a millisecond.
*/
static void button_work(void)
{
    uint32_t now = timer_hw->timerawl;
    if (is_press_played && (int32_t) (now - press_end) >= 0) {
        is_press_played = false;
    }
    bool is_down = !gpio_get(PIN_BUTTON) || is_press_played;
    if (now - button_counted < BUTTON_QUIET_US && is_button_valid) {
        button_last = is_button_down;
    } else if (is_down != button_last) {
        button_last = is_down;
        button_since = now;
    } else if (is_down != is_button_down && now - button_since > BUTTON_STABLE_US) {
        is_button_down = is_down;
        is_button_valid = true;
        button_counted = now;
        if (is_down) {
            ++button_presses;
        }
        if (is_stepper_on && is_down) {
            stepper_press();
        } else if (is_monitor_frame) {
            monitor_button_line();
            oled_frame(bridge.scr_sent);
        }
    }

    // After a reset of the chip the devices take the level anew; the stepper keeps the button to itself
    if (!is_stepper_on && (bridge.btn_down != 0) != is_button_down) {
        bridge_set_button(&bridge, is_button_down);
    }
}

/* Core 0: The Monitor */

static uint32_t crc32_update(uint32_t crc, uint8_t byte)
{
    crc ^= byte;
    for (uint32_t i = 0; i < 8; ++i) {
        crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }

    return crc;
}

/*
    Takes a firmware image from the serial port: `size` bytes, which are a
    header, the text section, and the data section, as `asc2-emulated/asc.h`
    defines them. The text section becomes the boot ROM. The data section is
    kept and put into RAM at every reset.
*/
static void monitor_load(uint32_t size)
{
    chip_halt();
    typed_taken = typed_put;
    has_image = false;
    bridge.rom_len = 0;
    image_data_size = 0;

    printf("ok send\n");

    bin_fmt_header_t header = { 0 };
    uint32_t text_end = 0;
    uint32_t data_off = 0;
    uint32_t data_end = 0;
    const char *error = NULL;

    uint32_t crc = 0xffffffffu;
    for (uint32_t i = 0; i < size; ++i) {
        int c = getchar_timeout_us(LOAD_TIMEOUT_US);
        if (c == PICO_ERROR_TIMEOUT) {
            printf("err load: only %lu of %lu bytes came\n", (unsigned long) i, (unsigned long) size);
            return;
        }
        crc = crc32_update(crc, (uint8_t) c);

        if (i < sizeof(header)) {
            ((uint8_t *) &header)[i] = (uint8_t) c;
            if (i + 1 == sizeof(header)) {
                // The text section is filled up to a whole word, and the data section follows it in `image`
                text_end = sizeof(header) + header.text_sec_size;
                data_off = (header.text_sec_size + 3u) & ~3u;
                data_end = text_end + header.data_sec_size;
                if (header.magic != BIN_FMT_MAGIC) {
                    error = "the image has an incorrect magic number";
                } else if (header.text_sec_size > BOOT_ROM_SIZE || header.data_sec_size > LOAD_END - IMAGE_DATA_ADDR) {
                    error = "a section of the image is too big for the machine";
                } else if (data_off + header.data_sec_size > IMAGE_SIZE) {
                    error = "the image is too big for the memory of the bridge";
                } else if (data_end != size) {
                    error = "the size of the image differs from the sizes in its header";
                } else {
                    memset(image, 0, data_off);
                }
            }
        } else if (error == NULL && i < text_end) {
            image[i - sizeof(header)] = (uint8_t) c;
        } else if (error == NULL && i < data_end) {
            image[data_off + (i - text_end)] = (uint8_t) c;
        }
    }

    if (size < sizeof(header)) {
        error = "the image is shorter than its header";
    }
    if (error != NULL) {
        printf("err load: %s\n", error);
        return;
    }

    bridge.rom_len = data_off;
    image_data_off = data_off;
    image_data_size = header.data_sec_size;
    has_image = true;

    printf("ok load text=%lu data=%lu crc=%08lx\n",
           (unsigned long) header.text_sec_size, (unsigned long) header.data_sec_size, (unsigned long) (crc ^ 0xffffffffu));
}

/*
    The image for the power-up. `save` writes the loaded image into the
    flash, and the bridge that starts finds it there, loads it as `load`
    does, and runs it, so the machine boots with no computer that sends it
    an image. The note is written last, so a save that was cut off leaves
    no image.
*/
typedef struct kept_note
{
    uint32_t magic;   // `KEPT_MAGIC`
    uint32_t rom_len; // the three numbers that `load` sets
    uint32_t data_off;
    uint32_t data_size;
    uint32_t crc;     // of the bytes of the image
} kept_note_t;

static uint32_t crc32_of(const uint8_t *bytes, uint32_t len)
{
    uint32_t crc = 0xffffffffu;
    for (uint32_t i = 0; i < len; ++i) {
        crc = crc32_update(crc, bytes[i]);
    }

    return crc ^ 0xffffffffu;
}

// Returns the note of the image in the flash, or NULL if no whole image is there.
static const kept_note_t *kept_find(void)
{
    const kept_note_t *note = (const kept_note_t *) (XIP_BASE + KEPT_FLASH_OFF);
    const uint8_t *bytes = (const uint8_t *) (XIP_BASE + KEPT_FLASH_OFF + RP_DISK_SEC_SIZE);

    if (note->magic != KEPT_MAGIC || note->data_off > IMAGE_SIZE || note->data_size > IMAGE_SIZE - note->data_off ||
        note->rom_len != note->data_off || note->data_size > LOAD_END - IMAGE_DATA_ADDR ||
        crc32_of(bytes, note->data_off + note->data_size) != note->crc) {
        return NULL;
    }

    return note;
}

// What `kept_forget` and `kept_save` return when they fail
#define KEPT_BUSY       1 // the bus server does not let go of the flash
#define KEPT_NOT_ERASED 2 // the sector of the note does not read back erased

static const char *kept_failure(int failed)
{
    return failed == KEPT_BUSY ? "the bus server does not let go of the flash"
                               : "the note of the image does not read back erased";
}

// Erases the sector of the note and reads it back past the cache: 0 when every
// byte of it is erased, else KEPT_BUSY or KEPT_NOT_ERASED.
static int kept_forget(void)
{
    if (!flash_begin()) {
        return KEPT_BUSY;
    }
    flash_range_erase(KEPT_FLASH_OFF, RP_DISK_SEC_SIZE);
    flash_end();

    const uint8_t *bytes = flash_bytes(KEPT_FLASH_OFF);
    for (uint32_t i = 0; i < RP_DISK_SEC_SIZE; ++i) {
        if (bytes[i] != 0xff) {
            return KEPT_NOT_ERASED;
        }
    }

    return 0;
}

// Writes the loaded image and its note into the flash: 0, or KEPT_BUSY if the
// bus server does not let go of the flash (`flash_begin`) and KEPT_NOT_ERASED
// if the note's sector does not read back erased. The image is then not
// saved, and an image saved before may be gone too.
static int kept_save(void)
{
    uint32_t len = image_data_off + image_data_size;
    int failed = kept_forget();

    if (failed) {
        return failed;
    }
    for (uint32_t off = 0; off < len; off += RP_DISK_SEC_SIZE) {
        if (!flash_write_sector(KEPT_FLASH_OFF + RP_DISK_SEC_SIZE + off, image + off)) {
            return KEPT_BUSY;
        }
    }

    // `kept_forget` has left its sector for the note
    kept_note_t note = { KEPT_MAGIC, bridge.rom_len, image_data_off, image_data_size, crc32_of(image, len) };
    uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xff, sizeof(page));
    memcpy(page, &note, sizeof(note));
    if (!flash_begin()) {
        return KEPT_BUSY;
    }
    flash_range_program(KEPT_FLASH_OFF, page, sizeof(page));
    flash_end();
    return 0;
}

// Tells whether the flash keeps the image that is loaded, byte for byte,
// with a note of its numbers: a write that failed and left an older image,
// whole with its own sum, does not pass
static bool kept_is_image(void)
{
    uint32_t len = image_data_off + image_data_size;
    const kept_note_t *note = kept_find();

    return note != NULL && note->rom_len == bridge.rom_len && note->data_off == image_data_off &&
           note->data_size == image_data_size && note->crc == crc32_of(image, len) &&
           memcmp(flash_bytes(KEPT_FLASH_OFF + RP_DISK_SEC_SIZE), image, len) == 0;
}

// Loads the image of the flash, if there is one, and runs it.
static void kept_boot(void)
{
    const kept_note_t *note = kept_find();
    if (note == NULL) {
        return;
    }

    memcpy(image, (const uint8_t *) (XIP_BASE + KEPT_FLASH_OFF + RP_DISK_SEC_SIZE), note->data_off + note->data_size);
    bridge.rom_len = note->rom_len;
    image_data_off = note->data_off;
    image_data_size = note->data_size;
    has_image = true;
    chip_run(false);
}

// Reads the word at `addr` into `word`, 0 where nothing is. False if the
// FPGA's RAM did not answer.
static bool peek_word(uint32_t addr, uint32_t *word)
{
    *word = 0;
    if (addr < bridge.ram_low && bridge.ram_low - addr >= 4) {
        *word = mem_read(addr, 4);
#ifdef BRIDGE_PAIRED
    } else if (addr < bridge.ram_size && pair_state == PAIR_FPGA) {
        return order_read(addr, 1, word); // the FPGA's RAM
#endif
    } else if (addr >= BOOT_ROM_BASE && addr - BOOT_ROM_BASE < bridge.rom_len) {
        memcpy(word, image + (addr - BOOT_ROM_BASE), sizeof(*word));
    } else if (addr >= HIGH_BASE && addr - HIGH_BASE < HIGH_SIZE) {
        memcpy(word, high + (addr - HIGH_BASE), sizeof(*word));
    }

    return true;
}

// The unique number of the board, the serial number of its USB device: the
// host names it to picotool, which then finds this board or none
static const char *board_id(void)
{
    static char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    if (id[0] == 0) {
        pico_get_unique_board_id_string(id, sizeof(id));
    }
    return id;
}

static void monitor_stat(void)
{
    printf("ok stat running=%d clock_hz=%lu requests=%lu repeats=%lu recoveries=%lu quiet=%lu late=%lu lost=%lu guard=%lu "
           "ack_repairs=%lu console_lost=%lu typed_lost=%lu disk_reads=%lu disk_writes=%lu disk_errors=%lu watchdog=%d "
           "watchdog_resets=%lu disk_flash=0x%08lx disk_size=%lu stopped=%d fetches=%lu server_stops=%lu bus_offs=%lu deaf_stops=%lu "
           "read_sum_errors=%lu read_sum_us=%lu read_sum_sec=%lu write_sum_errors=%lu write_sum_us=%lu write_sum_sec=%lu board=%s",
           is_server_running ? 1 : 0, (unsigned long) chip_clock_hz(),
           (unsigned long) bus_stats.requests, (unsigned long) bus_stats.repeats, (unsigned long) bus_stats.recoveries,
           (unsigned long) bus_stats.quiet, (unsigned long) bus_stats.late, (unsigned long) bus_stats.lost,
           (unsigned long) bus_stats.guard, (unsigned long) bus_stats.ack_repairs, (unsigned long) bridge.con_out_lost,
           (unsigned long) typed_lost, (unsigned long) disk_reads, (unsigned long) disk_writes, (unsigned long) disk_errors,
           is_watchdog_on ? 1 : 0, (unsigned long) watchdog_resets, (unsigned long) (flash_fits() ? XIP_BASE + DISK_FLASH_OFF : 0),
           (unsigned long) (DISK_SECS * RP_DISK_SEC_SIZE), is_stopped ? 1 : 0, (unsigned long) fetch_cnt,
           (unsigned long) server_stops, (unsigned long) bus_offs, (unsigned long) deaf_stops,
           (unsigned long) bridge.read_sum_errors, (unsigned long) bridge.read_sum_time_us, (unsigned long) bridge.read_sum_sec,
           (unsigned long) write_sum_errors, (unsigned long) write_sum_time_us, (unsigned long) write_sum_sec, board_id());
#ifdef BRIDGE_PAIRED
    // The longest service on the link of each kind, against `OWN_SERVE_US` and `FORWARD_SERVE_US`
    printf(" own_word_us=%lu own_order_us=%lu own_picture_us=%lu own_read_us=%lu own_write_us=%lu own_stage_us=%lu forward_us=%lu",
           (unsigned long) own_us[OWN_KIND_WORD], (unsigned long) own_us[OWN_KIND_ORDER], (unsigned long) own_us[OWN_KIND_PICTURE],
           (unsigned long) own_us[OWN_KIND_READ], (unsigned long) own_us[OWN_KIND_WRITE], (unsigned long) own_us[OWN_KIND_STAGE],
           (unsigned long) forward_us);
#endif
    printf(" ram_size=%lu\n", (unsigned long) bridge.ram_size);
}

static void monitor_trace(void)
{
    uint32_t cnt = trace_cnt;
    for (uint32_t i = (cnt > TRACE_SIZE) ? cnt - TRACE_SIZE : 0; i < cnt; ++i) {
        trace_entry_t *entry = &trace[i & (TRACE_SIZE - 1u)];
        printf("%lu: header %02lx address %08lx data %08lx answer %lu\n",
               (unsigned long) i, (unsigned long) entry->hdr, (unsigned long) entry->addr,
               (unsigned long) entry->data, (unsigned long) entry->stat);
    }
    printf("ok trace %lu\n", (unsigned long) cnt);
}

static void monitor_faults(void)
{
    static const char *const kinds[] = {"quiet in the request", "late", "quiet in the answer", "guard", "guard without a request"};

    uint32_t cnt = fault_cnt;
    for (uint32_t i = (cnt > FAULT_LOG_SIZE) ? cnt - FAULT_LOG_SIZE : 0; i < cnt; ++i) {
        fault_entry_t *entry = &faults[i & (FAULT_LOG_SIZE - 1u)];
        printf("%lu: after %lu requests: %s, header %02lx address %08lx data %08lx, %lu of %lu, pins %08lx",
               (unsigned long) i, (unsigned long) entry->request, kinds[entry->kind], (unsigned long) entry->hdr,
               (unsigned long) entry->addr, (unsigned long) entry->wdata, (unsigned long) entry->done,
               (unsigned long) entry->wanted, (unsigned long) entry->pins);
        if (entry->flash) {
            printf(", flash off");
        }
        if (entry->has_next) {
            printf("; then header %02lx address %08lx data %08lx", (unsigned long) entry->next_hdr,
                   (unsigned long) entry->next_addr, (unsigned long) entry->next_wdata);
        }
        printf("\n");
    }

    static const char *const disk_kinds[] = {"no such command, sector or buffer", "wrong sum", "flash did not take it",
                                             "order refused", "order out of time"};

    uint32_t errors = disk_errors;
    for (uint32_t i = (errors > DISK_ERROR_LOG_SIZE) ? errors - DISK_ERROR_LOG_SIZE : 0; i < errors; ++i) {
        disk_error_t *entry = &disk_error_log[i % DISK_ERROR_LOG_SIZE];
        printf("disk error %lu: at %lu us: %s, command %lu sector %lu buffer %08lx\n", (unsigned long) i,
               (unsigned long) entry->time_us, disk_kinds[entry->kind], (unsigned long) entry->cmd,
               (unsigned long) entry->sec, (unsigned long) entry->buf);
    }
    printf("ok faults %lu\n", (unsigned long) cnt);
}

static void monitor_command(char *line)
{
    char *args = strchr(line, ' ');
    if (args != NULL) {
        *args++ = '\0';
    } else {
        args = line + strlen(line);
    }

    char *end = NULL;
    if (strcmp(line, "load") == 0) {
        unsigned long size = strtoul(args, &end, 0);
        if (end == args || *end != '\0') {
            printf("err load: the size of the image is missing\n");
        } else {
            monitor_load((uint32_t) size);
        }
    } else if (strcmp(line, "run") == 0) {
        bool is_held = strcmp(args, "stopped") == 0;
        if (!has_image) {
            printf("err run: no image is loaded\n");
        } else if (args[0] != '\0' && !is_held) {
            printf("err run: the only word that may follow is `stopped`\n");
        } else if (!is_wires_good) {
            printf("err run: the test of the wires has failed: %s; `wires` tests them again\n", wires_why);
        } else {
            // What was typed before is not for this run
            typed_taken = typed_put;
            printf("ok run\n");
            chip_run(is_held);
            if (is_held && is_server_running && chip_wait_still()) {
                monitor_rest_read();
            }
        }
    } else if (strcmp(line, "save") == 0) {
        if (!has_image) {
            printf("err save: no image is loaded\n");
        } else if (!flash_fits()) {
            printf("err save: the firmware reaches into the flash of the image and the disk (DISK_SECS)\n");
#ifdef BRIDGE_PSRAM
        } else if (!flash_is_free()) {
            printf("err save: this build writes the flash only while the chip is halted or held at rest\n");
#endif
        } else {
            int failed = kept_save();
            if (failed) {
                printf("err save: %s\n", kept_failure(failed));
            } else {
                printf(kept_is_image() ? "ok save\n" : "err save: the flash does not hold the image\n");
            }
        }
    } else if (strcmp(line, "forget") == 0) {
        if (!flash_fits()) {
            printf("err forget: the firmware reaches into the flash of the image and the disk (DISK_SECS)\n");
#ifdef BRIDGE_PSRAM
        } else if (!flash_is_free()) {
            printf("err forget: this build writes the flash only while the chip is halted or held at rest\n");
#endif
        } else {
            int failed = kept_forget();
            if (failed) {
                printf("err forget: %s\n", kept_failure(failed));
            } else {
                printf("ok forget\n");
            }
        }
    } else if (strcmp(line, "halt") == 0) {
        chip_halt();
        typed_taken = typed_put;
        printf("ok halt\n");
    } else if (strcmp(line, "wires") == 0) {
        chip_halt();
        typed_taken = typed_put;
        is_wires_told = true;
        if (wires_check()) {
            printf("ok wires");
            for (uint32_t i = 0; i < WIRES; ++i) {
                printf(" %s", wires[i].name);
            }
            printf("\n");
        } else {
            printf("err wires: %s\n", wires_why);
        }
    } else if (strcmp(line, "clock") == 0) {
        unsigned long div = strtoul(args, &end, 0);
        if (end == args || *end != '\0' || div < 2 || div > 65535) {
            printf("err clock: the divider is a number from 2 to 65535\n");
        } else if (is_server_running) {
            printf("err clock: the chip runs; halt it first\n");
        } else {
            clock_start((uint32_t) div);
            printf("ok clock %lu Hz\n", (unsigned long) chip_clock_hz());
        }
    } else if (strcmp(line, "peek") == 0) {
        unsigned long addr = strtoul(args, &end, 0);
        unsigned long cnt = (end != args && *end == ' ') ? strtoul(end + 1, NULL, 0) : 1;
        if (end == args || addr % 4 != 0 || cnt == 0 || cnt > 256) {
            printf("err peek: the address is a multiple of 4, and the number of words is at most 256\n");
        } else {
            bool read = true;
            for (unsigned long i = 0; read && i < cnt; ++i) {
                uint32_t word;
                read = peek_word((uint32_t) (addr + (4 * i)), &word);
                if (read) {
                    printf("%08lx: %08lx\n", addr + (4 * i), (unsigned long) word);
                } else {
                    printf("err peek: the FPGA's RAM did not answer at %08lx\n", addr + (4 * i));
                }
            }
            if (read) {
                printf("ok peek\n");
            }
        }
    } else if (strcmp(line, "poke") == 0) {
        unsigned long addr = strtoul(args, &end, 0);
        char *value_end = NULL;
        unsigned long value = (end != args && *end == ' ') ? strtoul(end + 1, &value_end, 0) : 0;
        uint32_t word = (uint32_t) value;
        if (end == args || value_end == NULL || value_end == end + 1 || addr % 4 != 0 || addr >= bridge.ram_size) {
            printf("err poke: the address is a multiple of 4 in RAM, and a value follows it\n");
        } else if (addr < bridge.ram_low && is_server_running) {
            printf("err poke: the chip runs; halt it first\n");
        } else if (!bridge_monitor_may_poke(&bridge, (uint32_t) addr)) {
            printf("err poke: the FPGA's RAM takes a word only while `stop` holds the CPU between two instructions\n");
        } else if (addr < bridge.ram_low) {
            mem_write(addr, 4, word);
            printf("ok poke\n");
#ifdef BRIDGE_PAIRED
        } else if (order_write((uint32_t) addr, 1, &word)) {
            printf("ok poke\n"); // the FPGA's RAM
        } else {
            printf("err poke: the FPGA has not taken the copy order\n");
#endif
        }
    } else if (strcmp(line, "stat") == 0) {
        monitor_stat();
    } else if (strcmp(line, "trace") == 0) {
        monitor_trace();
    } else if (strcmp(line, "faults") == 0) {
        monitor_faults();
    } else if (strcmp(line, "raw") == 0) {
        // The close of the port ends the mode, and the port says that it is open only with DTR
        if (!stdio_usb_connected()) {
            printf("err raw: the host has not raised DTR, so the close of the port could not end the mode\n");
        } else {
            is_raw = true;
            printf("ok raw\n");
        }
    } else if (strcmp(line, "stop") == 0) {
        if (!is_server_running) {
            printf("err stop: the chip is held in reset; `run stopped` starts it with its CPU held\n");
        } else {
            gpio_put(PIN_STOP, true);
            is_stopped = true;
            if (chip_wait_still()) {
                monitor_rest_read();
                printf("ok stop\n");
            } else {
                printf("err stop: the chip goes on with STOP high\n");
            }
        }
    } else if (strcmp(line, "step") == 0) {
        unsigned long cnt = (args[0] != '\0') ? strtoul(args, &end, 0) : 1;
        if ((args[0] != '\0' && (end == args || *end != '\0')) || cnt == 0 || cnt > MAX_STEPS) {
            printf("err step: the number of instructions is from 1 to %d\n", MAX_STEPS);
        } else if (!is_server_running || !is_stopped) {
            printf("err step: the CPU is not stopped\n");
        } else {
            const char *error = NULL;
            for (unsigned long i = 0; i < cnt && error == NULL; ++i) {
                error = chip_step(false);
            }
            if (error == NULL) {
                printf("ok step %lu\n", cnt);
            } else {
                printf("err step: %s\n", error);
            }
        }
    } else if (strcmp(line, "go") == 0) {
        bridge_monitor_resume(&bridge);
        gpio_put(PIN_STOP, false);
        is_stopped = false;
        is_stepper_on = false;
        printf("ok go\n");
    } else if (strcmp(line, "stepper") == 0) {
        if (strcmp(args, "off") == 0) {
            is_stepper_on = false;
            printf("ok stepper off; the CPU stays stopped until `go`\n");
        } else if (strcmp(args, "on") != 0) {
            printf("err stepper: on or off\n");
        } else if (!is_server_running) {
            printf("err stepper: the chip is held in reset; `run` or `run stopped` starts it\n");
        } else {
            gpio_put(PIN_STOP, true);
            is_stopped = true;
            if (chip_wait_still()) {
                is_stepper_on = true;
                stepper_steps = 0;
                stepper_show("press: next step");
                printf("ok stepper on; each press of the button runs one instruction\n");
            } else {
                printf("err stepper: the chip goes on with STOP high\n");
            }
        }
    } else if (strcmp(line, "regs") == 0) {
        if (!is_server_running) {
            printf("err regs: the chip is held in reset\n");
        } else {
            monitor_regs();
        }
    } else if (strcmp(line, "oled") == 0) {
        if (is_server_running) {
            printf("err oled: the chip runs and the display is its own; halt it first\n");
        } else if (monitor_show(args)) {
            if (is_oled_serial) {
                printf("ok oled sent over the clock and the data line; no display answered at 0x%02x or 0x%02x, and a display cannot answer this way, so look at it\n", OLED_ADDR, OLED_ADDR_OTHER);
            } else {
                printf("ok oled at 0x%02x\n", oled_addr);
            }
        } else {
            printf("err oled: the display stopped answering; check its wires\n");
        }
    } else if (strcmp(line, "shift") == 0) {
        unsigned long value = strtoul(args, &end, 0);
        if (end == args || *end != '\0' || value > OLED_RAM_WIDTH - RP_SCR_WIDTH) {
            printf("err shift: a number from 0 to %d\n", OLED_RAM_WIDTH - RP_SCR_WIDTH);
        } else {
            oled_shift = (uint32_t) value;
            is_oled_started = false; // the next frame clears the display and is sent whole
            printf("ok shift %lu\n", (unsigned long) oled_shift);
        }
    } else if (strcmp(line, "press") == 0) {
        unsigned long ms = (args[0] != '\0') ? strtoul(args, &end, 0) : 100;
        if ((args[0] != '\0' && (end == args || *end != '\0')) || ms == 0 || ms > 60000) {
            printf("err press: the time is a number of milliseconds from 1 to 60000\n");
        } else {
            press_end = timer_hw->timerawl + (uint32_t) ms * 1000u;
            is_press_played = true;
            printf("ok press %lu ms\n", ms);
        }
    } else if (strcmp(line, "frame") == 0) {
        if (bridge_screen_is_busy(&bridge)) {
            printf("err frame: a frame is on its way to the display; ask again\n");
        } else {
            // The console's text is in the frame memory itself; a program's frame is the copy that it has shown
            const uint32_t *frame = bridge.scr_console ? bridge.scr : bridge.scr_sent;
            for (uint32_t y = 0; y < RP_SCR_HEIGHT; ++y) {
                char row[RP_SCR_WIDTH + 1];
                for (uint32_t x = 0; x < RP_SCR_WIDTH; ++x) {
                    row[x] = ((frame[y * (RP_SCR_WIDTH / 32) + (x >> 5)] >> (x & 31)) & 1u) ? '#' : '.';
                }
                row[RP_SCR_WIDTH] = '\0';
                printf("%s\n", row);
            }
            printf("ok frame frames=%lu%s\n", (unsigned long) bridge.scr_done, bridge.scr_console ? " console" : "");
        }
    } else if (strcmp(line, "button") == 0) {
        printf("ok button down=%d presses=%lu\n", is_button_down ? 1 : 0, (unsigned long) button_presses);
    } else if (strcmp(line, "key") == 0) {
        uint8_t keys[MAX_KEYS];
        uint32_t cnt = 0;
        bool is_valid = true;
        for (char *pos = args; *pos != '\0' && is_valid;) {
            unsigned long key = strtoul(pos, &end, 16);
            is_valid = end != pos && key <= 0xff && (*end == ' ' || *end == '\0') && cnt < MAX_KEYS;
            if (is_valid) {
                keys[cnt++] = (uint8_t) key;
                pos = end + ((*end == ' ') ? 1 : 0);
            }
        }
        if (!is_valid || cnt == 0) {
            printf("err key: bytes in hex follow, %d at most\n", MAX_KEYS);
        } else {
            for (uint32_t i = 0; i < cnt; ++i) {
                kbd_send(keys[i]);
                busy_wait_us(rp_kbd_gap_us(chip_clock_hz()));
            }
            printf("ok key %lu\n", (unsigned long) cnt);
        }
    } else if (strcmp(line, "watchdog") == 0) {
        if (strcmp(args, "0") != 0 && strcmp(args, "1") != 0) {
            printf("err watchdog: 0 turns it off, 1 turns it on\n");
        } else {
            is_watchdog_on = args[0] == '1';
            printf("ok watchdog %d\n", is_watchdog_on ? 1 : 0);
        }
    } else if (strcmp(line, "hang") == 0) {
        if (!is_server_running) {
            printf("err hang: the chip does not run\n");
        } else {
            is_hang_asked = true;
            printf("ok hang\n");
        }
    } else if (strcmp(line, "deaf") == 0) {
        // The test of the watch's second case: the state machine stands
        // still, also through the server's own recoveries, which neither
        // repair ACK nor start it again; the chip's requests get no answer
        if (!is_server_running) {
            printf("err deaf: the chip does not run\n");
        } else {
            is_deaf_asked = true;
            hw_clear_bits(&pio0_hw->ctrl, CTRL_SM_ENABLE);
            printf("ok deaf\n");
        }
    } else if (line[0] != '\0') {
        printf("err %s: no such command\n", line);
    }
}

/* Core 0: The Console */

/*
    Moves bytes between the serial port and the console of the chip. Typed
    bytes wait in `typed` until the console's queue has room, so a program
    gets the lines that were typed while it did not read. While `typed` is
    full, nothing is read from the serial port, so a long text that is
    pasted into the terminal arrives whole. If it stays full for half a
    second, the program does not take its input, and the bytes that come
    are dropped: the key of the monitor may be among them, and the monitor
    is there for a program that has stopped. The Enter key of a terminal
    sends a carriage return, which the chip gets as a line feed. In the raw
    mode every byte passes unchanged both ways, and Ctrl-A is a byte like the
    others, until the host closes the port (`console.h`).
*/
static void console_work(void)
{
    static bool is_in_monitor;
    static char line[MAX_LINE_LEN];
    static size_t line_len;
    static bool was_full; // `typed` has been full since `full_start`
    static uint32_t full_start;
    static bool was_return;

    if (is_raw && !stdio_usb_connected()) {
        is_raw = false;
    }

    uint8_t byte;
    while (bridge_take_con_output(&bridge, &byte)) {
        if (is_raw) {
            putchar_raw(byte);
        } else {
            putchar(byte);
        }
    }

    while (typed_taken != typed_put && bridge_put_con_input(&bridge, typed[typed_taken % TYPED_SIZE])) {
        ++typed_taken;
    }

    for (uint32_t i = 0; i < CON_IN_SIZE; ++i) {
        bool is_full = typed_put - typed_taken == TYPED_SIZE;
        if (!is_full) {
            was_full = false;
        } else if (!was_full) {
            was_full = true;
            full_start = timer_hw->timerawl;
            return;
        } else if (timer_hw->timerawl - full_start < TYPED_WAIT_US) {
            return;
        }

        int c = getchar_timeout_us(0);
        if (c == PICO_ERROR_TIMEOUT) {
            return;
        }

        uint8_t typed_byte;
        typed_t kind = console_typed(is_raw, (uint8_t) c, was_return, &typed_byte);
        if (is_in_monitor) {
            if (c == '\r' || c == '\n') {
                line[line_len] = '\0';
                line_len = 0;
                is_in_monitor = false;
                printf("\n");
                monitor_command(line);
                return;
            } else if (c == '\b' || c == 0x7f) {
                if (line_len > 0) {
                    --line_len;
                    printf("\b \b");
                }
            } else if (line_len < MAX_LINE_LEN - 1) {
                line[line_len++] = (char) c;
                putchar(c);
            }
        } else if (kind == TYPED_MONITOR) {
            is_in_monitor = true;
            line_len = 0;
            printf("\n" PROGRAM_NAME "> ");
        } else if (kind == TYPED_SKIP) {
            // A terminal that sends both for the Enter key has sent the line feed already
        } else if (is_full) {
            ++typed_lost;
        } else {
            typed[typed_put % TYPED_SIZE] = typed_byte;
            ++typed_put;
        }
        was_return = c == '\r';
    }
}

int main(void)
{
#if PICO_RP2040
    // The RP2040 needs a higher core voltage for this system clock
    vreg_set_voltage(VREG_VOLTAGE_1_15);
    sleep_ms(10);
#endif
    set_sys_clock_khz(SYS_CLOCK_KHZ, true);

    bridge.ram_size = mem_size();
    bridge.ram_low = mem_size();
#ifdef BRIDGE_PSRAM
    is_ram_in_psram = mem_is_psram();
#endif
    bridge.rom = image;
    bridge.high = high;
    bridge.rom_len = 0;
    bridge_reset(&bridge);

    pins_init();
#if TT_DEMOBOARD_V3
    pio_set_gpio_base(pio0, PIO_GPIO_BASE);
#endif
    pio_offset = pio_add_program(pio0, &rpbus_program);
    clock_start(CHIP_CLOCK_DIV);
    chip_halt();
#if TT_DEMOBOARD_V3
    design_select();
#endif
    wires_check();

#if PICO_RP2040
    flash_calls_init();
#endif
    stdio_usb_init();
    watch_work();
    kept_boot();

    for (;;) {
        wires_work();
        watch_work();
        server_stop_work();
        console_work();
        disk_work();
#ifdef BRIDGE_WINDOW
        pair_work();
#endif
        watchdog_work();
        bus_off_work();
        button_reset_work();
        button_work();
        screen_work();
        console_screen_work();
    }
}

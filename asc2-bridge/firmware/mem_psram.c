/*
    The PSRAM back end of `mem.h`: the RAM of the chip is the PSRAM on the
    QSPI bus of an RP2350, on chip select 1, which the QMI maps into the
    address space through XIP. A board without PSRAM, or with PSRAM that
    fails the test at start, keeps the RAM in an array as `mem_array.c` does.
*/

#include <stdbool.h>
#include <string.h>

#include "mem.h"

/* Sizes */

#define PSRAM_MIN_SIZE (1u << 20)  // the smallest PSRAM the probe accepts
#define PSRAM_MAX_SIZE (8u << 20)  // the most RAM below the boot ROM
#define PSRAM_WINDOW   (16u << 20) // the QMI's window of chip select 1

#define PSRAM_MARK 0x5A3CC3A5u // what the probe writes at the address 0

/* The Window */

/*
    The firmware reaches the PSRAM through two windows of XIP: the cached one
    for the bus, and the one that passes the cache for the probe and the
    test, so that they read the PSRAM itself. A test on another computer
    builds this file against a model of the PSRAM (`test/psram_model.c`).
*/
#if PICO_ON_DEVICE

#include "pico.h"
#include "hardware/address_mapped.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"

#include "pins.h"

#define MEM_CORE1(name) __not_in_flash_func(name)

#if !PICO_RP2350
#error "The PSRAM back end needs an RP2350"
#endif

// The pin of chip select 1, from the board file: the SDK names it
// `PICO_PSRAM_CS_PIN`, and the file of the Pimoroni Pico Plus 2 also in its own way
#if defined(PSRAM_CS_PIN)
#elif defined(PICO_PSRAM_CS_PIN)
#define PSRAM_CS_PIN PICO_PSRAM_CS_PIN
#elif defined(PIMORONI_PICO_PLUS2_PSRAM_CS_PIN)
#define PSRAM_CS_PIN PIMORONI_PICO_PLUS2_PSRAM_CS_PIN
#else
#error "The board file gives no pin of the PSRAM's chip select (PICO_PSRAM_CS_PIN)"
#endif

// The chip select must be a pin that the bridge leaves free (`pins.h`). The
// SparkFun Pro Micro RP2350 has it on GPIO19, a pin of the debug port.
#if (PSRAM_CS_PIN >= PINS_FIRST && PSRAM_CS_PIN < PINS_END) || PSRAM_CS_PIN == PIN_RST || \
    PSRAM_CS_PIN == PIN_BRIDGE_DRIVES || PSRAM_CS_PIN == PIN_BUTTON || PSRAM_CS_PIN == PIN_OLED_SDA || \
    PSRAM_CS_PIN == PIN_OLED_SCL || PSRAM_CS_PIN == PIN_OLED_RST || PSRAM_CS_PIN == PIN_OLED_DC
#error "The PSRAM's chip select is a pin that the bridge uses (pins.h): this board cannot keep the chip's RAM in its PSRAM"
#endif

#define PSRAM_CACHED   ((volatile uint8_t *) (XIP_BASE + PSRAM_WINDOW))
#define PSRAM_UNCACHED ((volatile uint32_t *) (XIP_NOCACHE_NOALLOC_BASE + PSRAM_WINDOW))

// The APS6404L, an 8 MB PSRAM: the commands, and its limits in time
#define PSRAM_CMD_QUAD_END 0xF5           // leaves the quad mode, sent in quad
#define PSRAM_CMD_READ_ID  0x9F
#define PSRAM_CMD_RESET_EN 0x66
#define PSRAM_CMD_RESET    0x99
#define PSRAM_CMD_QUAD_ON  0x35
#define PSRAM_CMD_READ     0xEB           // quad read, 6 cycles of wait
#define PSRAM_CMD_WRITE    0x38           // quad write
#define PSRAM_KGD          0x5D           // the second byte of the ID of a good die
#define PSRAM_MAX_HZ       133000000      // the fastest clock
#define PSRAM_MAX_SELECT_FS 8000000000ull // tCEM, the longest select, 8 us
#define PSRAM_MIN_DESELECT_FS 18000000ull // tCPH, the shortest deselect, 18 ns

// Sends one byte in direct mode and returns the byte read meanwhile
static uint8_t __no_inline_not_in_flash_func(psram_direct)(uint32_t tx)
{
    qmi_hw->direct_tx = tx;
    while ((qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS) == 0) {
    }
    while ((qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) != 0) {
    }

    return (uint8_t) qmi_hw->direct_rx;
}

// Sends a command of one byte with chip select 1 held
static void __no_inline_not_in_flash_func(psram_command)(uint32_t tx)
{
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    psram_direct(tx);
    qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
}

/*
    Talks to the PSRAM in the QMI's direct mode, which takes the QSPI bus
    from the flash, so this runs from RAM with the interrupts off. Returns
    whether the ID is that of a PSRAM. Then puts it in quad mode and sets
    the window of chip select 1: the commands of a quad read and write, the
    timing for the system clock, and write access.
*/
static bool __no_inline_not_in_flash_func(psram_start)(void)
{
    gpio_set_function(PSRAM_CS_PIN, GPIO_FUNC_XIP_CS1);
    uint32_t irq = save_and_disable_interrupts();

    qmi_hw->direct_csr = 30 << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    while ((qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) != 0) {
    }

    // A PSRAM left in quad mode by an earlier run reads no ID until it leaves
    psram_command(QMI_DIRECT_TX_OE_BITS | QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB |
        PSRAM_CMD_QUAD_END);

    // The ID: the command, three bytes of address, then the maker and the KGD
    uint8_t kgd = 0;
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    for (int i = 0; i < 6; ++i) {
        uint8_t rx = psram_direct(i == 0 ? PSRAM_CMD_READ_ID : 0xFF);
        if (i == 5) {
            kgd = rx;
        }
    }
    qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;

    bool found = kgd == PSRAM_KGD;
    if (found) {
        psram_command(PSRAM_CMD_RESET_EN);
        psram_command(PSRAM_CMD_RESET);
        psram_command(PSRAM_CMD_QUAD_ON);
    }
    qmi_hw->direct_csr = 0;

    if (found) {
        // The clock of the PSRAM is the system clock divided; above 100 MHz
        // the data come a cycle later
        uint32_t sys_hz = clock_get_hz(clk_sys);
        uint32_t div = (sys_hz + PSRAM_MAX_HZ - 1) / PSRAM_MAX_HZ;
        if (div == 1 && sys_hz > 100000000) {
            div = 2;
        }
        uint32_t rxdelay = div + (sys_hz / div > 100000000 ? 1 : 0);
        uint64_t period_fs = 1000000000000000ull / sys_hz;
        uint32_t max_select = (uint32_t) (PSRAM_MAX_SELECT_FS / 64 / period_fs); // in 64 cycles
        uint32_t min_deselect = (uint32_t) ((PSRAM_MIN_DESELECT_FS + period_fs - 1) / period_fs) - (div + 1) / 2;

        qmi_hw->m[1].timing = QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
            3 << QMI_M1_TIMING_SELECT_HOLD_LSB | 1 << QMI_M1_TIMING_COOLDOWN_LSB |
            rxdelay << QMI_M1_TIMING_RXDELAY_LSB | max_select << QMI_M1_TIMING_MAX_SELECT_LSB |
            min_deselect << QMI_M1_TIMING_MIN_DESELECT_LSB | div << QMI_M1_TIMING_CLKDIV_LSB;
        qmi_hw->m[1].rfmt = QMI_M1_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_PREFIX_WIDTH_LSB |
            QMI_M1_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_RFMT_ADDR_WIDTH_LSB |
            QMI_M1_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_SUFFIX_WIDTH_LSB |
            QMI_M1_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_RFMT_DUMMY_WIDTH_LSB |
            QMI_M1_RFMT_DATA_WIDTH_VALUE_Q << QMI_M1_RFMT_DATA_WIDTH_LSB |
            QMI_M1_RFMT_PREFIX_LEN_VALUE_8 << QMI_M1_RFMT_PREFIX_LEN_LSB |
            6 << QMI_M1_RFMT_DUMMY_LEN_LSB; // 6 nibbles of wait
        qmi_hw->m[1].rcmd = PSRAM_CMD_READ << QMI_M1_RCMD_PREFIX_LSB;
        qmi_hw->m[1].wfmt = QMI_M1_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_PREFIX_WIDTH_LSB |
            QMI_M1_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_WFMT_ADDR_WIDTH_LSB |
            QMI_M1_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_SUFFIX_WIDTH_LSB |
            QMI_M1_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_WFMT_DUMMY_WIDTH_LSB |
            QMI_M1_WFMT_DATA_WIDTH_VALUE_Q << QMI_M1_WFMT_DATA_WIDTH_LSB |
            QMI_M1_WFMT_PREFIX_LEN_VALUE_8 << QMI_M1_WFMT_PREFIX_LEN_LSB;
        qmi_hw->m[1].wcmd = PSRAM_CMD_WRITE << QMI_M1_WCMD_PREFIX_LSB;
        hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
    }

    restore_interrupts(irq);
    return found;
}

static inline uint32_t psram_get(uint32_t addr)
{
    return PSRAM_UNCACHED[addr / 4];
}

static inline void psram_put(uint32_t addr, uint32_t value)
{
    PSRAM_UNCACHED[addr / 4] = value;
}

static inline uint8_t psram_get8(uint32_t addr)
{
    return PSRAM_CACHED[addr];
}

static inline void psram_put8(uint32_t addr, uint8_t value)
{
    PSRAM_CACHED[addr] = value;
}

#else

#define MEM_CORE1(name) name

bool psram_model_start(void);
uint32_t psram_model_get(uint32_t addr);
void psram_model_put(uint32_t addr, uint32_t value);
uint8_t psram_model_get8(uint32_t addr);
void psram_model_put8(uint32_t addr, uint8_t value);

#define psram_start psram_model_start
#define psram_get   psram_model_get
#define psram_put   psram_model_put
#define psram_get8  psram_model_get8
#define psram_put8  psram_model_put8

#endif

/* The Test at Start */

static uint8_t ram[MEM_ARRAY_SIZE] __attribute__((aligned(4))); // without PSRAM
static uint32_t psram_size; // 0 without PSRAM
static bool started;

/*
    Finds the size of the PSRAM: writes a mark at 0, then a value of its own
    at each power of two, and reads both back. The first address whose value
    lands on the mark wraps round, and that is the size. Returns 0 when the
    PSRAM keeps nothing, or less than `PSRAM_MIN_SIZE`.
*/
static uint32_t psram_probe(void)
{
    psram_put(0, PSRAM_MARK);
    if (psram_get(0) != PSRAM_MARK) {
        return 0;
    }

    uint32_t size = 4096;
    for (; size < PSRAM_WINDOW; size <<= 1) {
        psram_put(size, PSRAM_MARK ^ size);
        if (psram_get(0) != PSRAM_MARK || psram_get(size) != (PSRAM_MARK ^ size)) {
            break; // `size` wrapped round to 0, or holds nothing
        }
    }
    if (size < PSRAM_MIN_SIZE) {
        return 0;
    }

    return size;
}

/*
    Checks every word of `size` bytes with a pattern that differs at every
    address and then with its complement, so that a bit stuck at either value
    and two addresses that share a word fail. Leaves the RAM zero, as the
    array starts.
*/
static bool psram_check(uint32_t size)
{
    for (uint32_t pass = 0; pass < 2; ++pass) {
        uint32_t flip = pass == 0 ? 0 : 0xFFFFFFFFu;
        for (uint32_t a = 0; a < size; a += 4) {
            psram_put(a, (a * 0x9E3779B1u) ^ flip);
        }
        for (uint32_t a = 0; a < size; a += 4) {
            if (psram_get(a) != ((a * 0x9E3779B1u) ^ flip)) {
                return false;
            }
        }
    }
    for (uint32_t a = 0; a < size; a += 4) {
        psram_put(a, 0);
    }

    return true;
}

// Sets the PSRAM up and tests it once, at the first call of `mem_size`,
// which comes before core 1 starts
static void mem_start(void)
{
    started = true;
    if (!psram_start()) {
        return;
    }

    uint32_t size = psram_probe();
    if (size > PSRAM_MAX_SIZE) {
        size = PSRAM_MAX_SIZE;
    }
    if (size != 0 && psram_check(size)) {
        psram_size = size;
    }
}

/* The Interface */

uint32_t mem_size(void)
{
    if (!started) {
        mem_start();
    }

    return psram_size != 0 ? psram_size : MEM_ARRAY_SIZE;
}

bool mem_is_psram(void)
{
    return mem_size() != 0 && psram_size != 0;
}

// The loops copy byte by byte: the firmware builds them so that they call no
// `memcpy`, which lies in the flash
uint32_t MEM_CORE1(mem_read)(uint32_t addr, uint32_t size)
{
    uint32_t value = 0;
    for (uint32_t i = 0; i < size; ++i) {
        uint8_t byte = psram_size != 0 ? psram_get8(addr + i) : ram[addr + i];
        value |= (uint32_t) byte << (8 * i);
    }

    return value;
}

void MEM_CORE1(mem_write)(uint32_t addr, uint32_t size, uint32_t value)
{
    for (uint32_t i = 0; i < size; ++i) {
        uint8_t byte = (uint8_t) (value >> (8 * i));
        if (psram_size != 0) {
            psram_put8(addr + i, byte);
        } else {
            ram[addr + i] = byte;
        }
    }
}

void mem_copy_in(uint32_t addr, const void *src, uint32_t len)
{
    const uint8_t *bytes = src;
    if (psram_size == 0) {
        memcpy(ram + addr, src, len);
        return;
    }
    for (uint32_t i = 0; i < len; ++i) {
        psram_put8(addr + i, bytes[i]);
    }
}

void mem_copy_out(void *dst, uint32_t addr, uint32_t len)
{
    uint8_t *bytes = dst;
    if (psram_size == 0) {
        memcpy(dst, ram + addr, len);
        return;
    }
    for (uint32_t i = 0; i < len; ++i) {
        bytes[i] = psram_get8(addr + i);
    }
}

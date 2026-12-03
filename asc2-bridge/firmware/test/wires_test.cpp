// The test of the wires (`../wires.h`) on a model of the wires between the
// bridge and the chip, with the chip's own top module in Verilator, held in
// reset as the bridge holds it. Each run plants one fault: a wire held low
// or high, as by a short to ground or to the supply, a wire of the chip cut,
// or two wires joined. A run with no fault must pass, and every other must
// fail and name a wire of the fault. The test must never drive a wire
// against a level that the chip, a short or another driven wire holds;
// `chip_halt` leaves ACK pulled low, not driven, so nothing is driven
// before the test either.
//
// Two faults pass, as the header of `wires.h` says, and are not planted: a
// wire of the bus or ACK cut, and a wire of the chip held low.
//
// The build for the demo board of Tiny Tapeout has TT_DEMOBOARD_V3 set, the
// one for the Waveshare RP2350-Tiny WAVESHARE_RP2350_TINY, and the third one
// has the pins of the Pico.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Vchip.h"
#include "verilated.h"

#ifndef WIRES_FILE
#define WIRES_FILE "../wires.h"
#endif
#include WIRES_FILE

#if TT_DEMOBOARD_V3
#define BOARD_NAME "the demo board"
#elif defined(WAVESHARE_RP2350_TINY)
#define BOARD_NAME "the Waveshare RP2350-Tiny"
#else
#define BOARD_NAME "the Pico"
#endif

#define RESET_CLOCKS 32 // chip clocks of a reset, as `bridge.c` gives it before the test
#define WAIT_CLOCKS  8  // chip clocks of `wire_wait`

// The wires of the model; FRAME and BUS_OFF only on the demo board
enum
{
    NET_D0,
    NET_ACK = NET_D0 + 8,
    NET_REQ,
    NET_UIO_OE,
    NET_FRAME,
    NET_BUS_OFF,
    NETS
};

static const char *net_names[NETS] = {"D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "ACK", "REQ", "UIO_OE", "FRAME", "BUS_OFF"};

typedef enum
{
    FAULT_NONE,
    FAULT_LOW,   // the wire is held low
    FAULT_HIGH,  // the wire is held high
    FAULT_CUT,   // the wire is cut between the two sides
    FAULT_JOINED // the wire is joined to the wire `other`
} fault_kind_t;

typedef struct
{
    fault_kind_t kind;
    int net;
    int other;
} fault_t;

// The bridge's end of each wire
typedef struct
{
    bool is_driven;
    bool level; // the level that the bridge drives
    bool is_up; // the pull of a wire that the bridge does not drive
} end_t;

static Vchip *chip;
static fault_t fault;
static end_t ends[NETS];
static bool bridge_levels[NETS]; // what the bridge reads
static bool chip_levels[NETS];   // what the chip reads
static bool is_fought[NETS];     // the bridge drives the wire against the chip or a short
static uint32_t fights;          // times that the test has driven a wire against the chip or a short
static char fight_why[128];

static bool board_has(int net)
{
#ifndef PIN_FRAME
    if (net == NET_FRAME) {
        return false;
    }
#endif
#ifndef PIN_BUS_OFF
    if (net == NET_BUS_OFF) {
        return false;
    }
#endif
    return net >= 0 && net < NETS;
}

static int pin_net(uint32_t pin)
{
    if (pin >= PIN_UIO && pin < PIN_UIO + 8) {
        return NET_D0 + (int) (pin - PIN_UIO);
    }
    if (pin == PIN_ACK) {
        return NET_ACK;
    }
    if (pin == PIN_REQ) {
        return NET_REQ;
    }
    if (pin == PIN_CHIP_DRIVES) {
        return NET_UIO_OE;
    }
#ifdef PIN_FRAME
    if (pin == PIN_FRAME) {
        return NET_FRAME;
    }
#endif
#ifdef PIN_BUS_OFF
    if (pin == PIN_BUS_OFF) {
        return NET_BUS_OFF;
    }
#endif
    fprintf(stderr, "FAILED: wires_test (%s): the test touches pin %u, which is no wire to the chip\n", BOARD_NAME, (unsigned) pin);
    exit(EXIT_FAILURE);
}

// Whether the chip drives a wire, and with what level
static bool chip_drives(int net, bool *level)
{
    if (net < NET_ACK) {
        *level = (chip->uio_out >> (net - NET_D0)) & 1u;
        return (chip->uio_oe >> (net - NET_D0)) & 1u;
    }
    static const int bits[NETS] = {0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 2, 3, 5};
    if (bits[net] < 0) {
        return false;
    }
    *level = (chip->uo_out >> bits[net]) & 1u;
    return true;
}

/*
    Each wire has two ends, the bridge's and the chip's, which are one node
    of the circuit unless the wire is cut. Joined wires are one node. The
    node of an end is the number of its wire, or NETS and more for the
    chip's end of a cut wire.
*/
static int node(int net, bool is_chip_end)
{
    if (fault.kind == FAULT_JOINED && net == fault.other) {
        net = fault.net;
    }
    if (fault.kind == FAULT_CUT && net == fault.net && is_chip_end) {
        return NETS + net;
    }
    return net;
}

/*
    The level of each node from what drives it: a short to a rail first,
    then the drivers, where low wins between two, then the bridge's pulls,
    and low with nothing at all. The bridge fights when it drives a node
    against the chip, a rail, or another of its own pins on a joined wire.
*/
static void settle(void)
{
    bool is_held[2 * NETS] = {false};
    bool held[2 * NETS] = {false};
    bool has_low[2 * NETS] = {false};
    bool has_high[2 * NETS] = {false};
    bool has_pull[2 * NETS] = {false};
    bool pull[2 * NETS];
    bool levels[2 * NETS];

    for (int i = 0; i < 2 * NETS; ++i) {
        pull[i] = true;
    }
    if (fault.kind == FAULT_LOW || fault.kind == FAULT_HIGH) {
        is_held[node(fault.net, false)] = true;
        held[node(fault.net, false)] = fault.kind == FAULT_HIGH;
    }
    for (int net = 0; net < NETS; ++net) {
        const end_t *end = &ends[net];
        int n = node(net, false);
        if (end->is_driven) {
            has_low[n] |= !end->level;
            has_high[n] |= end->level;
        } else {
            has_pull[n] = true;
            pull[n] = pull[n] && end->is_up;
        }
        bool level;
        if (chip_drives(net, &level)) {
            n = node(net, true);
            has_low[n] |= !level;
            has_high[n] |= level;
        }
    }
    for (int n = 0; n < 2 * NETS; ++n) {
        if (is_held[n]) {
            levels[n] = held[n];
        } else if (has_low[n] || has_high[n]) {
            levels[n] = !has_low[n];
        } else {
            levels[n] = has_pull[n] && pull[n];
        }
    }
    for (int net = 0; net < NETS; ++net) {
        const end_t *end = &ends[net];
        int n = node(net, false);
        is_fought[net] = end->is_driven && ((is_held[n] && held[n] != end->level) || (end->level ? has_low[n] : has_high[n]));
        bridge_levels[net] = levels[n];
        chip_levels[net] = levels[node(net, true)];
    }

    uint8_t uio_in = 0;
    for (int i = 0; i < 8; ++i) {
        uio_in |= (uint8_t) (chip_levels[NET_D0 + i] << i);
    }
    chip->uio_in = uio_in;
    // ACK, and SAFE_N and the lines of the keyboard high; IRQ, the debug port and STOP low
    chip->ui_in = (uint8_t) (0x68 | chip_levels[NET_ACK]);
}

static void clocks(uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i) {
        chip->clk = 0;
        chip->eval();
        settle();
        chip->eval();
        chip->clk = 1;
        chip->eval();
        settle();
        chip->eval();
    }
}

static void wire_pull(uint32_t pin, bool is_up)
{
    end_t *end = &ends[pin_net(pin)];
    end->is_driven = false;
    end->is_up = is_up;
    settle();
}

// The chip in reset and the shorts stay as they are, so a fight starts only here
static void wire_drive(uint32_t pin, bool level)
{
    int net = pin_net(pin);
    ends[net].is_driven = true;
    ends[net].level = level;
    settle();
    if (is_fought[net] && fights++ == 0) {
        snprintf(fight_why, sizeof(fight_why), "the test drives %s %d against a level that the chip, a short or another driven wire holds", net_names[net], (int) level);
    }
}

static bool wire_read(uint32_t pin)
{
    settle();
    return bridge_levels[pin_net(pin)];
}

static void wire_wait(void)
{
    clocks(WAIT_CLOCKS);
}

// The ends as `chip_halt` leaves them: the bus and the wires of the chip pulled, ACK pulled low
static void ends_rest(void)
{
    for (int net = 0; net < NETS; ++net) {
        ends[net].is_driven = false;
        ends[net].level = false;
        ends[net].is_up = net < NET_ACK ? BUS_PULL_UP : false;
    }
}

// After a failure the test drives nothing, and ACK is pulled down
static bool ends_are_rest(bool is_good)
{
    for (int net = 0; net < NETS; ++net) {
        if (!board_has(net)) {
            continue;
        }
        bool is_driven = net == NET_ACK && is_good;
        if (ends[net].is_driven != is_driven || (is_driven && ends[net].level) || (!is_driven && ends[net].is_up != (net < NET_ACK ? BUS_PULL_UP : false))) {
            return false;
        }
    }
    return true;
}

static uint32_t runs;

/*
    Plants a fault, runs the test and checks its end: a pass with no fault,
    otherwise a failure that names `net` or `other`; no fight in either, and
    every wire left as `chip_halt` leaves it, but for ACK after a pass, which
    the test leaves driven low.
*/
static void run(fault_kind_t kind, int net, int other)
{
    static const char *kinds[] = {"no fault", "held low", "held high", "cut", "joined to"};
    char what[64];
    if (kind == FAULT_JOINED) {
        snprintf(what, sizeof(what), "%s %s %s", net_names[net], kinds[kind], net_names[other]);
    } else if (kind == FAULT_NONE) {
        snprintf(what, sizeof(what), "%s", kinds[kind]);
    } else {
        snprintf(what, sizeof(what), "%s %s", net_names[net], kinds[kind]);
    }

    fault.kind = kind;
    fault.net = net;
    fault.other = other;
    ends_rest();
    clocks(WAIT_CLOCKS);
    fights = 0;

    char why[96];
    bool is_good = wires_test(why, sizeof(why));
    ++runs;

    bool is_named = false;
    if (kind != FAULT_NONE) {
        size_t len = strlen(net_names[net]);
        is_named = strncmp(why, net_names[net], len) == 0 && why[len] == ' ';
        if (kind == FAULT_JOINED) {
            len = strlen(net_names[other]);
            is_named = is_named || (strncmp(why, net_names[other], len) == 0 && why[len] == ' ');
        }
    }

    const char *wrong = NULL;
    if (fights > 0) {
        wrong = fight_why;
    } else if (kind == FAULT_NONE && !is_good) {
        wrong = why;
    } else if (kind != FAULT_NONE && is_good) {
        wrong = "the test passes";
    } else if (kind != FAULT_NONE && !is_named) {
        wrong = why;
    } else if (!ends_are_rest(is_good)) {
        wrong = "the test leaves a wire otherwise than a held chip has it";
    }
    if (wrong != NULL) {
        fprintf(stderr, "FAILED: wires_test (%s), %s: %s\n", BOARD_NAME, what, wrong);
        exit(EXIT_FAILURE);
    }
    if (kind != FAULT_NONE && net == NET_D0 + 3 && kind == FAULT_LOW) {
        printf("wires_test (%s): D3 held low: err wires: %s\n", BOARD_NAME, why);
    }
}

int main(int argc, char **argv)
{
    Verilated::commandArgs(argc, argv);
    Verilated::randReset(2);
    chip = new Vchip;

    // The chip in reset for its clocks, as the bridge holds it before the test
    chip->rst_n = 0;
    chip->ena = 1;
    ends_rest();
    clocks(RESET_CLOCKS);

    run(FAULT_NONE, 0, 0);
    for (int net = 0; net < NETS; ++net) {
        if (!board_has(net)) {
            continue;
        }
        if (net <= NET_ACK) {
            run(FAULT_LOW, net, 0);
            run(FAULT_HIGH, net, 0);
        } else {
            run(FAULT_HIGH, net, 0);
            run(FAULT_CUT, net, 0);
        }
    }
    for (int net = NET_D0; net < NET_ACK; ++net) {
        run(FAULT_JOINED, net, net + 1);
    }
    run(FAULT_JOINED, NET_D0 + 7, NET_REQ);
    run(FAULT_NONE, 0, 0);

    int wire_count = 0;
    for (int net = 0; net < NETS; ++net) {
        wire_count += board_has(net);
    }
    printf("passed: wires_test (%s: %d wires, %u runs, each planted fault named)\n", BOARD_NAME, wire_count, (unsigned) runs);

    chip->final();
    delete chip;
    return EXIT_SUCCESS;
}

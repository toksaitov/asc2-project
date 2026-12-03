/*
 * The ASC2 machine: the Almurut II SoC with its RAM, boot ROM, high page and
 * devices, as `asc_t` of `asc2-emulated/asc.h` has them, the firmware loader
 * of `firmware_load`, and a run as `asc_reftrace` takes it: the input of
 * the console, the events of the keyboard and the button, the end, and the
 * screen file.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qapi/error.h"
#include "qapi/visitor.h"
#include "qemu/ctype.h"
#include "qemu/error-report.h"
#include "qemu/main-loop.h"
#include "hw/core/boards.h"
#include "hw/core/irq.h"
#include "hw/core/sysbus.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/qdev-properties-system.h"
#include "hw/input/alm_kbdc.h"
#include "hw/intc/alm_pic.h"
#include "hw/misc/alm_bridge.h"
#include "hw/timer/alm_pit.h"
#include "system/address-spaces.h"
#include "system/blockdev.h"
#include "system/memory.h"
#include "system/reset.h"
#include "system/qtest.h"
#include "system/system.h"
#include "cpu.h"

/* The Memory Map, as `asc.h` has it */

#define ASC2_PAGE_SIZE 0x1000
#define ASC2_RAM_MIN   (2 * ASC2_PAGE_SIZE)
#define ASC2_RAM_MAX   0x800000 // the 8 MB below the boot ROM
#define ASC2_RAM_SIZE  0x30000  // RAM_SIZE of `asc.h`, the default of -m
#define ASC2_ROM_BASE  0x800000
#define ASC2_ROM_SIZE  0x40000
#define ASC2_HIGH_BASE 0xFFFFF000
#define ASC2_HIGH_SIZE 0x400
#define ASC2_DATA_ADDR 0x1000   // the data section, after the vector table

/* The header of an asb2 image: the magic and the sizes of its sections. */
#define ASC2_IMAGE_MAGIC 0x61736232 // "asb2"

/* The value of r0 with which a test passes. */
#define ASC2_PASS_CODE 0x600d

/*
 * An event of the run, as a row of the event file of `asc_reftrace -e`:
 * after the retirement of order `order`, a byte from the keyboard or a
 * press or release of the button.
 */
typedef struct Asc2Event {
    uint64_t order;
    uint8_t scancode;
    bool is_button;
    bool is_down;
} Asc2Event;

#define TYPE_ASC2_MACHINE MACHINE_TYPE_NAME("asc2")
OBJECT_DECLARE_SIMPLE_TYPE(Asc2MachineState, ASC2_MACHINE)

struct Asc2MachineState {
    MachineState parent_obj;

    MemoryRegion rom;
    MemoryRegion high;

    AlmCPU *cpu;
    AlmPICState *pic;
    AlmPITState *pit;
    AlmKBDCState *kbdc;
    AlmBridgeState *bridge;
    qemu_irq cpu_irq; // INTR of the CPU
    int vector;       // in lockstep, the vector of the last turn, or -1

    /* The firmware image, loaded again at each system reset */
    uint8_t *text;
    uint32_t text_size;
    uint8_t *data;
    uint32_t data_size;

    /* The properties of a run */
    bool initialized;
    bool dirty_ram;
    bool lockstep;
    uint64_t max_retired;
    char *until;
    char *end_file;
    char *input_file;
    char *prompt;
    char *event_file;
    char *screen_file;
    char *trace_file;
    AlmTrace trace;

    /*
     * The input of the console: the bridge takes the bytes before `end`
     * as fast as the program reads them. With `prompt`, `end` moves past
     * the next line each time the console prints the prompt.
     */
    uint8_t *input;
    size_t input_size;
    size_t input_pos;
    size_t input_end;

    /* The events, in order, and the next one */
    Asc2Event *events;
    size_t events_count;
    size_t events_pos;
    bool event_due; // in lockstep, the next event comes at this turn

    /* The last bytes of the console, matched against `prompt` and `until` */
    uint64_t console_count;
    char *prompt_tail;
    size_t prompt_len;
    char *until_tail;
    size_t until_len;
    bool until_seen;

    /* The row of the last retirement, as `end-file` has it */
    bool has_row;
    uint64_t row_order;
    uint32_t row_ip;
    CPUAlmState row_env; // the fields up to `end_reset_fields`
};

/* The Firmware Loader */

/*
 * Reads the asb2 image of -bios into the machine: the header, then the text
 * and the data. A bad file ends QEMU with the messages of `firmware_load`.
 */
static void asc2_read_firmware(Asc2MachineState *s, const char *path,
                               ram_addr_t ram_size)
{
    uint32_t header[3];
    uint32_t data_size, text_size;
    FILE *file;
    long file_size;

    file = fopen(path, "rb");
    if (!file) {
        error_report("Failed to open the compiled binary file '%s': %s",
                     path, strerror(errno));
        exit(ALM_EXIT_ERROR);
    }
    if (fread(header, sizeof(header), 1, file) != 1) {
        error_report("Failed to read the header of the compiled binary file");
        exit(ALM_EXIT_ERROR);
    }
    if (le32_to_cpu(header[0]) != ASC2_IMAGE_MAGIC) {
        error_report("The compiled binary file has an incorrect magic number");
        exit(ALM_EXIT_ERROR);
    }
    data_size = le32_to_cpu(header[1]);
    text_size = le32_to_cpu(header[2]);
    if (text_size > ASC2_ROM_SIZE) {
        error_report("The size of the text section of the compiled binary "
                     "is too big");
        exit(ALM_EXIT_ERROR);
    }
    if (data_size > ram_size - ASC2_DATA_ADDR) {
        error_report("The size of the data section of the compiled binary "
                     "is too big");
        exit(ALM_EXIT_ERROR);
    }
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0 ||
        (uint64_t)file_size < sizeof(header) + (uint64_t)text_size +
                              data_size) {
        error_report("The size of the data and text sections specified in "
                     "the file is bigger than the file itself");
        exit(ALM_EXIT_ERROR);
    }

    s->text = g_malloc(text_size);
    s->data = g_malloc(data_size);
    if (fseek(file, sizeof(header), SEEK_SET) != 0 ||
        fread(s->text, 1, text_size, file) != text_size ||
        fread(s->data, 1, data_size, file) != data_size) {
        error_report("Failed to read the sections of the compiled binary file");
        exit(ALM_EXIT_ERROR);
    }
    s->text_size = text_size;
    s->data_size = data_size;
    fclose(file);
}

/*
 * Reads the input of the console of `input=FILE`, as `asc_reftrace -i`.
 */
static void asc2_read_input(Asc2MachineState *s, const char *path)
{
    g_autoptr(GError) err = NULL;
    gchar *contents;
    gsize size;

    if (!g_file_get_contents(path, &contents, &size, &err)) {
        error_report("Failed to read the console input file '%s': %s",
                     path, err->message);
        exit(ALM_EXIT_ERROR);
    }
    s->input = (uint8_t *)contents;
    s->input_size = size;
}

/*
 * Parses a line of the event file, as `trace_parse_event_line` of
 * `asc_reftrace` does: "ORDER,SCANCODE", "ORDER,down" or "ORDER,up", a
 * comment after `#`, or nothing. False after a message for a bad line.
 */
static bool asc2_parse_event(const char *line, size_t line_num,
                             Asc2Event *event, bool *parsed)
{
    const char *cursor = line;
    char *end;
    unsigned long long order;
    unsigned long scancode = 0;

    *parsed = false;
    while (qemu_isspace(*cursor)) {
        ++cursor;
    }
    if (*cursor == '\0' || *cursor == '#') {
        return true;
    }

    errno = 0;
    order = strtoull(cursor, &end, 0);
    if (errno != 0 || end == cursor) {
        error_report("Invalid event order on line %zu", line_num);
        return false;
    }
    cursor = end;
    while (qemu_isspace(*cursor)) {
        ++cursor;
    }
    if (*cursor != ',') {
        error_report("Missing comma in the event file on line %zu", line_num);
        return false;
    }
    ++cursor;
    while (qemu_isspace(*cursor)) {
        ++cursor;
    }

    event->is_button = false;
    event->is_down = false;
    if (strncmp(cursor, "down", 4) == 0) {
        event->is_button = true;
        event->is_down = true;
        cursor += 4;
    } else if (strncmp(cursor, "up", 2) == 0) {
        event->is_button = true;
        cursor += 2;
    } else {
        errno = 0;
        scancode = strtoul(cursor, &end, 0);
        if (errno != 0 || end == cursor || scancode > UINT8_MAX) {
            error_report("Invalid scancode in the event file on line %zu",
                         line_num);
            return false;
        }
        cursor = end;
    }
    while (qemu_isspace(*cursor)) {
        ++cursor;
    }
    if (*cursor != '\0' && *cursor != '#') {
        error_report("Invalid event file contents on line %zu", line_num);
        return false;
    }

    event->order = order;
    event->scancode = scancode;
    *parsed = true;
    return true;
}

static int asc2_compare_events(const void *a, const void *b)
{
    const Asc2Event *x = a, *y = b;

    return x->order < y->order ? -1 : x->order > y->order;
}

/*
 * Reads the events of `events=FILE`, as `asc_reftrace -e`, in the order of
 * the retirements. Two events of one order are an error.
 */
static void asc2_read_events(Asc2MachineState *s, const char *path)
{
    FILE *file;
    char line[128];
    size_t line_num = 0;
    size_t cap = 0;
    Asc2Event event;
    bool parsed;

    file = fopen(path, "r");
    if (!file) {
        error_report("Failed to open the event file '%s': %s", path,
                     strerror(errno));
        exit(ALM_EXIT_ERROR);
    }
    while (fgets(line, sizeof(line), file)) {
        ++line_num;
        if (!asc2_parse_event(line, line_num, &event, &parsed)) {
            exit(ALM_EXIT_ERROR);
        }
        if (!parsed) {
            continue;
        }
        if (s->events_count == cap) {
            cap = cap ? cap * 2 : 8;
            s->events = g_renew(Asc2Event, s->events, cap);
        }
        s->events[s->events_count++] = event;
    }
    if (ferror(file)) {
        error_report("Failed to read the event file '%s'", path);
        exit(ALM_EXIT_ERROR);
    }
    fclose(file);

    qsort(s->events, s->events_count, sizeof(*s->events),
          asc2_compare_events);
    for (size_t i = 1; i < s->events_count; ++i) {
        if (s->events[i - 1].order == s->events[i].order) {
            error_report("Duplicate event order %" PRIu64
                         " in the event file", s->events[i].order);
            exit(ALM_EXIT_ERROR);
        }
    }
}

/* The Run */

/*
 * Gives the bridge the input of the console that the prompts have let
 * through, as fast as the program takes it: outside lockstep each time a
 * byte is taken, in lockstep once a turn, as `asc_reftrace` does before
 * each step.
 */
static void asc2_feed(Asc2MachineState *s)
{
    while (s->input_pos < s->input_end &&
           alm_bridge_put_input(s->bridge, s->input[s->input_pos])) {
        ++s->input_pos;
    }
}

static void asc2_console_room(void *opaque)
{
    asc2_feed(opaque);
}

/* Shifts `byte` into the console's last bytes: true when they are `text`. */
static bool asc2_tail_ends(char *tail, const char *text, size_t len,
                           uint64_t count, uint8_t byte)
{
    memmove(tail, tail + 1, len - 1);
    tail[len - 1] = byte;
    return count >= len && memcmp(tail, text, len) == 0;
}

/*
 * A byte that the program prints. The byte that completes the prompt lets
 * the next line of the input through, with its new line. The byte that
 * completes the text of `until` ends the run with 0: at the turn of this
 * step in lockstep, and outside it when the store retires at the end of
 * its block, which QEMU ends at every access to a device.
 */
static void asc2_console_out(void *opaque, uint8_t byte)
{
    Asc2MachineState *s = opaque;

    ++s->console_count;
    if (s->prompt_len &&
        asc2_tail_ends(s->prompt_tail, s->prompt, s->prompt_len,
                       s->console_count, byte)) {
        while (s->input_end < s->input_size &&
               s->input[s->input_end++] != '\n') {
        }
        if (!s->lockstep) {
            asc2_feed(s);
        }
    }
    if (s->until_len &&
        asc2_tail_ends(s->until_tail, s->until, s->until_len,
                       s->console_count, byte)) {
        s->until_seen = true;
        s->cpu->env.check_at = 1; // outside lockstep, check at this block's end
    }
}

/*
 * Takes the next event: a press or a release of the button at once, as
 * `asc_reftrace` does at the retirement. A byte of the keyboard goes to
 * `*scancode`, and the answer is true.
 */
static bool asc2_take_event(Asc2MachineState *s, uint8_t *scancode)
{
    Asc2Event *event = &s->events[s->events_pos++];

    if (event->is_button) {
        alm_bridge_set_button(s->bridge, event->is_down);
        return false;
    }
    *scancode = event->scancode;
    return true;
}

/*
 * Outside lockstep, the count of retired instructions at which the machine
 * checks next: the retirement after the next event, or the bound. An event
 * at UINT64_MAX cannot be represented as a one-based count and keeps the
 * bound.
 */
static void asc2_set_check_at(Asc2MachineState *s, CPUAlmState *env)
{
    uint64_t at = env->max_retired;

    if (s->events_pos < s->events_count) {
        uint64_t order = s->events[s->events_pos].order;

        if (order < UINT64_MAX && (!at || order < at - 1)) {
            at = order + 1;
        }
    }
    env->check_at = at;
}

/*
 * Outside lockstep, delivers every recorded event whose retirement order
 * has passed: a button change at once, a keyboard byte straight into the
 * controller, and moves `check_at` on to the next event or the bound.
 */
static void asc2_deliver_events(Asc2MachineState *s, CPUAlmState *env)
{
    uint8_t scancode;

    if (s->events_pos >= s->events_count ||
        s->events[s->events_pos].order >= env->retired) {
        return;
    }
    BQL_LOCK_GUARD();
    while (s->events_pos < s->events_count &&
           s->events[s->events_pos].order < env->retired) {
        if (asc2_take_event(s, &scancode)) {
            alm_kbdc_step(s->kbdc, true, scancode);
        }
    }
    asc2_set_check_at(s, env);
}

/*
 * Keeps the row of the instruction just retired whole, since the run may
 * end later, after a fault or an interrupt has changed the registers.
 * Outside lockstep the CPU gives every row when `end-file` is set; else
 * only those of `hlt`, `int` and the last instruction of a block that
 * `check_at` stops, which are enough for a park and for `until`.
 */
static void asc2_row(void *opaque, CPUAlmState *env, uint64_t order,
                     uint32_t ip)
{
    Asc2MachineState *s = opaque;

    s->has_row = true;
    s->row_order = order;
    s->row_ip = ip;
    memcpy(&s->row_env, env, offsetof(CPUAlmState, end_reset_fields));
}

/*
 * The row, then the trace of a lockstep run and the event of this
 * retirement; outside lockstep any recorded event due by this retirement is
 * delivered here, so a `hlt` wakes on a key due on it, and the run ends
 * here once the console has printed the text of `until`.
 */
static void asc2_retired(void *opaque, CPUAlmState *env, uint32_t ip,
                         uint32_t inst)
{
    Asc2MachineState *s = opaque;

    asc2_row(s, env, env->retired - 1, ip);
    if (s->trace.file &&
        !alm_trace_write_row(&s->trace, env->retired - 1, ip, env)) {
        alm_cpu_end(env, ALM_EXIT_ERROR);
        return;
    }
    if (env->lockstep) {
        // the event of this retirement comes at the turn that follows
        s->event_due = s->events_pos < s->events_count &&
                       s->events[s->events_pos].order == env->retired - 1;
    } else {
        asc2_deliver_events(s, env);
        if (s->until_seen) {
            alm_cpu_end(env, ALM_EXIT_PASSED);
        }
    }
}

/*
 * Outside lockstep, at the end of the block that has reached `check_at`:
 * the events of the retirements so far, a byte of the keyboard straight
 * into the controller, and the end that `until` asks for. An event comes
 * up to a block late.
 */
static void asc2_check(void *opaque, CPUAlmState *env)
{
    Asc2MachineState *s = opaque;

    asc2_deliver_events(s, env);
    if (s->until_seen) {
        BQL_LOCK_GUARD();
        alm_cpu_end(env, ALM_EXIT_PASSED);
    }
}

/*
 * The CPU has stopped for good: double-faulted, or parked by a hlt that no
 * interrupt can wake. A parked CPU passes the test with 0x600d in r0.
 */
static void asc2_stopped(void *opaque, CPUAlmState *env)
{
    Asc2MachineState *s = opaque;

    if (s->until_seen) {
        alm_cpu_end(env, ALM_EXIT_PASSED);
    } else if (env->double_fault) {
        fprintf(stderr, "The CPU stopped with a double fault at ip 0x%08x: "
                        "cr1 0x%08x, cr2 0x%08x, cr4 0x%02x, cr5 0x%08x\n",
                env->ip, env->saved_ip, env->fault_addr, env->saved_flags,
                env->cause);
        alm_cpu_end(env, ALM_EXIT_DOUBLE_FAULT);
    } else if (env->r[0] != ASC2_PASS_CODE) {
        fprintf(stderr, "The program ended at ip 0x%08x with the failure "
                        "code %u (0x%x) in r0\n",
                env->ip, env->r[0], env->r[0]);
        alm_cpu_end(env, ALM_EXIT_FAILED);
    } else if (s->until) {
        fprintf(stderr, "The program parked the CPU before the console "
                        "printed the text of until\n");
        alm_cpu_end(env, ALM_EXIT_NO_END);
    } else {
        alm_cpu_end(env, ALM_EXIT_PASSED);
    }
}

/*
 * A turn after a step of the CPU in lockstep, in the order of the loop of
 * `asc_reftrace`: the event of the step first, so a button change reaches
 * the bridge even on a park; a park then ends the run before the devices
 * step; then the devices in the order of `dev_step` of `asc.h`, the
 * interrupt that `pic_deliver_irq` delivers, and the end that `until` asks
 * for, which enters any pending interrupt before stopping so a debugger
 * sees the state after delivery. The input of the console comes last, as
 * the reference gives it before the next step.
 */
static void asc2_turn(void *opaque, CPUAlmState *env)
{
    Asc2MachineState *s = opaque;
    bool has_scancode = false;
    uint8_t scancode = 0;

    BQL_LOCK_GUARD();
    if (s->event_due) {
        s->event_due = false;
        has_scancode = asc2_take_event(s, &scancode);
    }
    if (!s->until_seen && env->halted &&
        (!(env->flags & ALM_FLAG_I) || (env->ctrl & ALM_CTRL_T))) {
        asc2_stopped(s, env);
        return;
    }
    alm_pit_step(s->pit);
    alm_kbdc_step(s->kbdc, has_scancode, scancode);
    alm_bridge_step(s->bridge);
    if (s->vector < 0 && !env->double_fault && (env->flags & ALM_FLAG_I) &&
        !(env->ctrl & ALM_CTRL_T)) {
        s->vector = alm_pic_acknowledge(s->pic);
        if (s->vector >= 0) {
            qemu_irq_raise(s->cpu_irq);
        }
    }
    if (s->until_seen ||
        (env->max_retired && env->retired >= env->max_retired)) {
        if (s->vector >= 0) {
            alm_cpu_exec_interrupt(CPU(s->cpu), CPU_INTERRUPT_HARD);
        }
        if (s->until_seen) {
            alm_cpu_end(env, ALM_EXIT_PASSED);
        }
        return;
    }
    asc2_feed(s);
}

/*
 * The vector of the interrupt that the CPU takes now: the one that the
 * last turn delivered in lockstep, the PIC's answer outside it.
 */
static int asc2_interrupt(void *opaque, CPUAlmState *env)
{
    Asc2MachineState *s = opaque;
    int vector = s->vector;

    if (!s->lockstep) {
        return alm_pic_acknowledge(s->pic);
    }
    s->vector = -1;
    qemu_irq_lower(s->cpu_irq);
    return vector;
}

/*
 * Writes what the screen shows to `screen-file`, as `asc_reftrace -f`,
 * unless the run could not start, and the row of the last retirement to
 * `end-file`, as the last row of the trace of `asc_reftrace`; a run that
 * retired nothing leaves that file empty. A file that cannot be written
 * ends the run with 2.
 */
static int asc2_end(void *opaque, CPUAlmState *env, int status)
{
    Asc2MachineState *s = opaque;
    FILE *file;
    bool failed;

    BQL_LOCK_GUARD();
    if (s->screen_file && status != ALM_EXIT_ERROR &&
        alm_screen_write_file(&s->bridge->screen, s->screen_file) < 0) {
        status = ALM_EXIT_ERROR;
    }
    if (s->end_file) {
        file = fopen(s->end_file, "w");
        if (!file) {
            error_report("Failed to open the end file '%s': %s", s->end_file,
                         strerror(errno));
            status = ALM_EXIT_ERROR;
        } else {
            if (s->has_row) {
                alm_trace_print_row(file, s->row_order, s->row_ip, &s->row_env);
            }
            failed = ferror(file);
            if (fclose(file) != 0 || failed) {
                error_report("Failed to write the end file '%s': %s", s->end_file,
                             strerror(errno));
                status = ALM_EXIT_ERROR;
            }
        }
    }
    if (s->trace.file &&
        !alm_trace_close(&s->trace, env->retired,
                         s->until != NULL && status != ALM_EXIT_ERROR)) {
        status = ALM_EXIT_ERROR;
    }
    return status;
}

static const AlmHooks asc2_hooks = {
    .retired = asc2_retired,
    .row = asc2_row,
    .turn = asc2_turn,
    .check = asc2_check,
    .stopped = asc2_stopped,
    .end = asc2_end,
    .interrupt = asc2_interrupt,
};

/* The Machine */

/*
 * INTR of the PIC. Outside lockstep it goes to the CPU as it is. In
 * lockstep the CPU takes an interrupt only at the end of a turn, as
 * `pic_deliver_irq` of `asc.h` delivers it, so the turn raises the line.
 */
static void asc2_pic_out(void *opaque, int n, int level)
{
    Asc2MachineState *s = opaque;

    if (!s->lockstep) {
        qemu_set_irq(s->cpu_irq, level);
    }
}

/* A device of the machine, at /machine/NAME for `qom-set` and `qom-get`. */
static DeviceState *asc2_new_device(Asc2MachineState *s, const char *name,
                                    const char *type)
{
    DeviceState *dev = qdev_new(type);

    object_property_add_child(OBJECT(s), name, OBJECT(dev));
    return dev;
}

static void asc2_realize_device(DeviceState *dev)
{
    sysbus_realize_and_unref(SYS_BUS_DEVICE(dev), &error_fatal);
}

static void asc2_map_port(DeviceState *dev, hwaddr port)
{
    memory_region_add_subregion(get_system_io(), port,
                                sysbus_mmio_get_region(SYS_BUS_DEVICE(dev), 0));
}

static void asc2_init(MachineState *machine)
{
    Asc2MachineState *s = ASC2_MACHINE(machine);
    MemoryRegion *sysmem = get_system_memory();
    DeviceState *pic, *pit, *kbdc, *bridge;
    DriveInfo *disk;
    AlmCPU *cpu;
    CPUAlmState *env;
    uint8_t *ram;

    if (machine->ram_size % ASC2_PAGE_SIZE != 0 ||
        machine->ram_size < ASC2_RAM_MIN || machine->ram_size > ASC2_RAM_MAX) {
        error_report("Invalid amount of RAM: -m must be a multiple of 4 KB, "
                     "from 8 KB to 8 MB");
        exit(ALM_EXIT_ERROR);
    }
    if (!machine->firmware && !qtest_enabled()) {
        error_report("Invalid command line: the machine needs a firmware "
                     "image, -bios FILE");
        exit(ALM_EXIT_ERROR);
    }
    if (s->trace_file && !s->lockstep) {
        error_report("Invalid machine option: trace requires lockstep=on");
        exit(ALM_EXIT_ERROR);
    }

    /* Memory */

    memory_region_add_subregion(sysmem, 0, machine->ram);
    memory_region_init_rom(&s->rom, NULL, "asc2.rom", ASC2_ROM_SIZE,
                           &error_fatal);
    memory_region_add_subregion(sysmem, ASC2_ROM_BASE, &s->rom);
    memory_region_init_ram(&s->high, NULL, "asc2.high", ASC2_HIGH_SIZE,
                           &error_fatal);
    memory_region_add_subregion(sysmem, ASC2_HIGH_BASE, &s->high);

    /* The CPU */

    cpu = ALM_CPU(cpu_create(machine->cpu_type));
    s->cpu = cpu;
    s->cpu_irq = qdev_get_gpio_in(DEVICE(cpu), 0);
    s->vector = -1;
    env = &cpu->env;
    env->hooks = &asc2_hooks;
    env->opaque = s;
    env->lockstep = s->lockstep;
    env->rows = s->end_file && !s->lockstep;
    env->max_retired = s->max_retired;

    /*
     * Devices: the ports in the I/O space, the bridge in memory, with the
     * console on the first serial port and the disk on the first drive
     */

    pic = asc2_new_device(s, "pic", TYPE_ALM_PIC);
    pit = asc2_new_device(s, "pit", TYPE_ALM_PIT);
    kbdc = asc2_new_device(s, "kbdc", TYPE_ALM_KBDC);
    bridge = asc2_new_device(s, "bridge", TYPE_ALM_BRIDGE);
    qdev_prop_set_bit(pit, "lockstep", s->lockstep);
    qdev_prop_set_bit(kbdc, "lockstep", s->lockstep);
    qdev_prop_set_bit(bridge, "lockstep", s->lockstep);
    qdev_prop_set_uint32(bridge, "ram-size", machine->ram_size);
    qdev_prop_set_chr(bridge, "chardev", serial_hd(0));
    disk = drive_get(IF_MTD, 0, 0);
    if (disk) {
        qdev_prop_set_drive(bridge, "drive", blk_by_legacy_dinfo(disk));
    }
    asc2_realize_device(pic);
    asc2_realize_device(pit);
    asc2_realize_device(kbdc);
    asc2_realize_device(bridge);

    asc2_map_port(pic, ALM_PIC_CMD);
    asc2_map_port(pit, ALM_PIT_DATA);
    asc2_map_port(kbdc, ALM_KBDC_DATA);
    sysbus_mmio_map(SYS_BUS_DEVICE(bridge), 0, ALM_BRIDGE_BASE);
    sysbus_connect_irq(SYS_BUS_DEVICE(pit), 0,
                       qdev_get_gpio_in(pic, ALM_PIT_IRQ));
    sysbus_connect_irq(SYS_BUS_DEVICE(kbdc), 0,
                       qdev_get_gpio_in(pic, ALM_KBDC_IRQ));
    sysbus_connect_irq(SYS_BUS_DEVICE(bridge), 0,
                       qdev_get_gpio_in(pic, ALM_BRIDGE_IRQ));
    sysbus_connect_irq(SYS_BUS_DEVICE(pic), 0,
                       qemu_allocate_irq(asc2_pic_out, s, 0));
    s->pic = ALM_PIC(pic);
    s->pit = ALM_PIT(pit);
    s->kbdc = ALM_KBDC(kbdc);
    s->bridge = ALM_BRIDGE(bridge);

    /* The run: the console that the machine hears, its input, the events */

    s->bridge->console_out = asc2_console_out;
    s->bridge->console_room = s->lockstep ? NULL : asc2_console_room;
    s->bridge->console_opaque = s;
    if (s->prompt) {
        s->prompt_len = strlen(s->prompt);
        s->prompt_tail = g_malloc0(s->prompt_len);
    }
    if (s->until) {
        s->until_len = strlen(s->until);
        s->until_tail = g_malloc0(s->until_len);
    }
    if (s->input_file) {
        asc2_read_input(s, s->input_file);
    }
    if (s->event_file) {
        asc2_read_events(s, s->event_file);
    }

    /*
     * The firmware: the reset writes it, and a dirty RAM holds 0xff in every
     * byte that the data section leaves.
     */
    if (machine->firmware) {
        asc2_read_firmware(s, machine->firmware, machine->ram_size);
    }
    if (s->dirty_ram) {
        ram = memory_region_get_ram_ptr(machine->ram);
        memset(ram, 0xff, machine->ram_size);
    }
    if (s->trace_file && !alm_trace_open(&s->trace, s->trace_file)) {
        exit(ALM_EXIT_ERROR);
    }
    s->initialized = true;
}

/*
 * A system reset loads the firmware again: the text into the ROM, the data
 * after the vector table. The rest of RAM keeps what it holds. The CPU is
 * not on the bus of the devices, so it is reset by itself, to ip 0x80800000.
 * The reset starts a new run: the input of the console and the events
 * start again, and the last row goes.
 */
static void asc2_reset(MachineState *machine, ResetType type)
{
    Asc2MachineState *s = ASC2_MACHINE(machine);
    AddressSpace *as = &address_space_memory;

    s->until_seen = false;
    s->has_row = false;

    if (s->text_size) {
        address_space_write_rom(as, ASC2_ROM_BASE, MEMTXATTRS_UNSPECIFIED,
                                s->text, s->text_size);
    }
    if (s->data_size) {
        address_space_write_rom(as, ASC2_DATA_ADDR, MEMTXATTRS_UNSPECIFIED,
                                s->data, s->data_size);
    }
    qemu_devices_reset(type);
    cpu_reset(CPU(s->cpu));

    // the bridge has dropped what it held: the input starts again
    s->vector = -1;
    s->input_pos = 0;
    s->input_end = s->prompt ? 0 : s->input_size;
    s->events_pos = 0;
    s->event_due = false;
    s->console_count = 0; // the tails match again once the console refills them
    if (!s->lockstep) {
        asc2_set_check_at(s, &s->cpu->env);
    }
    asc2_feed(s);
}

/* Properties */

static bool asc2_get_dirty_ram(Object *obj, Error **errp)
{
    return ASC2_MACHINE(obj)->dirty_ram;
}

static void asc2_set_dirty_ram(Object *obj, bool value, Error **errp)
{
    ASC2_MACHINE(obj)->dirty_ram = value;
}

static bool asc2_get_lockstep(Object *obj, Error **errp)
{
    return ASC2_MACHINE(obj)->lockstep;
}

static void asc2_set_lockstep(Object *obj, bool value, Error **errp)
{
    ASC2_MACHINE(obj)->lockstep = value;
}

static void asc2_get_max_retired(Object *obj, Visitor *v, const char *name,
                                 void *opaque, Error **errp)
{
    uint64_t value = ASC2_MACHINE(obj)->max_retired;

    visit_type_uint64(v, name, &value, errp);
}

static void asc2_set_max_retired(Object *obj, Visitor *v, const char *name,
                                 void *opaque, Error **errp)
{
    uint64_t value;

    if (visit_type_uint64(v, name, &value, errp)) {
        ASC2_MACHINE(obj)->max_retired = value;
    }
}

static char *asc2_get_until(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->until);
}

/* A text property: an empty value is none. */
static void asc2_set_text(char **field, const char *value)
{
    g_free(*field);
    *field = *value ? g_strdup(value) : NULL;
}

static void asc2_set_until(Object *obj, const char *value, Error **errp)
{
    Asc2MachineState *s = ASC2_MACHINE(obj);

    if (s->initialized) {
        error_setg(errp, "Property 'until' cannot be changed after startup");
        return;
    }
    asc2_set_text(&s->until, value);
}

static char *asc2_get_end_file(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->end_file);
}

static void asc2_set_end_file(Object *obj, const char *value, Error **errp)
{
    asc2_set_text(&ASC2_MACHINE(obj)->end_file, value);
}

static char *asc2_get_input(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->input_file);
}

static void asc2_set_input(Object *obj, const char *value, Error **errp)
{
    asc2_set_text(&ASC2_MACHINE(obj)->input_file, value);
}

static char *asc2_get_prompt(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->prompt);
}

static void asc2_set_prompt(Object *obj, const char *value, Error **errp)
{
    Asc2MachineState *s = ASC2_MACHINE(obj);

    if (s->initialized) {
        error_setg(errp, "Property 'prompt' cannot be changed after startup");
        return;
    }
    asc2_set_text(&s->prompt, value);
}

static char *asc2_get_events(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->event_file);
}

static void asc2_set_events(Object *obj, const char *value, Error **errp)
{
    asc2_set_text(&ASC2_MACHINE(obj)->event_file, value);
}

static char *asc2_get_screen_file(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->screen_file);
}

static void asc2_set_screen_file(Object *obj, const char *value,
                                 Error **errp)
{
    asc2_set_text(&ASC2_MACHINE(obj)->screen_file, value);
}

static char *asc2_get_trace(Object *obj, Error **errp)
{
    return g_strdup(ASC2_MACHINE(obj)->trace_file);
}

static void asc2_set_trace(Object *obj, const char *value, Error **errp)
{
    asc2_set_text(&ASC2_MACHINE(obj)->trace_file, value);
}

static void asc2_instance_init(Object *obj)
{
    ASC2_MACHINE(obj)->max_retired = 100000; // the default of `asc_reftrace -n`
}

static void asc2_class_init(ObjectClass *oc, const void *data)
{
    MachineClass *mc = MACHINE_CLASS(oc);

    mc->desc = "ASC2, the Almurut II SoC with RAM, a boot ROM and its devices";
    mc->init = asc2_init;
    mc->reset = asc2_reset;
    mc->max_cpus = 1;
    mc->default_cpu_type = ALM_CPU_TYPE_NAME("asc2");
    mc->default_ram_id = "asc2.ram";
    mc->default_ram_size = ASC2_RAM_SIZE;
    mc->exact_ram_size = true;       // -m in steps of 4 KB, not rounded to 8 KB
    mc->block_default_type = IF_MTD; // the disk of the bridge, -drive FILE

    object_class_property_add_bool(oc, "dirty-ram", asc2_get_dirty_ram,
                                   asc2_set_dirty_ram);
    object_class_property_set_description(oc, "dirty-ram",
        "Fill RAM outside the data section with 0xff, as asc_reftrace -r");
    object_class_property_add_bool(oc, "lockstep", asc2_get_lockstep,
                                   asc2_set_lockstep);
    object_class_property_set_description(oc, "lockstep",
        "Run one instruction per block, with a turn of the devices after it");
    object_class_property_add(oc, "max-retired", "uint64",
                              asc2_get_max_retired, asc2_set_max_retired,
                              NULL, NULL);
    object_class_property_set_description(oc, "max-retired",
        "End the run with status 4 after N retired instructions, 0 for none");
    object_class_property_add_str(oc, "until", asc2_get_until,
                                  asc2_set_until);
    object_class_property_set_description(oc, "until",
        "End the run with status 0 once the console prints TEXT");
    object_class_property_add_str(oc, "end-file", asc2_get_end_file,
                                  asc2_set_end_file);
    object_class_property_set_description(oc, "end-file",
        "Write the registers at the end of the run to FILE as a trace row");
    object_class_property_add_str(oc, "input", asc2_get_input,
                                  asc2_set_input);
    object_class_property_set_description(oc, "input",
        "Give the console the bytes of FILE, as asc_reftrace -i");
    object_class_property_add_str(oc, "prompt", asc2_get_prompt,
                                  asc2_set_prompt);
    object_class_property_set_description(oc, "prompt",
        "Give the console a line of input each time it prints TEXT, as -p");
    object_class_property_add_str(oc, "events", asc2_get_events,
                                  asc2_set_events);
    object_class_property_set_description(oc, "events",
        "Give the keyboard and the button the events of FILE, as -e");
    object_class_property_add_str(oc, "screen-file", asc2_get_screen_file,
                                  asc2_set_screen_file);
    object_class_property_set_description(oc, "screen-file",
        "Write what the screen shows at the end of the run to FILE, as -f");
    object_class_property_add_str(oc, "trace", asc2_get_trace,
                                  asc2_set_trace);
    object_class_property_set_description(oc, "trace",
        "Write the retirement trace in lockstep to PATH, as asc_reftrace does");
}

static const TypeInfo asc2_machine_types[] = {
    {
        .name = TYPE_ASC2_MACHINE,
        .parent = TYPE_MACHINE,
        .instance_size = sizeof(Asc2MachineState),
        .instance_init = asc2_instance_init,
        .class_init = asc2_class_init,
    },
};

DEFINE_TYPES(asc2_machine_types)

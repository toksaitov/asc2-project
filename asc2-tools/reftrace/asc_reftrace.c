/*
    asc_reftrace: the emulator without a screen.

    Runs a firmware image until the CPU is parked and prints a row of CPU
    state for every instruction that has retired. On request it writes the
    addresses of the last of them into a file, with the symbols of the
    program. The RAM size and the Tang disk window can be selected at run time.
*/

#include <stdbool.h>

static bool tang_disk_window;
#ifndef RP_DMA_SIZE
#define RP_DMA_SIZE (tang_disk_window ? 0x30000u : RAM_SIZE)
#endif
#define ASC_RUNTIME_RAM
#include "trace_common.h"

#ifndef PROGRAM_NAME
#define PROGRAM_NAME "asc_reftrace"
#endif

#define LAST_MAX     4096 // number of retired instructions whose addresses the tool remembers, a power of two
#define MAP_LINE_MAX 1024 // longest line of a map file, with the zero byte after it

typedef struct trace_args
{
    size_t max_retired;             // number of retired instructions after which the tool gives up
    bool is_quiet;                  // print no trace rows
    bool is_ram_dirty;              // fill the RAM that the image does not set with `TRACE_DIRTY_RAM_BYTE`
    bool is_counted;                // print the number of retired instructions at the end of the run
    const char *until_text;         // text of the console that ends the run with success
    const char *prompt_text;        // text of the console that lets the next line of the console's input through
    bool is_safe;                   // the chip has taken the safe start (`asc.h`, "Safe Start")
    bool has_window;                // count the instructions and bus requests of a call, see `-j`
    uint32_t window_start;          // address of the first instruction of the call
    uint32_t window_return;         // address that the call returns to
    const char *event_file_path;    // scancodes for the keyboard controller by retirement order
    const char *con_in_file_path;   // bytes that the console receives
    const char *con_out_file_path;  // file for the bytes that the program prints on the console
    const char *disk_file_path;     // contents of the disk
    const char *disk_out_file_path; // file for the contents of the disk at the end
    const char *bus_file_path;      // file for the requests that the CPU sends on the bus
    const char *screen_file_path;   // file for what the screen shows at the end
    const char *film_file_path;     // file for every frame that reaches the screen
    const char *last_file_path;     // file for the addresses of the last instructions that have retired
    const char *map_file_path;      // symbols of the program for those addresses, as `llvm-nm -n` prints them
    const char *in_file_path;       // firmware image to run
} trace_args_t;

/*
    A symbol of the program: a name for an address. The map of a program is
    its symbols in the order of their addresses.
*/
typedef struct trace_sym
{
    uint32_t addr;
    char *name;
} trace_sym_t;

typedef struct trace_map
{
    trace_sym_t *syms;
    size_t count;
} trace_map_t;

static int parse_args(int argc, char *argv[], trace_args_t *args)
{
    assert(args != NULL);

    args->max_retired = TRACE_DEFAULT_MAX_RETIRED;
    args->is_quiet = false;
    args->is_ram_dirty = false;
    args->is_counted = false;
    args->until_text = NULL;
    args->prompt_text = NULL;
    args->is_safe = false;
    args->has_window = false;
    args->window_start = 0;
    args->window_return = 0;
    args->event_file_path = NULL;
    args->con_in_file_path = NULL;
    args->con_out_file_path = NULL;
    args->disk_file_path = NULL;
    args->disk_out_file_path = NULL;
    args->bus_file_path = NULL;
    args->screen_file_path = NULL;
    args->film_file_path = NULL;
    args->last_file_path = NULL;
    args->map_file_path = NULL;
    args->in_file_path = NULL;

    bool selected_ram = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--board") == 0) {
            if (selected_ram || ++i >= argc || strcmp(argv[i], "tang-20k-8m") != 0) {
                return -1;
            }
            select_ram("8M");
            tang_disk_window = true;
            selected_ram = true;
        } else if (strcmp(argv[i], "--ram") == 0) {
            if (selected_ram || ++i >= argc || !select_ram(argv[i])) {
                return -1;
            }
            selected_ram = true;
        } else if (strcmp(argv[i], "-n") == 0) {
            char *endptr = NULL;
            unsigned long long parsed = 0;

            if (++i >= argc) {
                return -1;
            }

            errno = 0;
            parsed = strtoull(argv[i], &endptr, 10);
            if (errno != 0 || endptr == argv[i] || *endptr != '\0' || parsed == 0) {
                return -1;
            }

            args->max_retired = (size_t) parsed;
        } else if (strcmp(argv[i], "-q") == 0) {
            args->is_quiet = true;
        } else if (strcmp(argv[i], "-r") == 0) {
            args->is_ram_dirty = true;
        } else if (strcmp(argv[i], "-c") == 0) {
            args->is_counted = true;
        } else if (strcmp(argv[i], "-j") == 0) {
            char *endptr = NULL;
            unsigned long start = 0;
            unsigned long ret = 0;

            if (++i >= argc) {
                return -1;
            }

            // START,RETURN in C's notation, such as 0x1f4,0x2a0
            errno = 0;
            start = strtoul(argv[i], &endptr, 0);
            if (errno != 0 || endptr == argv[i] || *endptr != ',' || start > UINT32_MAX) {
                return -1;
            }

            const char *ret_text = endptr + 1;
            ret = strtoul(ret_text, &endptr, 0);
            if (errno != 0 || endptr == ret_text || *endptr != '\0' || ret > UINT32_MAX) {
                return -1;
            }

            args->has_window = true;
            args->window_start = (uint32_t) start;
            args->window_return = (uint32_t) ret;
        } else if (strcmp(argv[i], "-u") == 0) {
            if (++i >= argc || argv[i][0] == '\0') {
                return -1;
            }

            // The count tells how far the text was
            args->until_text = argv[i];
            args->is_counted = true;
        } else if (strcmp(argv[i], "-p") == 0) {
            if (++i >= argc || argv[i][0] == '\0') {
                return -1;
            }

            args->prompt_text = argv[i];
        } else if (strcmp(argv[i], "-S") == 0) {
            args->is_safe = true;
        } else if (strcmp(argv[i], "-e") == 0 || strcmp(argv[i], "-i") == 0 ||
                   strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "-d") == 0 ||
                   strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "-b") == 0 ||
                   strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "-m") == 0 ||
                   strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "-y") == 0) {
            char option = argv[i][1];

            if (++i >= argc) {
                return -1;
            }

            if (option == 'e') {
                args->event_file_path = argv[i];
            } else if (option == 'i') {
                args->con_in_file_path = argv[i];
            } else if (option == 'o') {
                args->con_out_file_path = argv[i];
            } else if (option == 'd') {
                args->disk_file_path = argv[i];
            } else if (option == 's') {
                args->disk_out_file_path = argv[i];
            } else if (option == 'f') {
                args->screen_file_path = argv[i];
            } else if (option == 'm') {
                args->film_file_path = argv[i];
            } else if (option == 'l') {
                args->last_file_path = argv[i];
            } else if (option == 'y') {
                args->map_file_path = argv[i];
            } else {
                args->bus_file_path = argv[i];
            }
        } else if (args->in_file_path == NULL) {
            args->in_file_path = argv[i];
        } else {
            return -1;
        }
    }

    return args->in_file_path != NULL ? 0 : -1;
}

/*
    Takes a byte that the console has printed into `tail`, the last `len`
    bytes that it has printed, and tells whether these are now the bytes of
    `text`. `count` is the number of bytes that the console has printed, this
    one among them.
*/
static bool tail_ends_text(uint8_t *tail, const char *text, size_t len, size_t count, uint8_t byte)
{
    assert(tail != NULL);
    assert(text != NULL);
    assert(len > 0);

    memmove(tail, tail + 1, len - 1);
    tail[len - 1] = byte;

    return count >= len && memcmp(tail, text, len) == 0;
}

static void map_free(trace_map_t *map)
{
    assert(map != NULL);

    for (size_t i = 0; i < map->count; ++i) {
        free(map->syms[i].name);
    }
    free(map->syms);

    map->syms = NULL;
    map->count = 0;
}

static int map_cmp_syms(const void *lhs, const void *rhs)
{
    const trace_sym_t *sym_lhs = (const trace_sym_t *) lhs;
    const trace_sym_t *sym_rhs = (const trace_sym_t *) rhs;

    if (sym_lhs->addr < sym_rhs->addr) {
        return -1;
    }

    if (sym_lhs->addr > sym_rhs->addr) {
        return 1;
    }

    // Symbols with one address go by name, so that every computer sorts them alike
    return strcmp(sym_lhs->name, sym_rhs->name);
}

/*
    Reads a map file: the output of `llvm-nm -n` or of `nm -n` for the linked
    program, one symbol per line with its address in hex, a letter for its
    kind, and its name:

        00001000 T _start
        00001040 t clear_bss

    A line with no address at its start is left out: it is the line of a
    symbol that the program uses and does not define. So is a symbol of the
    kind `a` or `A`, which is a number and no place in the program. The
    files of two programs can be given as one, the loader's after the
    kernel's: the symbols are sorted here.
*/
static int map_read(const char *path, trace_map_t *map)
{
    assert(path != NULL);
    assert(map != NULL);

    int status = -1;
    size_t cap = 0;
    char line[MAP_LINE_MAX];
    char name[MAP_LINE_MAX];

    FILE *file = fopen(path, "r");
    if (file == NULL) {
        perror("Failed to open the map file");
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        unsigned int addr = 0;
        char kind = '\0';

        if (sscanf(line, "%x %c %s", &addr, &kind, name) != 3) {
            continue;
        }

        if (kind == 'a' || kind == 'A') {
            continue;
        }

        if (map->count == cap) {
            size_t new_cap = cap == 0 ? 256 : cap * 2;
            trace_sym_t *new_syms = (trace_sym_t *) realloc(map->syms, new_cap * sizeof(*map->syms));

            if (new_syms == NULL) {
                perror("Not enough memory to store the symbols");
                goto end;
            }

            map->syms = new_syms;
            cap = new_cap;
        }

        char *name_copy = (char *) malloc(strlen(name) + 1);
        if (name_copy == NULL) {
            perror("Not enough memory to store the symbols");
            goto end;
        }
        strcpy(name_copy, name);

        map->syms[map->count].addr = (uint32_t) addr;
        map->syms[map->count].name = name_copy;
        ++map->count;
    }

    if (ferror(file)) {
        perror("Failed to read the map file");
        goto end;
    }

    if (map->count > 0) {
        qsort(map->syms, map->count, sizeof(*map->syms), map_cmp_syms);
    }
    status = 0;

end:
    fclose(file);

    return status;
}

/*
    Finds the symbol that an address belongs to: the last one that starts at
    the address or before it. Returns NULL for an address before the first
    symbol.
*/
static const trace_sym_t *map_find(const trace_map_t *map, uint32_t addr)
{
    assert(map != NULL);

    size_t low = 0;
    size_t high = map->count;

    // The symbols before `low` start at `addr` or before it, and those from `high` on start after it
    while (low < high) {
        size_t mid = low + (high - low) / 2;

        if (map->syms[mid].addr <= addr) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }

    return low > 0 ? &map->syms[low - 1] : NULL;
}

/*
    Writes the addresses of the last instructions that have retired, the
    oldest first and at most `LAST_MAX` of them. A line holds the number of
    the instruction, which is the first column of its row in the trace, its
    address and, where the map knows one, its symbol and the distance from
    the start of the symbol:

        1203417 00002a5c start_kernel+0x1c

    Without a path they go to stderr, as after a double fault with no `-l`.

    `last_ips` holds the address of the instruction with the number `n` at
    the index `n % LAST_MAX`, and `order` instructions have retired.
*/
static int write_last(const char *path, const uint32_t *last_ips, size_t order, const trace_map_t *map)
{
    assert(last_ips != NULL);
    assert(map != NULL);

    FILE *file = path != NULL ? fopen(path, "w") : stderr;
    if (file == NULL) {
        perror("Failed to create the file of the last instructions");
        return -1;
    }

    for (size_t n = order > LAST_MAX ? order - LAST_MAX : 0; n < order; ++n) {
        uint32_t ip = last_ips[n % LAST_MAX];
        const trace_sym_t *sym = map_find(map, ip);

        fprintf(file, "%zu %08x", n, ip);
        if (sym != NULL) {
            fprintf(file, " %s+0x%x", sym->name, ip - sym->addr);
        }
        fputc('\n', file);
    }

    // stderr has no buffer to flush, but an error of its writes sticks to it
    bool failed = ferror(file) != 0;
    if (path != NULL) {
        failed = fclose(file) != 0 || failed;
    }
    if (failed) {
        if (path != NULL) {
            perror("Failed to write the file of the last instructions");
        }
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int status = TRACE_EXIT_ERROR;
    trace_args_t args;
    trace_event_t *events = NULL;
    size_t events_count = 0;
    size_t events_pos = 0;
    uint8_t *con_in = NULL;
    size_t con_in_size = 0;
    size_t con_in_pos = 0;
    size_t con_in_end = 0;       // end of the input that the console may get now
    FILE *con_out_file = NULL;
    FILE *bus_file = NULL;
    FILE *film_file = NULL;
    uint8_t *disk = NULL;
    size_t disk_size = 0;
    size_t order = 0;            // number of instructions that have retired
    uint8_t *until_tail = NULL;  // last bytes that the console has printed, as many as the text of `-u` has
    size_t until_len = 0;
    uint8_t *prompt_tail = NULL; // the same for the text of `-p`
    size_t prompt_len = 0;
    bool until_seen = false;     // the console has printed the text of `-u`
    bool window_open = false;    // the call of `-j` has begun and not yet returned
    bool window_closed = false;  // the call of `-j` has returned
    size_t window_retired = 0;   // instructions that have retired in the call
    size_t window_bus = 0;       // requests that the CPU has sent on the bus in the call
    bool files_failed = false;   // a file of the end could not be written
    size_t con_out_count = 0;
    trace_map_t map = {
        .syms = NULL,
        .count = 0
    };
    static uint32_t last_ips[LAST_MAX]; // addresses of the last instructions that have retired, see `write_last`
    firmware_t frm = {
        .image = NULL,
        .text_sec = NULL,
        .data_sec = NULL
    };
    static device_t dev;

    if (parse_args(argc, argv, &args) != 0) {
        fprintf(
            stderr,
            "Usage:\n"
                "\t%s [--ram size | --board tang-20k-8m] [-n max_retired] [-q] [-r] [-S] [-c] [-j start,return] [-u until_text] [-e event_file] [-i console_input_file] [-p prompt_text] [-o console_output_file] [-d disk_file] [-s disk_output_file] [-b bus_log_file] [-f screen_file] [-m film_file] [-l last_file] [-y map_file] program.elf|image.bin\n",
            PROGRAM_NAME
        );
        goto end;
    }

    if (!firmware_load(args.in_file_path, &frm)) {
        goto end;
    }

    if (trace_read_events(args.event_file_path, &events, &events_count) != 0) {
        goto end;
    }

    if (args.con_in_file_path != NULL && (con_in = trace_read_file(args.con_in_file_path, &con_in_size)) == NULL) {
        goto end;
    }

    if (args.con_out_file_path != NULL && (con_out_file = fopen(args.con_out_file_path, "wb")) == NULL) {
        perror("Failed to create the console output file");
        goto end;
    }

    if (args.disk_file_path != NULL && (disk = trace_read_file(args.disk_file_path, &disk_size)) == NULL) {
        goto end;
    }

    if (args.bus_file_path != NULL) {
        if ((bus_file = fopen(args.bus_file_path, "w")) == NULL) {
            perror("Failed to create the bus log file");
            goto end;
        }
        fputs(TRACE_BUS_CSV_HEADER "\n", bus_file);
    }

    if (args.film_file_path != NULL && (film_file = fopen(args.film_file_path, "w")) == NULL) {
        perror("Failed to create the film file");
        goto end;
    }

    if (args.map_file_path != NULL && map_read(args.map_file_path, &map) != 0) {
        goto end;
    }

    if (args.until_text != NULL) {
        until_len = strlen(args.until_text);
        if ((until_tail = (uint8_t *) calloc(until_len, 1)) == NULL) {
            perror("Not enough memory to watch the console");
            goto end;
        }
    }

    if (args.prompt_text != NULL) {
        prompt_len = strlen(args.prompt_text);
        if ((prompt_tail = (uint8_t *) calloc(prompt_len, 1)) == NULL) {
            perror("Not enough memory to watch the console");
            goto end;
        }
    }

    // Without `-p` the whole input is there from the start; with it, a line at each prompt
    con_in_end = args.prompt_text != NULL ? 0 : con_in_size;

    dev_init(&dev, &frm);
    dev.cpu.safe = args.is_safe;
    rp_attach_disk(&dev, disk, disk_size);

    if (args.is_ram_dirty) {
        trace_dirty_ram(&dev, &frm);
    }

    if (!args.is_quiet) {
        puts(TRACE_CSV_HEADER);
    }

    /*
        One row is printed for every retired instruction, with the state of
        the CPU after it. An instruction that raises an exception does not
        retire; the trap record in the control registers shows up in the row
        of the first instruction of the handler. An `int` retires, and its row
        shows the trap record. A `hlt` retires once, when it
        halts the CPU. The trace ends when the CPU is parked: halted with no
        way for an interrupt to wake it.
    */
    size_t wait_steps = 0;
    uint32_t film_frames = 0;

    while (order < args.max_retired) {
        bool has_scancode = false;
        uint8_t scancode = 0x00;
        uint32_t ret_ip = dev.cpu.ip;

        // The call of `-j` begins with the first fetch of its first instruction
        if (args.has_window && !window_open && !window_closed && ret_ip == args.window_start) {
            window_open = true;
        }

        // The console gets its input as fast as the program takes it
        while (con_in_pos < con_in_end && rp_put_con_input(&dev, con_in[con_in_pos])) {
            ++con_in_pos;
        }

        cpu_step(&dev);

        size_t bus_rows = 0;
        if (bus_file != NULL) {
            trace_print_bus_rows(bus_file, &dev, &bus_rows);
        }

        if (dev.cpu.retired) {
            wait_steps = 0;
            if (!args.is_quiet) {
                trace_print_row(order, ret_ip, &dev.cpu);
            }
            last_ips[order % LAST_MAX] = ret_ip;

            if (events_pos < events_count && events[events_pos].order == order) {
                if (events[events_pos].is_button) {
                    rp_set_button(&dev, events[events_pos].is_down);
                } else {
                    has_scancode = true;
                    scancode = events[events_pos].scancode;
                }
                ++events_pos;
            }

            ++order;
        } else if (dev.cpu.halted && ++wait_steps > TRACE_MAX_WAIT_STEPS) {
            fputs("The CPU is halted and no interrupt wakes it\n", stderr);
            status = TRACE_EXIT_NO_END;
            goto end;
        }

        uint8_t con_out_byte;
        if (rp_take_con_output(&dev, &con_out_byte)) {
            if (con_out_file != NULL) {
                fputc(con_out_byte, con_out_file);
            }

            ++con_out_count;

            // The byte that completes the text of `-p` lets the next line of the input through, with its new line
            if (prompt_tail != NULL &&
                tail_ends_text(prompt_tail, args.prompt_text, prompt_len, con_out_count, con_out_byte)) {
                while (con_in_end < con_in_size && con_in[con_in_end++] != '\n') {
                }
            }

            // The byte that completes the text of `-u` ends the run after this step
            if (until_tail != NULL &&
                tail_ends_text(until_tail, args.until_text, until_len, con_out_count, con_out_byte)) {
                until_seen = true;
            }
        }

        if (!until_seen && dev.cpu.double_fault) {
            trace_report_double_fault(&dev.cpu);
            status = TRACE_EXIT_DOUBLE_FAULT;
            goto end;
        }

        if (!until_seen && cpu_is_parked(&dev.cpu)) {
            status = trace_report_parked(&dev.cpu);
            if (status == TRACE_EXIT_PASSED && until_tail != NULL) {
                fputs("The program parked the CPU before the console printed the text of -u\n", stderr);
                status = TRACE_EXIT_NO_END;
            }
            goto end;
        }

        mem_step(&dev);
        pic_step(&dev);
        pit_step(&dev);
        kbdc_step(&dev, has_scancode, scancode);
        rp_step(&dev);
        pic_deliver_irq(&dev); // pending requests are delivered at the instruction boundary

        /*
            The film: a line for every frame that has reached the screen,
            with the number of instructions finished before it, the clock of
            the RP2040 in microseconds, and the 1024 bytes of the frame in
            hex.
        */
        if (film_file != NULL && dev.rp.scr_frames != film_frames) {
            film_frames = dev.rp.scr_frames;
            fprintf(film_file, "%zu %u ", order, (unsigned) dev.rp.time_us);
            for (size_t i = 0; i < RP_SCR_SIZE; ++i) {
                fprintf(film_file, "%02x", dev.rp.scr_shown[i]);
            }
            fputc('\n', film_file);
        }

        // The CPU reads the address of the handler when it takes an interrupt
        if (bus_file != NULL) {
            trace_print_bus_rows(bus_file, &dev, &bus_rows);
        }

        /*
            The call of `-j` ends with the instruction that retires with the
            return address in `ip`, the `ret` of the call; the fetch of the
            return address is not in it.
        */
        if (window_open) {
            window_bus += dev.bus_reqs_cnt;
            if (dev.cpu.retired) {
                ++window_retired;
                if (dev.cpu.ip == args.window_return) {
                    window_open = false;
                    window_closed = true;
                }
            }
        }

        // The devices have taken the step of the last byte of `-u`, so the screen of `-f` is the
        // one after it; the byte is on it only while the screen is the console's
        if (until_seen) {
            status = TRACE_EXIT_PASSED;
            goto end;
        }
    }

    fputs("The retirement limit was reached before the program parked the CPU\n", stderr);
    status = TRACE_EXIT_NO_END;

end:
    // Every status but the error is the end of a run, and a run has a count
    if (args.is_counted && status != TRACE_EXIT_ERROR) {
        printf("retired %zu\n", order);
    }

    // A call that has not returned has no count
    if (window_closed && status != TRACE_EXIT_ERROR) {
        printf("window %zu %zu\n", window_retired, window_bus);
    }

    /*
        The files of the end are written for every run that has ended, and
        each decides on how the run ended, not on whether the file before it
        could be written: a disk that cannot be saved does not keep the
        history of a double fault from stderr. A file that fails makes the
        status the error once all are written.
    */

    // The disk is saved however the run has ended: what a failed run has left on it helps to find the reason
    if (args.disk_out_file_path != NULL && disk != NULL &&
        trace_write_file(args.disk_out_file_path, disk, disk_size) != 0) {
        files_failed = true;
    }

    if (args.screen_file_path != NULL && status != TRACE_EXIT_ERROR &&
        trace_write_screen(args.screen_file_path, &dev.rp) != 0) {
        files_failed = true;
    }

    // The last instructions tell how a run came to its end, a double fault or the limit above all
    if ((args.last_file_path != NULL || status == TRACE_EXIT_DOUBLE_FAULT) && status != TRACE_EXIT_ERROR &&
        write_last(args.last_file_path, last_ips, order, &map) != 0) {
        files_failed = true;
    }

    if (files_failed) {
        status = TRACE_EXIT_ERROR;
    }

    firmware_free(&frm);
    map_free(&map);

    if (events != NULL) {
        free(events);
    }

    if (con_in != NULL) {
        free(con_in);
    }

    if (con_out_file != NULL) {
        fclose(con_out_file);
    }

    if (bus_file != NULL) {
        fclose(bus_file);
    }

    if (film_file != NULL) {
        fclose(film_file);
    }

    if (disk != NULL) {
        free(disk);
    }

    if (until_tail != NULL) {
        free(until_tail);
    }

    if (prompt_tail != NULL) {
        free(prompt_tail);
    }

    return status;
}

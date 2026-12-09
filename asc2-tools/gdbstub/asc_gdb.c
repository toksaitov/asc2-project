/*
    asc_gdb: the emulator without a screen, with a server of GDB's remote
    serial protocol (RSP), so that GDB or LLDB can stop, step and read the
    machine.

    The machine is the one of `asc.h`, stepped as `asc_reftrace` steps it.
    The server answers the packets of the debug interface (see
    `debug-interface.md`) on a TCP port of the loopback address (`-g`) or on
    the standard input and output. It starts stopped at reset, or running with
    `-r`. The console goes to a TCP port (`-c`) in both directions, or to a
    file or the terminal.
*/

#define _POSIX_C_SOURCE 200809L

#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include "../reftrace/trace_common.h"
#include "rsp.h"

#ifndef PROGRAM_NAME
#define PROGRAM_NAME "asc_gdb"
#endif

#define GDB_MEM_MAX     ((RSP_PACKET_MAX - 32) / 2) // most bytes that one `m` reads, two hex digits each
#define GDB_BREAKS_MAX  64   // most breakpoints that a debugger may set at once
#define GDB_POLL_STEPS  1024 // steps of the machine between two looks at the sockets
#define GDB_CON_IN_MAX  4096 // bytes from the console's socket that wait for the console
#define GDB_CON_OUT_MAX 4096 // bytes of the console's output that wait to be written

// Numbers of the registers in `target.xml`; the numbers between them are holes
#define GDB_REG_FLAGS 12 // last of the core registers, which `g` and `G` carry
#define GDB_REG_CR0   16
#define GDB_REG_KSP   25
#define GDB_REG_W0    32
#define GDB_REG_X0    36

#define GDB_ERR_MEM   "E14" // an address that a debugger may not read or write (EFAULT)
#define GDB_ERR_ARG   "E16" // a packet with a wrong argument (EINVAL)

typedef struct gdb_args
{
    const char *in_file_path;      // compiled binary to run
    const char *event_file_path;   // keys and button presses to give at the counts of `.events`
    const char *con_in_file_path;  // bytes for the console's input before those of the socket
    const char *con_out_file_path; // file for the console's output when there is no `-c`
    const char *disk_file_path;    // disk image
    const char *xml_dir;           // directory of `target.xml` and its features
    size_t max_retired;            // retired instructions after which the machine stops, or 0 for no bound
    int gdb_port;                  // TCP port of the debugger, or -1 for the standard input and output
    int con_port;                  // TCP port of the console, or -1 for none
    bool is_running;               // the machine runs from reset instead of waiting for the debugger
    bool is_safe;                  // the `safe` mode of the emulator
    bool is_ram_dirty;             // RAM starts with garbage, as the chip's does
} gdb_args_t;

/*
    How a run of the machine has stopped. The first three ends are those of a
    program; the machine stays there and its registers can still be read.
*/
typedef enum stop
{
    STOP_NONE,      // the machine has not stopped
    STOP_PARK,      // the CPU is parked (`cpu_is_parked`)
    STOP_DFAULT,    // the CPU has stopped with a double fault
    STOP_BOUND,     // the bound of `-n` has been reached
    STOP_BREAK,     // the CPU has reached a breakpoint
    STOP_STEP,      // the CPU has finished a step
    STOP_INTERRUPT, // the debugger has sent 0x03
    STOP_ATTACH,    // a debugger has connected to a running machine
    STOP_GONE       // the debugger has closed its connection during a run
} stop_t;

// How a debugger's session has ended
typedef enum session
{
    SESSION_ON,     // the session goes on
    SESSION_KILL,   // `k`: the server exits
    SESSION_DETACH, // `D`: the machine runs on with no debugger
    SESSION_GONE    // the debugger has closed its connection
} session_t;

// A breakpoint of `Z0`, `Z1` or both at one address
typedef struct brk
{
    uint32_t addr;
    unsigned types; // bit N for a breakpoint of `ZN`
} break_t;

typedef struct server
{
    gdb_args_t args;
    device_t *dev;
    firmware_t *frm;
    uint8_t *disk;
    size_t disk_size;
    trace_event_t *events;
    size_t events_count;
    size_t events_pos;
    size_t order; // number of instructions that have retired since reset

    uint8_t *con_in;                   // bytes of `-i`
    size_t con_in_size;
    size_t con_in_pos;
    uint8_t con_queue[GDB_CON_IN_MAX]; // bytes from the console's socket
    size_t con_queue_pos;
    size_t con_queue_len;
    uint8_t con_out[GDB_CON_OUT_MAX];  // console's output not yet written
    size_t con_out_len;
    FILE *con_out_file;                // file of `-o`, stdout, or stderr when the debugger has stdout
    int con_listen;                    // socket that waits for a console, or -1
    int con_fd;                        // console's connection, or -1

    int gdb_listen; // socket that waits for a debugger, or -1
    rsp_conn_t gdb; // debugger's connection

    break_t breaks[GDB_BREAKS_MAX]; // breakpoints of the debugger's connection
    size_t breaks_count;
    stop_t last_stop;  // how the machine has stopped last, for `?`
    uint32_t break_ip; // `ip` of the last stop at a breakpoint
} server_t;

static const char *xml_files[] = { "target.xml", "alm-core.xml", "alm-sys.xml", "alm-dot.xml" };

/* Arguments */

static int parse_port(const char *text)
{
    char *endptr = NULL;
    errno = 0;
    unsigned long port = strtoul(text, &endptr, 10);
    if (errno != 0 || endptr == text || *endptr != '\0' || port > 65535) {
        return -1;
    }

    return (int) port;
}

static int parse_args(int argc, char *argv[], gdb_args_t *args)
{
    args->in_file_path = NULL;
    args->event_file_path = NULL;
    args->con_in_file_path = NULL;
    args->con_out_file_path = NULL;
    args->disk_file_path = NULL;
    args->xml_dir = NULL;
    args->max_retired = 0;
    args->gdb_port = -1;
    args->con_port = -1;
    args->is_running = false;
    args->is_safe = false;
    args->is_ram_dirty = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-n") == 0) {
            if (++i >= argc) {
                return -1;
            }
            char *endptr = NULL;
            errno = 0;
            unsigned long long parsed = strtoull(argv[i], &endptr, 10);
            if (errno != 0 || endptr == argv[i] || *endptr != '\0' || parsed == 0) {
                return -1;
            }
            args->max_retired = (size_t) parsed;
        } else if (strcmp(argv[i], "-g") == 0 || strcmp(argv[i], "-c") == 0) {
            if (++i >= argc) {
                return -1;
            }
            int port = parse_port(argv[i]);
            if (port < 0) {
                return -1;
            }
            if (argv[i - 1][1] == 'g') {
                args->gdb_port = port;
            } else {
                args->con_port = port;
            }
        } else if (strcmp(argv[i], "-e") == 0) {
            if (++i >= argc) {
                return -1;
            }
            args->event_file_path = argv[i];
        } else if (strcmp(argv[i], "-i") == 0) {
            if (++i >= argc) {
                return -1;
            }
            args->con_in_file_path = argv[i];
        } else if (strcmp(argv[i], "-o") == 0) {
            if (++i >= argc) {
                return -1;
            }
            args->con_out_file_path = argv[i];
        } else if (strcmp(argv[i], "-d") == 0) {
            if (++i >= argc) {
                return -1;
            }
            args->disk_file_path = argv[i];
        } else if (strcmp(argv[i], "-x") == 0) {
            if (++i >= argc) {
                return -1;
            }
            args->xml_dir = argv[i];
        } else if (strcmp(argv[i], "-r") == 0) {
            args->is_running = true;
        } else if (strcmp(argv[i], "-S") == 0) {
            args->is_safe = true;
        } else if (strcmp(argv[i], "-D") == 0) {
            args->is_ram_dirty = true;
        } else if (argv[i][0] == '-' || args->in_file_path != NULL) {
            return -1;
        } else {
            args->in_file_path = argv[i];
        }
    }

    return args->in_file_path != NULL ? 0 : -1;
}

/* Console */

static void flush_con_out(server_t *srv)
{
    if (srv->con_out_len == 0) {
        return;
    }

    if (srv->con_fd >= 0) {
        if (!write_all(srv->con_fd, srv->con_out, srv->con_out_len)) {
            close(srv->con_fd); // the client has gone; the next one is accepted by `poll_io`
            srv->con_fd = -1;
        }
    } else if (srv->con_listen < 0) {
        fwrite(srv->con_out, 1, srv->con_out_len, srv->con_out_file);
        fflush(srv->con_out_file);
    } else if (srv->con_out_len < GDB_CON_OUT_MAX) {
        return; // with `-c` the output waits for a client while it fits, and is lost after
    }

    srv->con_out_len = 0;
}

// Gives the console the next bytes of `-i`, then those of the socket, as many as its buffer takes
static void feed_con_in(server_t *srv)
{
    device_t *dev = srv->dev;

    while (srv->con_in_pos < srv->con_in_size && rp_put_con_input(dev, srv->con_in[srv->con_in_pos])) {
        ++srv->con_in_pos;
    }
    if (srv->con_in_pos < srv->con_in_size) {
        return;
    }

    while (srv->con_queue_pos < srv->con_queue_len && rp_put_con_input(dev, srv->con_queue[srv->con_queue_pos])) {
        ++srv->con_queue_pos;
    }
    if (srv->con_queue_pos == srv->con_queue_len) {
        srv->con_queue_pos = 0;
        srv->con_queue_len = 0;
    }
}

static void read_con_socket(server_t *srv)
{
    if (srv->con_queue_pos > 0) {
        memmove(srv->con_queue, srv->con_queue + srv->con_queue_pos, srv->con_queue_len - srv->con_queue_pos);
        srv->con_queue_len -= srv->con_queue_pos;
        srv->con_queue_pos = 0;
    }

    if (srv->con_queue_len >= GDB_CON_IN_MAX) {
        return; // `poll_io` waits on a full queue; this keeps the read in bounds
    }

    ssize_t n = read(srv->con_fd, srv->con_queue + srv->con_queue_len, GDB_CON_IN_MAX - srv->con_queue_len);
    if (n < 0 && errno == EINTR) {
        return;
    }
    if (n <= 0) {
        close(srv->con_fd);
        srv->con_fd = -1;
        return;
    }
    srv->con_queue_len += (size_t) n;
}

// The console's descriptor that `poll` watches: its client while the queue has room, or the listener
static int con_poll_fd(server_t *srv)
{
    if (srv->con_fd < 0) {
        return srv->con_listen;
    }

    return srv->con_queue_len - srv->con_queue_pos < GDB_CON_IN_MAX ? srv->con_fd : -1;
}

// Accepts the console's client, or reads its bytes, when `poll` has found `con_poll_fd` ready
static void serve_con(server_t *srv, const struct pollfd *pfd)
{
    if (pfd->fd < 0 || pfd->revents == 0) {
        return;
    }

    if (pfd->fd == srv->con_listen) {
        srv->con_fd = accept_on(srv->con_listen);
        flush_con_out(srv); // the output that waited for a client
    } else {
        read_con_socket(srv);
    }
}

/* Polling */

/*
    Looks at the sockets: a debugger or a console that connects, bytes from
    the console, and the 0x03 that a debugger sends to stop a run. Waits up to
    `timeout` milliseconds, -1 for ever. Returns the stop that the sockets
    ask for, or STOP_NONE.
*/
static stop_t poll_io(server_t *srv, int timeout)
{
    struct pollfd fds[2];
    int gdb_in_at = -1;
    int gdb_listen_at = -1;
    int con_at = -1;
    nfds_t count = 0;

    // Bytes that a send has read past its acknowledgement come first
    while (srv->gdb.in >= 0 && srv->gdb.rx_pos < srv->gdb.rx_len) {
        if (srv->gdb.rx[srv->gdb.rx_pos++] == 0x03) {
            return STOP_INTERRUPT;
        }
    }

    if (srv->gdb.in >= 0) {
        gdb_in_at = (int) count;
        fds[count++] = (struct pollfd) { .fd = srv->gdb.in, .events = POLLIN };
    } else if (srv->gdb_listen >= 0) {
        gdb_listen_at = (int) count;
        fds[count++] = (struct pollfd) { .fd = srv->gdb_listen, .events = POLLIN };
    }
    if (con_poll_fd(srv) >= 0) {
        con_at = (int) count;
        fds[count++] = (struct pollfd) { .fd = con_poll_fd(srv), .events = POLLIN };
    }

    if (count == 0 || poll(fds, count, timeout) <= 0) {
        return STOP_NONE;
    }

    stop_t stop = STOP_NONE;

    if (con_at >= 0) {
        serve_con(srv, &fds[con_at]);
    }

    if (gdb_listen_at >= 0 && fds[gdb_listen_at].revents != 0) {
        int fd = accept_on(srv->gdb_listen);
        if (fd >= 0) {
            srv->gdb.in = fd;
            srv->gdb.out = fd;
            srv->gdb.rx_pos = 0;
            srv->gdb.rx_len = 0;
            stop = STOP_ATTACH;
        }
    }
    if (gdb_in_at >= 0 && fds[gdb_in_at].revents != 0) {
        ssize_t n = read(srv->gdb.in, srv->gdb.rx, sizeof(srv->gdb.rx));
        if (n == 0 || (n < 0 && errno != EINTR)) {
            stop = STOP_GONE;
        }
        // Acknowledgements and anything else that a debugger sends during a run are dropped
        for (ssize_t i = 0; i < n; ++i) {
            if (srv->gdb.rx[i] == 0x03) {
                stop = STOP_INTERRUPT;
            }
        }
    }

    return stop;
}

/*
    The `fill` of the debugger's connection: waits for the debugger's next
    bytes while the machine stands, and serves the console meanwhile. A
    console that connects at a park or a breakpoint gets at once the output
    that waited for it, and its bytes wait in the queue for the next run.
    `rsp_getc` waits here for every byte, so the console is served while a
    debugger has sent part of a packet, or has yet to acknowledge a reply,
    as well as between packets. Returns false when the connection has closed.
*/
static bool fill_gdb(void *arg)
{
    server_t *srv = arg;
    rsp_conn_t *gdb = &srv->gdb;

    for (;;) {
        struct pollfd fds[2] = {
            { .fd = gdb->in, .events = POLLIN },
            { .fd = con_poll_fd(srv), .events = POLLIN } // a negative descriptor is not watched
        };
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            return rsp_read(gdb); // the debugger's bytes alone
        }

        serve_con(srv, &fds[1]);

        if (fds[0].revents != 0) {
            return rsp_read(gdb);
        }
    }
}

/* Running */

/*
    One step of the machine, in `asc_reftrace`'s order. A park or a double
    fault is seen after the console's output is taken and before the devices
    step, and ends the step there, as it ends `asc_reftrace`'s run.
*/
static stop_t step(server_t *srv)
{
    device_t *dev = srv->dev;
    bool has_scancode = false;
    uint8_t scancode = 0x00;

    feed_con_in(srv);

    cpu_step(dev);

    if (dev->cpu.retired) {
        if (srv->events_pos < srv->events_count && srv->events[srv->events_pos].order == srv->order) {
            if (srv->events[srv->events_pos].is_button) {
                rp_set_button(dev, srv->events[srv->events_pos].is_down);
            } else {
                has_scancode = true;
                scancode = srv->events[srv->events_pos].scancode;
            }
            ++srv->events_pos;
        }
        ++srv->order;
    }

    uint8_t byte;
    if (rp_take_con_output(dev, &byte)) {
        srv->con_out[srv->con_out_len++] = byte;
        if (srv->con_out_len == GDB_CON_OUT_MAX || byte == '\n') {
            flush_con_out(srv);
        }
    }

    if (dev->cpu.double_fault) {
        return STOP_DFAULT;
    }
    if (cpu_is_parked(&dev->cpu)) {
        return STOP_PARK;
    }

    mem_step(dev);
    pic_step(dev);
    pit_step(dev);
    kbdc_step(dev, has_scancode, scancode);
    rp_step(dev);
    pic_deliver_irq(dev); // pending requests are delivered at the instruction boundary

    return STOP_NONE;
}

static bool is_bound(server_t *srv)
{
    return srv->args.max_retired != 0 && srv->order >= srv->args.max_retired;
}

/*
    The end of a program, for a run that starts on a machine already stopped.
    A halted CPU that an interrupt may still wake is not an end: a kernel that
    waits for a key may wait for as long as it likes.
*/
static stop_t end_of(server_t *srv)
{
    if (srv->dev->cpu.double_fault) {
        return STOP_DFAULT;
    }
    if (cpu_is_parked(&srv->dev->cpu)) {
        return STOP_PARK;
    }
    if (is_bound(srv)) {
        return STOP_BOUND;
    }

    return STOP_NONE;
}

static bool is_break(server_t *srv, uint32_t addr)
{
    for (size_t i = 0; i < srv->breaks_count; ++i) {
        if (srv->breaks[i].addr == addr) {
            return true;
        }
    }

    return false;
}

/*
    Runs the machine until it stops, or for one step. Breakpoints count only
    while a debugger is attached. A run stops at a breakpoint before its
    instruction runs, at the address that the run starts from too, except when
    the machine stopped last at that very breakpoint: then the instruction
    runs once first, so that a `c` from a breakpoint leaves it. A step is over
    when an instruction retires or an exception has moved `ip`. The bound of
    `-n` is checked after each step, which is where `asc_reftrace` checks it.
    The sockets are looked at before the first step of every run, so that a
    console that connected while the machine stood is taken before it
    prints, and every GDB_POLL_STEPS steps after that.
*/
static stop_t run(server_t *srv, bool is_step)
{
    cpu_t *cpu = &srv->dev->cpu;
    stop_t stop = end_of(srv);
    bool is_leaving = srv->last_stop == STOP_BREAK && cpu->ip == srv->break_ip;
    size_t steps = 0;

    while (stop == STOP_NONE) {
        if (steps++ % GDB_POLL_STEPS == 0) {
            flush_con_out(srv);
            if ((stop = poll_io(srv, 0)) != STOP_NONE) {
                break;
            }
        }

        if (!is_leaving && srv->gdb.in >= 0 && !cpu->halted && is_break(srv, cpu->ip)) {
            stop = STOP_BREAK;
            srv->break_ip = cpu->ip;
            break;
        }
        is_leaving = false;

        uint32_t ip = cpu->ip;
        if ((stop = step(srv)) != STOP_NONE) {
            break;
        }

        if (is_bound(srv)) {
            stop = STOP_BOUND;
        } else if (is_step && (cpu->retired || cpu->ip != ip)) {
            stop = STOP_STEP;
        }
    }

    flush_con_out(srv);
    srv->last_stop = stop;
    return stop;
}

// Says how a run with no debugger has ended, as `asc_reftrace` does, and returns its exit status
static int report(server_t *srv, stop_t stop)
{
    switch (stop) {
        case STOP_DFAULT:
            trace_report_double_fault(&srv->dev->cpu);
            return TRACE_EXIT_DOUBLE_FAULT;
        case STOP_PARK:
            return trace_report_parked(&srv->dev->cpu);
        case STOP_BOUND:
            fputs("The retirement limit was reached before the program parked the CPU\n", stderr);
            return TRACE_EXIT_NO_END;
        default:
            return TRACE_EXIT_ERROR;
    }
}

// Puts the machine back to reset with the same program, disk and inputs; the breakpoints stay
static void reset(server_t *srv)
{
    dev_init(srv->dev, srv->frm);
    srv->dev->cpu.safe = srv->args.is_safe;
    rp_attach_disk(srv->dev, srv->disk, srv->disk_size);
    if (srv->args.is_ram_dirty) {
        trace_dirty_ram(srv->dev, srv->frm);
    }

    srv->order = 0;
    srv->events_pos = 0;
    srv->con_in_pos = 0;
    srv->con_queue_pos = 0;
    srv->con_queue_len = 0;
    srv->last_stop = STOP_NONE;
}

/* Registers */

static bool get_reg(cpu_t *cpu, unsigned reg, uint32_t *val)
{
    if (reg <= GDB_REG_FLAGS) {
        *val = cpu_get_reg(cpu, (uint8_t) reg);
    } else if (reg >= GDB_REG_CR0 && reg < GDB_REG_CR0 + CPU_CTRL_REGS) {
        *val = cpu_get_ctrl_reg(cpu, (uint8_t) (reg - GDB_REG_CR0));
    } else if (reg == GDB_REG_KSP) {
        *val = cpu->ksp;
    } else if (reg >= GDB_REG_W0 && reg < GDB_REG_W0 + CPU_DOT_ROWS) {
        *val = cpu->dot_w[reg - GDB_REG_W0];
    } else if (reg >= GDB_REG_X0 && reg < GDB_REG_X0 + CPU_DOT_ROWS) {
        *val = cpu->dot_x[reg - GDB_REG_X0];
    } else {
        return false;
    }

    return true;
}

// The value that a write of `val` leaves in a register, masked as the CPU masks it
static uint32_t stored_value(unsigned reg, uint32_t val)
{
    switch (reg) {
        case GDB_REG_FLAGS:                               return val & CPU_FLAGS_ALL;
        case GDB_REG_CR0 + CPU_CTRL_REG_CTRL:        return val & CPU_CTRL_ALL;
        case GDB_REG_CR0 + CPU_CTRL_REG_PT_ROOT:     return val & 0xfffff000;
        case GDB_REG_CR0 + CPU_CTRL_REG_SAVED_FLAGS: return val & CPU_FLAGS_ALL;
        case GDB_REG_CR0 + CPU_CTRL_REG_CAUSE:       return val & CPU_CAUSE_ALL;
        default:                                          return val;
    }
}

/*
    Writes a register as the debug interface says: `sp` is the stack pointer
    of the current mode, `ip` and `flags` take the value whole (an
    instruction cannot change I and U, a debugger can), the control
    registers are masked as `cpu_set_ctrl_reg` masks them, and `cr7` and
    `cr8` refuse writes. A register whose stored value would not change is
    not written, so a `G` that gives back what `g` read changes nothing.

    Each write has the effects of the instruction that would make it: a new
    `ip` starts a fetch there, a change of U empties the instruction cache,
    which is tagged by virtual address alone, as `iret` does, and a control
    register is written by `cpu_set_ctrl_reg`, as `mtc` writes it. The other
    registers are stored with no effect on the fetch.
*/
static bool set_reg(cpu_t *cpu, unsigned reg, uint32_t val)
{
    uint32_t old;
    if (!get_reg(cpu, reg, &old) || reg == GDB_REG_CR0 + CPU_CTRL_REG_TLB_LOAD ||
        reg == GDB_REG_CR0 + CPU_CTRL_REG_DBG_LOCK) {
        return false;
    }
    if (stored_value(reg, val) == old) {
        return true;
    }

    if (reg == CPU_REG_IP) {
        cpu->ip = val;
        cpu->next_ip = val;
        cpu->fetch_run = false;
    } else if (reg == CPU_REG_FLAGS) {
        bool is_mode_changed = ((cpu->flags ^ val) & CPU_FLAG_U) != 0;
        cpu->flags = val & CPU_FLAGS_ALL;
        if (is_mode_changed) {
            cpu->fetch_run = false;
            cpu_flush_icache(cpu);
        }
    } else if (reg < GDB_REG_FLAGS) {
        cpu_set_reg(cpu, (uint8_t) reg, val);
    } else if (reg < GDB_REG_KSP) {
        cpu_set_ctrl_reg(cpu, (uint8_t) (reg - GDB_REG_CR0), val);
    } else if (reg == GDB_REG_KSP) {
        cpu->ksp = val;
    } else if (reg < GDB_REG_X0) {
        cpu->dot_w[reg - GDB_REG_W0] = val;
    } else {
        cpu->dot_x[reg - GDB_REG_X0] = val;
    }

    return true;
}

/* Memory */

// Reads an entry of a page table as the chip does, in RAM only
static bool read_pte(device_t *dev, uint32_t table_addr, uint32_t index, uint32_t *pte)
{
    uint32_t addr = table_addr + index * 4;
    if (table_addr >= PT_ADDR_END || addr < RAM_BASE || addr + 4 > RAM_BASE + RAM_SIZE) {
        return false;
    }

    const uint8_t *bytes = dev->mem.ram + (addr - RAM_BASE);
    *pte = (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8 | (uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
    return true;
}

/*
    Turns an address of the current mode into a physical one as
    `cpu_translate` does, but changes nothing: a TLB miss walks the tables
    and loads no entry, whether the kernel or the chip fills the TLB.
    Write permission is not checked, so a debugger can write into text.
*/
static bool translate(device_t *dev, uint32_t addr, uint32_t *phys_addr)
{
    cpu_t *cpu = &dev->cpu;
    bool is_user = (cpu->flags & CPU_FLAG_U) != 0;

    if (addr >= KERN_BASE) {
        if (is_user) {
            return false;
        }
        *phys_addr = addr - KERN_BASE;
        return true;
    }

    if (!(cpu->ctrl & CPU_CTRL_P)) {
        *phys_addr = addr;
        return true;
    }

    tlb_entry_t *entry = cpu_find_tlb_entry(cpu, addr >> 12);
    if (entry != NULL) {
        if (is_user && !entry->user) {
            return false;
        }
        *phys_addr = (entry->pfn << 12) | (addr & 0xfff);
        return true;
    }

    uint32_t top_pte;
    uint32_t pte;
    if (!read_pte(dev, cpu->pt_root, addr >> 22, &top_pte) || !(top_pte & PTE_P) ||
        !read_pte(dev, top_pte & 0xfffff000, (addr >> 12) & 0x3ff, &pte) || !(pte & PTE_P)) {
        return false;
    }
    if (is_user && !(top_pte & pte & PTE_U)) {
        return false;
    }

    *phys_addr = (pte & 0xfffff000) | (addr & 0xfff);
    return true;
}

// Finds the byte of memory at a physical address: RAM, the boot ROM or the RAM of the high page, never a device
static uint8_t *mem_byte(device_t *dev, uint32_t phys_addr, bool is_write)
{
    if (phys_addr >= RAM_BASE && phys_addr - RAM_BASE < RAM_SIZE) {
        return dev->mem.ram + (phys_addr - RAM_BASE);
    }
    if (!is_write && phys_addr >= ROM_BASE && phys_addr - ROM_BASE < ROM_SIZE) {
        return dev->mem.rom + (phys_addr - ROM_BASE);
    }
    if (phys_addr >= HIGH_BASE && phys_addr - HIGH_BASE < HIGH_SIZE) {
        return dev->mem.high + (phys_addr - HIGH_BASE);
    }

    return NULL;
}

// Reads up to `len` bytes; returns how many could be read before the first that cannot
static size_t read_mem(device_t *dev, uint32_t addr, size_t len, uint8_t *out)
{
    for (size_t i = 0; i < len; ++i) {
        uint32_t phys_addr;
        uint8_t *byte;
        if (!translate(dev, addr + (uint32_t) i, &phys_addr) || (byte = mem_byte(dev, phys_addr, false)) == NULL) {
            return i;
        }
        out[i] = *byte;
    }

    return len;
}

/*
    Writes all `len` bytes, or none if one of them cannot be written. Every
    byte is translated before any is written, and the bytes are written
    through those addresses, so a write that changes a page table moves no
    later byte of the same write.
*/
static bool write_mem(device_t *dev, uint32_t addr, size_t len, const uint8_t *data)
{
    static uint8_t *bytes[RSP_PACKET_MAX];
    if (len > RSP_PACKET_MAX) {
        return false;
    }
    if (len == 0) {
        return true; // GDB's probe for `X`, which must leave the instruction cache as it is
    }

    for (size_t i = 0; i < len; ++i) {
        uint32_t phys_addr;
        if (!translate(dev, addr + (uint32_t) i, &phys_addr) || (bytes[i] = mem_byte(dev, phys_addr, true)) == NULL) {
            return false;
        }
    }
    for (size_t i = 0; i < len; ++i) {
        *bytes[i] = data[i];
    }

    // An instruction that was changed is fetched again
    dev->cpu.fetch_run = false;
    cpu_flush_icache(&dev->cpu);
    return true;
}

/* Packets */

static const char *stop_reply(stop_t stop)
{
    switch (stop) {
        case STOP_PARK:      return "T05park:1;";
        case STOP_DFAULT:    return "T05dfault:1;";
        case STOP_BOUND:     return "T05bound:1;";
        case STOP_INTERRUPT: return "T02"; // SIGINT, as for Ctrl-C at a terminal
        default:             return "T05"; // SIGTRAP
    }
}

// `qXfer:features:read:ANNEX:OFFSET,LENGTH`: a part of one of the files of the target's description
static void reply_xml(server_t *srv, const char *args, char *reply)
{
    const char *colon = strchr(args, ':');
    const char *p = colon != NULL ? colon + 1 : NULL;
    uint32_t offset;
    uint32_t len;
    if (p == NULL || !parse_hex(&p, &offset) || *p++ != ',' || !parse_hex(&p, &len) || *p != '\0') {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }

    const char *name = NULL;
    for (size_t i = 0; i < sizeof(xml_files) / sizeof(xml_files[0]); ++i) {
        if ((size_t) (colon - args) == strlen(xml_files[i]) && strncmp(args, xml_files[i], (size_t) (colon - args)) == 0) {
            name = xml_files[i];
        }
    }
    if (name == NULL) {
        strcpy(reply, "E00");
        return;
    }

    char path[4096];
    snprintf(path, sizeof(path), "%s/%s", srv->args.xml_dir, name);
    size_t size = 0;
    uint8_t *text = trace_read_file(path, &size);
    if (text == NULL) {
        strcpy(reply, "E00");
        return;
    }

    if (len > RSP_PACKET_MAX - 2) {
        len = RSP_PACKET_MAX - 2;
    }
    size_t count = offset < size ? size - offset : 0;
    if (count > len) {
        count = len;
    }
    reply[0] = offset + count < size ? 'm' : 'l';
    memcpy(reply + 1, text + (offset < size ? offset : 0), count);
    reply[1 + count] = '\0';
    free(text);
}

/*
    `Z` and `z` of types 0 and 1: a breakpoint that the server keeps. Each
    address has a mask of the types set at it, so a `z1` leaves a `Z0` at the
    same address in place.
*/
static void set_break(server_t *srv, const char *pkt, char *reply)
{
    const char *p = pkt + 3;
    uint32_t addr;
    if (pkt[2] != ',' || !parse_hex(&p, &addr)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }

    unsigned type = 1u << (pkt[1] - '0');
    size_t i = 0;
    while (i < srv->breaks_count && srv->breaks[i].addr != addr) {
        ++i;
    }

    if (pkt[0] == 'Z' && i == srv->breaks_count) {
        if (srv->breaks_count == GDB_BREAKS_MAX) {
            strcpy(reply, "E28"); // ENOSPC
            return;
        }
        srv->breaks[srv->breaks_count].addr = addr;
        srv->breaks[srv->breaks_count++].types = type;
    } else if (pkt[0] == 'Z') {
        srv->breaks[i].types |= type;
    } else if (i < srv->breaks_count) {
        srv->breaks[i].types &= ~type;
        if (srv->breaks[i].types == 0) {
            srv->breaks[i] = srv->breaks[--srv->breaks_count];
        }
    }
    strcpy(reply, "OK");
}

// `g`: the core registers; `G`: all of them written in number order
static void access_regs(cpu_t *cpu, const char *pkt, char *reply)
{
    if (pkt[0] == 'g') {
        char *out = reply;
        for (unsigned reg = 0; reg <= GDB_REG_FLAGS; ++reg) {
            uint32_t val;
            get_reg(cpu, reg, &val);
            out = put_reg(out, val);
        }
        *out = '\0';
        return;
    }

    uint32_t vals[GDB_REG_FLAGS + 1];
    if (strlen(pkt + 1) != 8 * (GDB_REG_FLAGS + 1)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }
    for (unsigned reg = 0; reg <= GDB_REG_FLAGS; ++reg) {
        if (!parse_reg(pkt + 1 + 8 * reg, &vals[reg])) {
            strcpy(reply, GDB_ERR_ARG);
            return;
        }
    }
    for (unsigned reg = 0; reg <= GDB_REG_FLAGS; ++reg) {
        set_reg(cpu, reg, vals[reg]);
    }
    strcpy(reply, "OK");
}

// `p N` and `P N=VALUE`: one register
static void access_reg(cpu_t *cpu, const char *pkt, char *reply)
{
    const char *p = pkt + 1;
    uint32_t reg;
    uint32_t val;
    if (!parse_hex(&p, &reg)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }

    if (pkt[0] == 'p') {
        if (*p != '\0' || !get_reg(cpu, reg, &val)) {
            strcpy(reply, "E00");
            return;
        }
        *put_reg(reply, val) = '\0';
        return;
    }

    if (*p != '=' || strlen(p + 1) != 8 || !parse_reg(p + 1, &val)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }
    strcpy(reply, set_reg(cpu, reg, val) ? "OK" : "E01");
}

// `m ADDR,LEN`, `M ADDR,LEN:HEX` and `X ADDR,LEN:BINARY`
static void access_mem(device_t *dev, const char *pkt, size_t pkt_len, char *reply)
{
    static uint8_t bytes[RSP_PACKET_MAX];
    const char *p = pkt + 1;
    uint32_t addr;
    uint32_t len;
    if (!parse_hex(&p, &addr) || *p++ != ',' || !parse_hex(&p, &len)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }

    if (pkt[0] == 'm') {
        if (*p != '\0') {
            strcpy(reply, GDB_ERR_ARG);
            return;
        }
        size_t count = read_mem(dev, addr, len < GDB_MEM_MAX ? len : GDB_MEM_MAX, bytes);
        if (count == 0 && len != 0) {
            strcpy(reply, GDB_ERR_MEM);
            return;
        }
        *put_bytes(reply, bytes, count) = '\0';
        return;
    }

    if (*p++ != ':' || len > sizeof(bytes)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }
    size_t data_len = pkt_len - (size_t) (p - pkt);
    if (pkt[0] == 'M' ? (data_len != 2 * (size_t) len || !parse_bytes(p, len, bytes)) : data_len != len) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }
    if (pkt[0] == 'X') {
        memcpy(bytes, p, len);
    }

    strcpy(reply, write_mem(dev, addr, len, bytes) ? "OK" : GDB_ERR_MEM);
}

// `qRcmd,HEX`: a command of GDB's `monitor`; the only one is `reset`
static void reply_rcmd(server_t *srv, const char *hex, char *reply)
{
    char cmd[64];
    size_t len = strlen(hex) / 2;
    if (strlen(hex) % 2 != 0 || len >= sizeof(cmd) || !parse_bytes(hex, len, (uint8_t *) cmd)) {
        strcpy(reply, GDB_ERR_ARG);
        return;
    }
    cmd[len] = '\0';

    if (strcmp(cmd, "reset") == 0) {
        reset(srv);
        strcpy(reply, "OK");
    } else {
        reply[0] = '\0'; // GDB says that the target does not support the command
    }
}

// A thread ID of RSP, `TID` or `pPID.TID`, ending at `end`: whether it names the machine's one thread
static bool is_our_thread(const char *id, const char *end)
{
    if (*id == 'p') {
        const char *dot = memchr(id, '.', (size_t) (end - id));
        return is_our_thread(id + 1, dot != NULL ? dot : end) && (dot == NULL || is_our_thread(dot + 1, end));
    }

    uint32_t val;
    const char *p = id;
    if (end - id == 2 && strncmp(id, "-1", 2) == 0) {
        return true; // all threads
    }
    return parse_hex(&p, &val) && p == end && val <= 1; // 0 is any thread, 1 the machine's
}

/*
    `c`, `s` and `vCont;ACTION[:THREAD]...`: runs the machine and gives the
    stop reply. An address after `c` or `s` is written to `ip` first. `vCont`
    takes the first of its actions that names the machine's one thread or no
    thread, and knows only `c` and `s`, as `vCont?` says. `C` and `S`, which
    carry a signal that the machine has no use for, get the empty reply.
*/
static session_t resume(server_t *srv, const char *pkt, char *reply)
{
    char action = pkt[0];
    const char *p = pkt + 1;

    if (strncmp(pkt, "vCont;", 6) == 0) {
        action = '\0';
        const char *next = pkt + 5;
        while (action == '\0' && *next == ';') {
            const char *start = next + 1;
            const char *end = strchr(start, ';');
            if (end == NULL) {
                end = start + strlen(start);
            }
            const char *colon = memchr(start, ':', (size_t) (end - start));
            if (colon == NULL || is_our_thread(colon + 1, end)) {
                action = *start;
                if ((action != 'c' && action != 's') || (colon != NULL ? colon : end) != start + 1) {
                    reply[0] = '\0';
                    return SESSION_ON;
                }
            }
            next = end;
        }
        if (action == '\0') {
            strcpy(reply, GDB_ERR_ARG); // no action for the machine's thread
            return SESSION_ON;
        }
    } else if (action == 'c' || action == 's') {
        uint32_t addr;
        if (*p != '\0' && (!parse_hex(&p, &addr) || !set_reg(&srv->dev->cpu, CPU_REG_IP, addr))) {
            strcpy(reply, GDB_ERR_ARG);
            return SESSION_ON;
        }
    }

    stop_t stop = run(srv, action == 's');
    if (stop == STOP_GONE) {
        return SESSION_GONE;
    }
    strcpy(reply, stop_reply(stop));
    return SESSION_ON;
}

static session_t handle(server_t *srv, const char *pkt, size_t len, char *reply)
{
    cpu_t *cpu = &srv->dev->cpu;

    reply[0] = '\0'; // the empty reply: a packet that the server does not support
    switch (pkt[0]) {
        case '?': strcpy(reply, stop_reply(srv->last_stop)); break;
        case 'g':
        case 'G': access_regs(cpu, pkt, reply); break;
        case 'p':
        case 'P': access_reg(cpu, pkt, reply); break;
        case 'm':
        case 'M':
        case 'X': access_mem(srv->dev, pkt, len, reply); break;
        case 'c':
        case 's': return resume(srv, pkt, reply);
        case 'H': strcpy(reply, "OK"); break; // the one thread is every thread
        case 'k': return SESSION_KILL;
        case 'D': strcpy(reply, "OK"); return SESSION_DETACH;
        case 'Z':
        case 'z':
            if (pkt[1] == '0' || pkt[1] == '1') {
                set_break(srv, pkt, reply);
            } // watchpoints, types 2 to 4, get the empty reply
            break;
        case 'q':
            if (strncmp(pkt, "qSupported", 10) == 0) {
                snprintf(reply, RSP_PACKET_MAX, "PacketSize=%x;qXfer:features:read+", RSP_PACKET_MAX);
            } else if (strncmp(pkt, "qXfer:features:read:", 20) == 0) {
                reply_xml(srv, pkt + 20, reply);
            } else if (strcmp(pkt, "qAttached") == 0) {
                strcpy(reply, "1");
            } else if (strncmp(pkt, "qRcmd,", 6) == 0) {
                reply_rcmd(srv, pkt + 6, reply);
            }
            break;
        case 'v':
            if (strcmp(pkt, "vCont?") == 0) {
                strcpy(reply, "vCont;c;s");
            } else if (strncmp(pkt, "vCont;", 6) == 0) {
                return resume(srv, pkt, reply);
            }
            break;
        default:
            break;
    }

    return SESSION_ON;
}

// Answers the packets of one debugger until its session ends
static session_t serve(server_t *srv)
{
    static char pkt[RSP_PACKET_MAX + 1]; // a packet and its terminator
    static char reply[2 * RSP_PACKET_MAX + 16];

    for (;;) {
        long len = rsp_recv(&srv->gdb, pkt);
        if (len < 0) {
            return SESSION_GONE;
        }

        session_t session = handle(srv, pkt, (size_t) len, reply);
        if (session == SESSION_KILL || session == SESSION_GONE) {
            return session;
        }
        if (!rsp_reply(&srv->gdb, reply)) {
            return SESSION_GONE;
        }
        if (session == SESSION_DETACH) {
            return session;
        }
    }
}

static void close_gdb(server_t *srv)
{
    if (srv->gdb.in >= 0 && srv->gdb_listen >= 0) {
        close(srv->gdb.in); // the standard input and output stay open for the console's output
    }
    srv->gdb.in = -1;
    srv->gdb.out = -1;
    srv->gdb.rx_pos = 0;
    srv->gdb.rx_len = 0;
    srv->breaks_count = 0; // breakpoints belong to the connection that set them
}

/*
    Returns the directory of the program's own file, in memory that the
    caller frees, or NULL when there is no memory. The system names the file
    with its links resolved, so the files beside it are found when the
    program is started by its bare name from the `PATH` or through a link.
    Where the system has no name for it, the directory is that of `argv[0]`.
*/
static char *program_dir(const char *argv0)
{
    char file[PATH_MAX];
    const char *path = argv0;
#ifdef __APPLE__
    char given[PATH_MAX];
    uint32_t size = sizeof(given);
    if (_NSGetExecutablePath(given, &size) == 0 && realpath(given, file) != NULL) {
        path = file;
    }
#else
    // Linux keeps the name as the target of this link
    ssize_t length = readlink("/proc/self/exe", file, sizeof(file) - 1);
    if (length > 0) {
        file[length] = '\0';
        path = file;
    }
#endif

    char *dir = malloc(strlen(path) + 2);
    if (dir == NULL) {
        return NULL;
    }
    strcpy(dir, path);

    char *slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = '\0';
    } else {
        strcpy(dir, ".");
    }

    return dir;
}

int main(int argc, char *argv[])
{
    int status = TRACE_EXIT_ERROR;
    char *xml_dir = NULL;
    firmware_t frm = {
        .image = NULL,
        .text_sec = NULL,
        .data_sec = NULL
    };
    static device_t dev;
    static server_t srv;

    srv.dev = &dev;
    srv.frm = &frm;
    srv.con_listen = -1;
    srv.con_fd = -1;
    srv.gdb_listen = -1;
    srv.gdb.in = -1;
    srv.gdb.out = -1;
    srv.gdb.fill = fill_gdb;
    srv.gdb.fill_arg = &srv;

    if (parse_args(argc, argv, &srv.args) != 0) {
        fprintf(
            stderr,
            "Usage:\n"
                "\t%s [-g port] [-c port] [-r] [-n max_retired] [-S] [-D] [-e event_file] [-i console_input_file] [-o console_output_file] [-d disk_file] [-x xml_dir] <path to the compiled binary>\n",
            PROGRAM_NAME
        );
        goto end;
    }

    // The files of the target's description are next to the program's file unless `-x` says where
    if (srv.args.xml_dir == NULL) {
        if ((xml_dir = program_dir(argv[0])) == NULL) {
            perror("Not enough memory for the path of the XML files");
            goto end;
        }
        srv.args.xml_dir = xml_dir;
    }

    signal(SIGPIPE, SIG_IGN); // a client that has gone is seen as a failed write

    if (!firmware_load(srv.args.in_file_path, &frm)) {
        goto end;
    }

    if (trace_read_events(srv.args.event_file_path, &srv.events, &srv.events_count) != 0) {
        goto end;
    }

    if (srv.args.con_in_file_path != NULL &&
        (srv.con_in = trace_read_file(srv.args.con_in_file_path, &srv.con_in_size)) == NULL) {
        goto end;
    }

    if (srv.args.disk_file_path != NULL &&
        (srv.disk = trace_read_file(srv.args.disk_file_path, &srv.disk_size)) == NULL) {
        goto end;
    }

    // With the debugger on stdout, the console takes stderr
    srv.con_out_file = srv.args.gdb_port < 0 && !srv.args.is_running ? stderr : stdout;
    if (srv.args.con_out_file_path != NULL && (srv.con_out_file = fopen(srv.args.con_out_file_path, "wb")) == NULL) {
        perror("Failed to create the console output file");
        goto end;
    }

    if (srv.args.gdb_port >= 0 && (srv.gdb_listen = listen_on(srv.args.gdb_port, "a debugger")) < 0) {
        goto end;
    }

    // The console's client is accepted by `poll_io` whenever it comes
    if (srv.args.con_port >= 0 && (srv.con_listen = listen_on(srv.args.con_port, "a console")) < 0) {
        goto end;
    }

    reset(&srv);

    if (srv.args.gdb_port < 0 && srv.args.is_running) {
        status = report(&srv, run(&srv, false));
        goto end;
    }

    if (srv.args.gdb_port < 0) {
        srv.gdb.in = STDIN_FILENO;
        srv.gdb.out = STDOUT_FILENO;
        session_t session = serve(&srv);
        status = TRACE_EXIT_PASSED;
        if (session == SESSION_DETACH) {
            close_gdb(&srv);
            status = report(&srv, run(&srv, false));
        }
        goto end;
    }

    /*
        A debugger comes and goes. Without one the machine runs, and at its
        end it waits for one, so that the registers of the end can be read.
    */
    if (!srv.args.is_running) {
        while (poll_io(&srv, -1) != STOP_ATTACH) {
        }
    }
    for (;;) {
        if (srv.gdb.in < 0) {
            stop_t stop = run(&srv, false);
            if (stop != STOP_ATTACH) {
                report(&srv, stop);
                while (poll_io(&srv, -1) != STOP_ATTACH) {
                }
            }
        }

        if (serve(&srv) == SESSION_KILL) {
            status = TRACE_EXIT_PASSED;
            goto end;
        }
        close_gdb(&srv);
    }

end:
    flush_con_out(&srv);

    if (srv.gdb.in >= 0) {
        close_gdb(&srv);
    }

    if (srv.gdb_listen >= 0) {
        close(srv.gdb_listen);
    }

    if (srv.con_fd >= 0) {
        close(srv.con_fd);
    }

    if (srv.con_listen >= 0) {
        close(srv.con_listen);
    }

    if (srv.con_out_file != NULL && srv.args.con_out_file_path != NULL) {
        fclose(srv.con_out_file);
    }

    firmware_free(&frm);

    if (srv.events != NULL) {
        free(srv.events);
    }

    if (srv.con_in != NULL) {
        free(srv.con_in);
    }

    if (srv.disk != NULL) {
        free(srv.disk);
    }

    if (xml_dir != NULL) {
        free(xml_dir);
    }

    return status;
}

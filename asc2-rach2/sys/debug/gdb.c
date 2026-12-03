/*
    The debug server's session: the packets of GDB's remote serial protocol
    on the console, and the stops of the kernel. While the kernel is stopped,
    with interrupts off, the server reads and writes the console's registers
    itself; while the kernel runs, the console's interrupt brings it Ctrl-C.
    `debug-interface.md` of `asc2-tools/gdbstub` has the contract that the
    server keeps with GDB and LLDB.
*/

#include <stddef.h>

#include "sys/cpu.h"
#include "sys/debug/gdb.h"
#include "sys/kio.h"
#include "sys/lib/kstring.h"
#include "sys/machine.h"
#include "sys/rp.h"

#define PACKET_SIZE 0x400 // bytes of a packet's data, as `qSupported` says
#define CMD_SIZE    64    // bytes of a `monitor` command, with its zero
#define TEXT_SIZE   96    // bytes of a text for the debugger to print, with its zero

#define SIGINT  2 // the stop of a Ctrl-C
#define SIGTRAP 5 // the stop of a breakpoint or a step

#define KEY_BREAK 0x03 // Ctrl-C, which a debugger sends to stop the kernel

#define ERR_ARG "E16" // a packet that the server cannot parse or do
#define ERR_MEM "E14" // memory that the server may not read or write

// What a packet leaves the session to do
#define SESSION_ON     0 // reply, and read the next packet
#define SESSION_RESUME 1 // let the kernel run on
#define SESSION_DETACH 2 // the debugger has gone: forget it and let the kernel run on

// The registers of `g` and `G`: `r0` to `lr`, `ip` and `flags` (`GDB_REG_` numbers)
#define CORE_REGS 13

// The numbers of the system registers and of the first and the last dot registers
#define REG_CR0  16
#define REG_CR8  24
#define REG_KSP  25
#define REG_DOT  32
#define REG_DOTS 38

// The four files of the target's description, from `gdb_xml.s`
extern const char gdb_target_xml[];
extern const char gdb_alm_core_xml[];
extern const char gdb_alm_sys_xml[];
extern const char gdb_alm_dot_xml[];

typedef struct xml_file
{
    const char *name;
    const char *text;
} xml_file_t;

static const xml_file_t XML_FILES[] = {
    { "target.xml", gdb_target_xml },
    { "alm-core.xml", gdb_alm_core_xml },
    { "alm-sys.xml", gdb_alm_sys_xml },
    { "alm-dot.xml", gdb_alm_dot_xml }
};

static const char HEX_DIGITS[] = "0123456789abcdef";

static bool is_attached;     // a debugger holds the console
static uint32_t last_signal; // the signal of the stop, for `?`

static char packet[PACKET_SIZE + 1];
static char reply[PACKET_SIZE + 1];
static uint8_t bytes[PACKET_SIZE / 2];
static char cmd[CMD_SIZE];
static char text[TEXT_SIZE];

/* The Console */

// The server's own way to the console's registers: the kernel's functions may hold breakpoints
static uint32_t read_con(uint32_t addr)
{
    return *(volatile uint32_t *) (KERN_BASE + addr);
}

static uint8_t get_byte(void)
{
    while (!(read_con(RP_CON_STAT_ADDR) & RP_CON_FLAG_INPUT)) {
    }

    return (uint8_t) read_con(RP_CON_DATA_ADDR);
}

static void put_byte(uint8_t byte)
{
    while (!(read_con(RP_CON_STAT_ADDR) & RP_CON_FLAG_OUTPUT)) {
    }

    *(volatile uint32_t *) (KERN_BASE + RP_CON_DATA_ADDR) = byte;
}

/* Hexadecimal Numbers */

static int32_t hex_digit(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }

    return -1;
}

// Reads a number of one to eight digits at `*text` and moves `*text` past it
static bool parse_hex(const char **text, uint32_t *value)
{
    uint32_t number = 0;
    uint32_t digits = 0;
    while (hex_digit(**text) >= 0 && digits < 8) {
        number = (number << 4) | (uint32_t) hex_digit(**text);
        ++*text;
        ++digits;
    }
    *value = number;

    return digits > 0 && hex_digit(**text) < 0;
}

// Reads `count` bytes written as two digits each
static bool parse_bytes(const char *text, uint8_t *out, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        int32_t high = hex_digit(text[2 * i]);
        int32_t low = high >= 0 ? hex_digit(text[2 * i + 1]) : -1;
        if (low < 0) {
            return false;
        }
        out[i] = (uint8_t) ((high << 4) | low);
    }

    return true;
}

static char *put_hex_bytes(char *out, const uint8_t *in, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        *out++ = HEX_DIGITS[in[i] >> 4];
        *out++ = HEX_DIGITS[in[i] & 0x0f];
    }
    *out = '\0';

    return out;
}

// A register as the protocol carries it: four bytes, the low one first
static char *put_hex_word(char *out, uint32_t word)
{
    uint8_t le[4] = { word & 0xff, (word >> 8) & 0xff, (word >> 16) & 0xff, word >> 24 };

    return put_hex_bytes(out, le, 4);
}

static bool parse_word(const char *text, uint32_t *word)
{
    uint8_t le[4];
    if (!parse_bytes(text, le, 4)) {
        return false;
    }
    *word = le[0] | (le[1] << 8) | (le[2] << 16) | ((uint32_t) le[3] << 24);

    return true;
}

static void set_reply(const char *text)
{
    uint32_t i = 0;
    while ((reply[i] = text[i]) != '\0') {
        ++i;
    }
}

// Copies `src` to `out` and returns the end of the copy
static char *append(char *out, const char *src)
{
    while (*src != '\0') {
        *out++ = *src++;
    }
    *out = '\0';

    return out;
}

static bool has_prefix(const char *text, const char *prefix)
{
    while (*prefix != '\0' && *text == *prefix) {
        ++text;
        ++prefix;
    }

    return *prefix == '\0';
}

/* Packets */

/*
    Reads the next packet, `$DATA#SUM`, into `packet`, and answers `+`, or
    `-` for one whose sum is wrong. The bytes between packets are skipped:
    the debugger's `+` for a reply, and a Ctrl-C that comes when the kernel
    has already stopped.
*/
static const char *get_packet(void)
{
    for (;;) {
        while (get_byte() != '$') {
        }

        uint32_t len = 0;
        uint8_t sum = 0;
        uint8_t byte;
        while ((byte = get_byte()) != '#') {
            if (byte == '$') {
                len = 0; // a new packet has started
                sum = 0;
            } else {
                if (len < PACKET_SIZE + 1) {
                    packet[len++] = (char) byte;
                }
                sum += byte;
            }
        }
        uint8_t check[2] = { get_byte(), get_byte() };
        uint8_t expected;
        char text[2] = { (char) check[0], (char) check[1] };

        if (len <= PACKET_SIZE && parse_bytes(text, &expected, 1) && expected == sum) {
            packet[len] = '\0';
            put_byte('+');
            return packet;
        }
        put_byte('-');
    }
}

// Sends a packet and does not wait for the debugger's `+`
static void put_packet(const char *data)
{
    uint8_t sum = 0;

    put_byte('$');
    for (const char *p = data; *p != '\0'; ++p) {
        put_byte((uint8_t) *p);
        sum += (uint8_t) *p;
    }
    put_byte('#');
    put_byte(HEX_DIGITS[sum >> 4]);
    put_byte(HEX_DIGITS[sum & 0x0f]);
}

// Sends `text` for the debugger to print, as `O` and the text in hex
static void put_text(void)
{
    reply[0] = 'O';
    put_hex_bytes(reply + 1, (const uint8_t *) text, strlen(text));
    put_packet(reply);
}

static void put_stop_reply(void)
{
    char out[4] = { 'T', HEX_DIGITS[last_signal >> 4], HEX_DIGITS[last_signal & 0x0f], '\0' };
    put_packet(out);
}

/* Registers */

/*
    The trap record holds the registers of the stopped code. A trap taken in
    kernel mode pushes its record on the stack in use, so the code's `sp`
    is where the record ends; a trap taken in user mode saves `usp`.
*/
uint32_t get_frame_reg(const isr_params_t *params, uint32_t reg)
{
    uint32_t ksp = (uint32_t) params + sizeof(isr_params_t);

    switch (reg) {
        case 8:             return params->fp;
        case GDB_REG_SP:    return (params->flags & CPU_FLAG_U) ? params->usp : ksp;
        case GDB_REG_LR:    return params->lr;
        case GDB_REG_IP:    return params->ip;
        case GDB_REG_FLAGS: return params->flags;
        default:            return reg < 8 ? (&params->r0)[reg] : 0;
    }
}

/*
    The kernel's `sp` is the place of the trap record and cannot change,
    and `flags` takes only the arithmetic flags: the mode and the interrupt
    flag are the kernel's.
*/
void set_frame_reg(isr_params_t *params, uint32_t reg, uint32_t value)
{
    switch (reg) {
        case 8:          params->fp = value; break;
        case GDB_REG_SP: if (params->flags & CPU_FLAG_U) { params->usp = value; } break;
        case GDB_REG_LR: params->lr = value; break;
        case GDB_REG_IP: params->ip = value; break;
        case GDB_REG_FLAGS:
            params->flags = (params->flags & ~0x0fu) | (value & 0x0f);
            break;
        default:
            if (reg < 8) {
                (&params->r0)[reg] = value;
            }
            break;
    }
}

// The system registers: those of the event from the record, the others as they are now
static uint32_t get_sys_reg(const isr_params_t *params, uint32_t reg)
{
    switch (reg - REG_CR0) {
        case 0:  return read_cr0();
        case 1:  return params->ip;
        case 2:  return params->fault_addr;
        case 3:  return read_cr3();
        case 4:  return params->flags;
        case 5:  return params->cause;
        case 6:  return params->usp;
        case 7:  return read_cr7();
        case 8:  return read_cr8();
        default: return (uint32_t) params + sizeof(isr_params_t); // `ksp`
    }
}

// `g` and `G`: the core registers, 13 of them
static void access_regs(isr_params_t *params, const char *pkt)
{
    if (pkt[0] == 'g') {
        char *out = reply;
        for (uint32_t reg = 0; reg < CORE_REGS; ++reg) {
            out = put_hex_word(out, get_frame_reg(params, reg));
        }
        return;
    }

    uint32_t values[CORE_REGS];
    for (uint32_t reg = 0; reg < CORE_REGS; ++reg) {
        if (!parse_word(pkt + 1 + 8 * reg, &values[reg])) {
            set_reply(ERR_ARG);
            return;
        }
    }
    for (uint32_t reg = 0; reg < CORE_REGS; ++reg) {
        set_frame_reg(params, reg, values[reg]);
    }
    set_reply("OK");
}

/*
    `p` and `P`: one register by its number. The dot registers are not
    saved by a trap, so `p` answers that they are unavailable. Only the
    core registers are written; a write to another one is ignored with
    `OK`, as kgdb does.
*/
static void access_reg(isr_params_t *params, const char *pkt)
{
    const char *p = pkt + 1;
    uint32_t reg;
    uint32_t value;
    if (!parse_hex(&p, &reg)) {
        set_reply(ERR_ARG);
        return;
    }

    if (pkt[0] == 'P') {
        if (*p != '=' || !parse_word(p + 1, &value)) {
            set_reply(ERR_ARG);
        } else {
            if (reg < CORE_REGS) {
                set_frame_reg(params, reg, value);
            }
            set_reply("OK");
        }
    } else if (*p != '\0') {
        set_reply(ERR_ARG);
    } else if (reg < CORE_REGS) {
        put_hex_word(reply, get_frame_reg(params, reg));
    } else if (reg >= REG_CR0 && reg <= REG_KSP) {
        put_hex_word(reply, get_sys_reg(params, reg));
    } else if (reg >= REG_DOT && reg <= REG_DOTS && reg != REG_DOT + 3) {
        set_reply("xxxxxxxx");
    } else {
        set_reply(ERR_ARG);
    }
}

// `m ADDR,LEN` and `M ADDR,LEN:BYTES`: memory as the stopped code sees it
static void access_mem(const char *pkt)
{
    const char *p = pkt + 1;
    uint32_t addr;
    uint32_t len;
    if (!parse_hex(&p, &addr) || *p++ != ',' || !parse_hex(&p, &len)) {
        set_reply(ERR_ARG);
        return;
    }

    if (pkt[0] == 'm') {
        if (*p != '\0') {
            set_reply(ERR_ARG);
            return;
        }
        if (len > sizeof(bytes)) {
            len = sizeof(bytes); // the debugger asks again for the rest
        }
        if (!gdb_read_mem(addr, len, bytes)) {
            set_reply(ERR_MEM);
            return;
        }
        put_hex_bytes(reply, bytes, len);
        return;
    }

    if (*p++ != ':' || len > sizeof(bytes) || strlen(p) != 2 * len || !parse_bytes(p, bytes, len)) {
        set_reply(ERR_ARG);
    } else if (!gdb_write_mem(addr, len, bytes)) {
        set_reply(ERR_MEM);
    } else {
        set_reply("OK");
    }
}

// `Z0,ADDR,KIND` and `z0,ADDR,KIND`: the other types of breakpoint get the empty reply
static void access_break(const char *pkt)
{
    const char *p = pkt + 3;
    uint32_t addr;
    if (pkt[1] != '0') {
        return;
    }
    if (pkt[2] != ',' || !parse_hex(&p, &addr) || *p != ',') {
        set_reply(ERR_ARG);
    } else if (pkt[0] == 'z') {
        clear_break(addr, BREAK_SET);
        set_reply("OK");
    } else {
        set_reply(set_break(addr, BREAK_SET) ? "OK" : ERR_MEM);
    }
}

// `qXfer:features:read:ANNEX:OFFSET,LENGTH`: a part of one of the files of the target's description
static void reply_xml(const char *args)
{
    const xml_file_t *file = NULL;
    for (uint32_t i = 0; i < sizeof(XML_FILES) / sizeof(XML_FILES[0]); ++i) {
        if (has_prefix(args, XML_FILES[i].name) && args[strlen(XML_FILES[i].name)] == ':') {
            file = &XML_FILES[i];
        }
    }
    if (file == NULL) {
        set_reply("E00");
        return;
    }

    const char *p = args + strlen(file->name) + 1;
    uint32_t offset;
    uint32_t len;
    if (!parse_hex(&p, &offset) || *p++ != ',' || !parse_hex(&p, &len) || *p != '\0') {
        set_reply(ERR_ARG);
        return;
    }

    uint32_t size = strlen(file->text);
    uint32_t count = offset < size ? size - offset : 0;
    if (len > PACKET_SIZE - 1) {
        len = PACKET_SIZE - 1;
    }
    if (count > len) {
        count = len;
    }
    reply[0] = offset + count < size ? 'm' : 'l';
    for (uint32_t i = 0; i < count; ++i) {
        reply[1 + i] = file->text[offset + i]; // the files hold no byte that needs an escape
    }
    reply[1 + count] = '\0';
}

/*
    `qRcmd,HEX`, GDB's `monitor` and LLDB's `process plugin packet monitor`.
    `exec NAME` stops the kernel at the first instruction of the next
    program that it starts from the file NAME.
*/
static void reply_monitor(const char *hex)
{
    uint32_t len = strlen(hex) / 2;
    if (len >= CMD_SIZE || !parse_bytes(hex, (uint8_t *) cmd, len)) {
        set_reply(ERR_ARG);
        return;
    }
    cmd[len] = '\0';

    if (!has_prefix(cmd, "exec") || (cmd[4] != '\0' && cmd[4] != ' ')) {
        return; // the debugger says that it does not know the command
    }

    const char *name = cmd + 4;
    while (*name == ' ') {
        ++name;
    }
    if (*name == '\0' || strlen(name) >= EXEC_NAME_SIZE) {
        append(text, "Usage: monitor exec NAME\n");
    } else {
        append(exec_name, name);
        char *out = append(text, "The next program ");
        out = append(out, name);
        append(out, " stops at its entry\n");
    }
    put_text();
    set_reply("OK");
}

/* The Session */

/*
    `c [ADDR]`, `s [ADDR]` and `vCont;c` or `vCont;s`, with any thread: the
    kernel has one. A step that is done in the trap record stops at once.
*/
static uint32_t resume(isr_params_t *params, const char *pkt)
{
    char action = pkt[0];
    const char *p = pkt + 1;
    uint32_t addr;

    if (action == 'v') {
        action = pkt[6];
        if ((action != 'c' && action != 's') || (pkt[7] != '\0' && pkt[7] != ':' && pkt[7] != ';')) {
            return SESSION_ON; // the empty reply: a signal or an action that the server does not know
        }
    } else if (*p != '\0') {
        if (!parse_hex(&p, &addr) || *p != '\0') {
            set_reply(ERR_ARG);
            return SESSION_ON;
        }
        params->ip = addr;
    }

    if (action == 'c') {
        return SESSION_RESUME;
    }
    switch (start_step(params)) {
        case 0:
            return SESSION_RESUME;
        case 1:
            last_signal = SIGTRAP;
            reply[0] = 'T';
            reply[1] = HEX_DIGITS[SIGTRAP >> 4];
            reply[2] = HEX_DIGITS[SIGTRAP & 0x0f];
            reply[3] = '\0';
            return SESSION_ON;
        default:
            set_reply(ERR_ARG);
            return SESSION_ON;
    }
}

// Answers one packet in `reply`; the empty reply says that the server does not know it
static uint32_t handle(isr_params_t *params, const char *pkt)
{
    reply[0] = '\0';

    switch (pkt[0]) {
        case '?':
            reply[0] = 'T';
            reply[1] = HEX_DIGITS[last_signal >> 4];
            reply[2] = HEX_DIGITS[last_signal & 0x0f];
            reply[3] = '\0';
            break;
        case 'g':
        case 'G':
            access_regs(params, pkt);
            break;
        case 'p':
        case 'P':
            access_reg(params, pkt);
            break;
        case 'm':
        case 'M':
            access_mem(pkt);
            break;
        case 'Z':
        case 'z':
            access_break(pkt);
            break;
        case 'c':
        case 's':
            return resume(params, pkt);
        case 'H':
            set_reply("OK"); // the one thread is every thread
            break;
        case 'D':
            set_reply("OK");
            return SESSION_DETACH;
        case 'k':
            k_halt(HALT_FAILED);
            break;
        case 'q':
            if (has_prefix(pkt, "qSupported")) {
                set_reply("PacketSize=400;qXfer:features:read+");
            } else if (has_prefix(pkt, "qXfer:features:read:")) {
                reply_xml(pkt + 20);
            } else if (has_prefix(pkt, "qAttached")) {
                set_reply("1");
            } else if (has_prefix(pkt, "qRcmd,")) {
                reply_monitor(pkt + 6);
            }
            break;
        case 'v':
            if (has_prefix(pkt, "vCont?")) {
                set_reply("vCont;c;s");
            } else if (has_prefix(pkt, "vCont;")) {
                return resume(params, pkt);
            }
            break;
        default:
            break;
    }

    return SESSION_ON;
}

/*
    The kernel stops here, at a breakpoint, after a step, and at Ctrl-C,
    and runs on when the debugger says so. The first stop, before a debugger
    has connected, waits for its first packet and sends no reply.
*/
static void stop(isr_params_t *params, uint32_t signal)
{
    lift_breaks();
    end_step(params);
    last_signal = signal;
    if (is_attached) {
        put_stop_reply();
    }

    for (;;) {
        const char *pkt = get_packet();
        is_attached = true;

        uint32_t action = handle(params, pkt);
        if (action == SESSION_RESUME) {
            break;
        }
        put_packet(reply);
        if (action == SESSION_DETACH) {
            // The debugger's `+` for the `OK` comes now, before the console is the kernel's again
            uint8_t byte;
            while ((byte = get_byte()) != '+') {
                if (byte == '-') {
                    put_packet(reply);
                }
            }
            clear_breaks();
            is_attached = false;
            return;
        }
    }

    enable_rp_irq(RP_IRQ_FLAG_CON);
    plant_breaks();
}

/*
    Exception 0, an invalid instruction: the server's own `gdb_break`, a
    breakpoint, or a fault of the code that the kernel handles as without
    the server.
*/
static void gdb_trap(isr_params_t *params)
{
    uint32_t kinds = 0;

    if (params->ip == (uint32_t) gdb_break) {
        params->ip += 4;
    } else {
        kinds = take_break(params->ip, BREAK_EXEC | BREAK_STEP);
        if (kinds == 0) {
            fail_isr(params);
            return;
        }
    }

    // The program's name and entry, for the debugger's `add-symbol-file`
    if (kinds & BREAK_EXEC) {
        char *out = append(text, "Program ");
        out = append(out, exec_name);
        out = append(out, " stops at its entry, 0x");
        for (int32_t shift = 28; shift >= 0; shift -= 4) {
            *out++ = HEX_DIGITS[(params->ip >> shift) & 0x0f];
        }
        append(out, "\n");
        exec_name[0] = '\0';
        put_text();
    }

    stop(params, SIGTRAP);
}

/* The Kernel's Calls */

void init_gdb(void)
{
    register_isr_handler(CPU_EXCPT_INVALID_INSTR, gdb_trap);

    k_puts("Waiting for a debugger on the console\n");
    gdb_break();
}

bool gdb_is_attached(void)
{
    return is_attached;
}

void gdb_putc(char ch)
{
    uint8_t byte = (uint8_t) ch;
    char out[4] = { 'O', HEX_DIGITS[byte >> 4], HEX_DIGITS[byte & 0x0f], '\0' };

    put_packet(out);
}

/*
    While the kernel runs, the debugger sends only Ctrl-C, and `+` for the
    packets of the kernel's output. The bytes are all taken, so that the
    console's interrupt, a level, ends.
*/
void gdb_console_irq(isr_params_t *params)
{
    bool is_break = false;

    while (read_con(RP_CON_STAT_ADDR) & RP_CON_FLAG_INPUT) {
        if (get_byte() == KEY_BREAK) {
            is_break = true;
        }
    }

    if (is_break) {
        stop(params, SIGINT);
    }
}

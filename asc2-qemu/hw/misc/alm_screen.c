/*
 * The screen of the bridge of the Almurut II SoC: its registers, the ways to
 * draw of `asc.h`, the console's terminal, the window of the host and the
 * screen file.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/bswap.h"
#include "qemu/error-report.h"
#include "system/address-spaces.h"
#include "system/memory.h"
#include "ui/console.h"
#include "ui/surface.h"
#include "hw/misc/alm_screen.h"

#define ALM_SCREEN_FLAG_BUSY   0x01
#define ALM_SCREEN_CMD_SHOW    1
#define ALM_SCREEN_CMD_CLEAR   2
#define ALM_SCREEN_CMD_CONSOLE 3

/* Ways to draw */
#define ALM_SCREEN_DARK  0 // the pixels go dark,
#define ALM_SCREEN_LIGHT 1 // they light up,
#define ALM_SCREEN_FLIP  2 // each becomes its opposite,
#define ALM_SCREEN_COPY  3 // or (a picture only) they become the picture's

#define ALM_SCREEN_ROW_SIZE (ALM_SCREEN_WIDTH / 8) // bytes of a row of pixels
#define ALM_SCREEN_COLS     21     // characters in a row of text
#define ALM_SCREEN_ROWS     8      // rows of text
#define ALM_CHAR_WIDTH      6      // five pixels of a character and an empty one
#define ALM_CHAR_HEIGHT     8      // seven rows of a character and an empty one
#define ALM_POINT_MIN       (-512) // the points of a line lie from here
#define ALM_POINT_MAX       511    // to here
#define ALM_PAGE_SIZE       0x1000

/* The window of the host: a pixel of the screen is a square of SCALE */
#define ALM_SCREEN_SCALE 4
#define ALM_SCREEN_LIT   0xffffffff
#define ALM_SCREEN_UNLIT 0xff000000

/* The characters: five columns each, the top pixel of a column in bit 0 */
#define ALM_FONT_FIRST 0x20 // any other character is drawn as '?'
#define ALM_FONT_LAST  0x7e

#define ALM_FONT_COUNT (ALM_FONT_LAST - ALM_FONT_FIRST + 1)

static const uint8_t alm_font[ALM_FONT_COUNT][ALM_CHAR_WIDTH - 1] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, // space !
    {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7f, 0x14, 0x7f, 0x14}, // " #
    {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62}, // $ %
    {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00}, // & '
    {0x00, 0x1c, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1c, 0x00}, // ( )
    {0x14, 0x08, 0x3e, 0x08, 0x14}, {0x08, 0x08, 0x3e, 0x08, 0x08}, // * +
    {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, // , -
    {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02}, // . /
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00}, // 0 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31}, // 2 3
    {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, // 4 5
    {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, // 6 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1e}, // 8 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00}, // : ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14}, // < =
    {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06}, // > ?
    {0x32, 0x49, 0x79, 0x41, 0x3e}, {0x7e, 0x11, 0x11, 0x11, 0x7e}, // @ A
    {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22}, // B C
    {0x7f, 0x41, 0x41, 0x22, 0x1c}, {0x7f, 0x49, 0x49, 0x49, 0x41}, // D E
    {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a}, // F G
    {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00}, // H I
    {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, // J K
    {0x7f, 0x40, 0x40, 0x40, 0x40}, {0x7f, 0x02, 0x0c, 0x02, 0x7f}, // L M
    {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e}, // N O
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, // P Q
    {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, // R S
    {0x01, 0x01, 0x7f, 0x01, 0x01}, {0x3f, 0x40, 0x40, 0x40, 0x3f}, // T U
    {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, // V W
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, // X Y
    {0x61, 0x51, 0x49, 0x45, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x00}, // Z [
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x7f, 0x00}, // \ ]
    {0x04, 0x02, 0x01, 0x02, 0x04}, {0x40, 0x40, 0x40, 0x40, 0x40}, // ^ _
    {0x00, 0x01, 0x02, 0x04, 0x00}, {0x20, 0x54, 0x54, 0x54, 0x78}, // ` a
    {0x7f, 0x48, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x20}, // b c
    {0x38, 0x44, 0x44, 0x48, 0x7f}, {0x38, 0x54, 0x54, 0x54, 0x18}, // d e
    {0x08, 0x7e, 0x09, 0x01, 0x02}, {0x0c, 0x52, 0x52, 0x52, 0x3e}, // f g
    {0x7f, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7d, 0x40, 0x00}, // h i
    {0x20, 0x40, 0x44, 0x3d, 0x00}, {0x7f, 0x10, 0x28, 0x44, 0x00}, // j k
    {0x00, 0x41, 0x7f, 0x40, 0x00}, {0x7c, 0x04, 0x18, 0x04, 0x78}, // l m
    {0x7c, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38}, // n o
    {0x7c, 0x14, 0x14, 0x14, 0x08}, {0x08, 0x14, 0x14, 0x18, 0x7c}, // p q
    {0x7c, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x20}, // r s
    {0x04, 0x3f, 0x44, 0x40, 0x20}, {0x3c, 0x40, 0x40, 0x20, 0x7c}, // t u
    {0x1c, 0x20, 0x40, 0x20, 0x1c}, {0x3c, 0x40, 0x30, 0x40, 0x3c}, // v w
    {0x44, 0x28, 0x10, 0x28, 0x44}, {0x0c, 0x50, 0x50, 0x50, 0x3c}, // x y
    {0x44, 0x64, 0x54, 0x4c, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00}, // z {
    {0x00, 0x00, 0x7f, 0x00, 0x00}, {0x00, 0x41, 0x36, 0x08, 0x00}, // | }
    {0x08, 0x04, 0x08, 0x10, 0x08},                                 // ~
};

/* Drawing, as `rp_draw_...` of `asc.h` */

/*
 * Draws a character into the frame memory: the character in bits 7:0 of
 * `value`, its column of text in bits 15:8 and its row in bits 23:16. A
 * place outside the screen draws nothing.
 */
static void alm_screen_draw_char(uint8_t *scr, uint32_t value)
{
    uint32_t code = value & 0xff;
    uint32_t col = (value >> 8) & 0xff;
    uint32_t row = (value >> 16) & 0xff;
    uint32_t i, j;

    if (col >= ALM_SCREEN_COLS || row >= ALM_SCREEN_ROWS) {
        return;
    }
    if (code < ALM_FONT_FIRST || code > ALM_FONT_LAST) {
        code = '?';
    }

    for (i = 0; i < ALM_CHAR_WIDTH; ++i) {
        uint32_t bits = i < ALM_CHAR_WIDTH - 1 ?
                        alm_font[code - ALM_FONT_FIRST][i] : 0;
        uint32_t x = col * ALM_CHAR_WIDTH + i;

        for (j = 0; j < ALM_CHAR_HEIGHT; ++j) {
            uint8_t *byte = scr + (row * ALM_CHAR_HEIGHT + j) *
                            ALM_SCREEN_ROW_SIZE + x / 8;
            uint8_t mask = 1 << (x % 8);

            if ((bits >> j) & 1) {
                *byte |= mask;
            } else {
                *byte &= ~mask;
            }
        }
    }
}

/* Changes one pixel of the frame memory in one of the ways to draw. */
static void alm_screen_draw_pixel(uint8_t *scr, uint32_t x, uint32_t y,
                                  uint32_t mode)
{
    uint8_t *byte = scr + y * ALM_SCREEN_ROW_SIZE + x / 8;
    uint8_t mask = 1 << (x % 8);

    if (mode == ALM_SCREEN_DARK) {
        *byte &= ~mask;
    } else if (mode == ALM_SCREEN_LIGHT) {
        *byte |= mask;
    } else {
        *byte ^= mask;
    }
}

/*
 * Draws a rectangle: its left column in bits 6:0 of `value`, its top row in
 * bits 12:7, its width less 1 in bits 20:13, its height less 1 in bits
 * 26:21, and the way to draw in bits 28:27. "Copy" draws nothing.
 */
static void alm_screen_draw_rect(uint8_t *scr, uint32_t value)
{
    uint32_t left = value & 0x7f;
    uint32_t top = (value >> 7) & 0x3f;
    uint32_t width = ((value >> 13) & 0xff) + 1;
    uint32_t height = ((value >> 21) & 0x3f) + 1;
    uint32_t mode = (value >> 27) & 0x3;
    uint32_t x, y;

    if (mode == ALM_SCREEN_COPY) {
        return;
    }
    for (y = top; y < top + height && y < ALM_SCREEN_HEIGHT; ++y) {
        for (x = left; x < left + width && x < ALM_SCREEN_WIDTH; ++x) {
            alm_screen_draw_pixel(scr, x, y, mode);
        }
    }
}

/*
 * Draws a lit line from the point `from` to the point `to`, both ends
 * included, by Bresenham's algorithm; x is in bits 15:0 of a point and y in
 * bits 31:16, both signed. A line with an end outside ALM_POINT_MIN to
 * ALM_POINT_MAX draws nothing. Pixels outside the screen are left out.
 */
static void alm_screen_draw_line(uint8_t *scr, uint32_t from, uint32_t to)
{
    int32_t x0 = (int16_t)(from & 0xffff);
    int32_t y0 = (int16_t)(from >> 16);
    int32_t x1 = (int16_t)(to & 0xffff);
    int32_t y1 = (int16_t)(to >> 16);
    int32_t dx, dy, step_x, step_y, error, twice;

    if (x0 < ALM_POINT_MIN || x0 > ALM_POINT_MAX ||
        y0 < ALM_POINT_MIN || y0 > ALM_POINT_MAX ||
        x1 < ALM_POINT_MIN || x1 > ALM_POINT_MAX ||
        y1 < ALM_POINT_MIN || y1 > ALM_POINT_MAX) {
        return;
    }

    dx = x1 > x0 ? x1 - x0 : x0 - x1;
    dy = y1 > y0 ? y0 - y1 : y1 - y0;
    step_x = x1 > x0 ? 1 : -1;
    step_y = y1 > y0 ? 1 : -1;
    error = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < ALM_SCREEN_WIDTH &&
            y0 >= 0 && y0 < ALM_SCREEN_HEIGHT) {
            alm_screen_draw_pixel(scr, x0, y0, ALM_SCREEN_LIGHT);
        }
        if (x0 == x1 && y0 == y1) {
            return;
        }
        twice = 2 * error;
        if (twice >= dy) {
            error += dy;
            x0 += step_x;
        }
        if (twice <= dx) {
            error += dx;
            y0 += step_y;
        }
    }
}

/*
 * Reads the first `len` bytes of the picture at the physical address `src`
 * of RAM. Past the end of its first page the picture goes on at `next`, or
 * in the page after when `next` is 0.
 */
static void alm_screen_read_picture(uint32_t src, uint32_t next, uint8_t *buf,
                                    uint32_t len)
{
    uint32_t first = ALM_PAGE_SIZE - src % ALM_PAGE_SIZE;

    if (next == 0 || len <= first) {
        first = len;
    }
    address_space_read(&address_space_memory, src, MEMTXATTRS_UNSPECIFIED,
                       buf, first);
    if (first < len) {
        address_space_read(&address_space_memory, next,
                           MEMTXATTRS_UNSPECIFIED, buf + first, len - first);
    }
}

/*
 * Draws the picture at `src` that goes on at `next`: a word with its width
 * in bits 15:0 and its height in bits 31:16, then its rows from the top,
 * each in as many words as its width needs, the leftmost pixel in bit 0.
 * The column of its left edge is in bits 7:0 of `value` and the row of its
 * top in bits 15:8, both signed; the way to draw is in bits 17:16. A
 * picture not whole in RAM, at an address that is not a multiple of 4,
 * empty or larger than the screen draws nothing.
 */
static void alm_screen_draw_picture(AlmScreen *s, uint32_t src, uint32_t next,
                                    uint32_t value)
{
    uint8_t pic[4 + ALM_SCREEN_SIZE];
    int32_t left = (int8_t)(value & 0xff);
    int32_t top = (int8_t)((value >> 8) & 0xff);
    uint32_t mode = (value >> 16) & 0x3;
    uint32_t width, height, row_size, i, j;

    if (src % 4 != 0 || (uint64_t)src + 4 > s->ram_size) {
        return;
    }
    if (next != 0 && (next % ALM_PAGE_SIZE != 0 ||
                      (uint64_t)next + ALM_PAGE_SIZE > s->ram_size)) {
        return;
    }
    alm_screen_read_picture(src, next, pic, 4);
    width = lduw_le_p(pic);
    height = lduw_le_p(pic + 2);
    row_size = (width + 31) / 32 * 4;
    if (width == 0 || width > ALM_SCREEN_WIDTH ||
        height == 0 || height > ALM_SCREEN_HEIGHT ||
        (next == 0 &&
         (uint64_t)src + 4 + (uint64_t)row_size * height > s->ram_size)) {
        return;
    }
    alm_screen_read_picture(src, next, pic, 4 + row_size * height);

    for (j = 0; j < height; ++j) {
        int32_t y = top + (int32_t)j;

        if (y < 0 || y >= ALM_SCREEN_HEIGHT) {
            continue;
        }
        for (i = 0; i < width; ++i) {
            int32_t x = left + (int32_t)i;
            bool lit = (pic[4 + j * row_size + i / 8] >> (i % 8)) & 1;

            if (x < 0 || x >= ALM_SCREEN_WIDTH) {
                continue;
            }
            if (mode == ALM_SCREEN_COPY) {
                alm_screen_draw_pixel(s->scr, x, y, lit ? ALM_SCREEN_LIGHT :
                                                          ALM_SCREEN_DARK);
            } else if (lit) {
                alm_screen_draw_pixel(s->scr, x, y, mode);
            }
        }
    }
}

/* The Console */

/* Draws or wipes out the console's cursor. */
static void alm_screen_draw_cursor(AlmScreen *s, bool shown)
{
    if (s->con_col < ALM_SCREEN_COLS) {
        alm_screen_draw_char(s->scr, s->con_row << 16 | s->con_col << 8 |
                                     (shown ? '_' : ' '));
    }
}

/* Starts the next row; the rows move up when the last one is full. */
static void alm_screen_start_console_row(AlmScreen *s)
{
    uint32_t row_size = ALM_CHAR_HEIGHT * ALM_SCREEN_ROW_SIZE;

    s->con_col = 0;
    if (++s->con_row == ALM_SCREEN_ROWS) {
        memmove(s->scr, s->scr + row_size, ALM_SCREEN_SIZE - row_size);
        memset(s->scr + ALM_SCREEN_SIZE - row_size, 0, row_size);
        s->con_row = ALM_SCREEN_ROWS - 1;
    }
}

/*
 * Draws a byte as a terminal does: a new line, a return to the start of
 * the row, a step back, and the characters of the font. A full row goes
 * on in the next one. An escape sequence (the escape byte, '[' and bytes
 * up to a letter) is left out, and so is any other byte.
 */
void alm_screen_put_console_byte(AlmScreen *s, uint8_t byte)
{
    if (!s->console) {
        return;
    }
    alm_screen_draw_cursor(s, false);

    if (s->con_esc == 1) {
        s->con_esc = byte == '[' ? 2 : 0;
    } else if (s->con_esc == 2) {
        if (byte >= 0x40 && byte <= 0x7e) {
            s->con_esc = 0;
        }
    } else if (byte == 0x1b) {
        s->con_esc = 1;
    } else if (byte == '\n') {
        alm_screen_start_console_row(s);
    } else if (byte == '\r') {
        s->con_col = 0;
    } else if (byte == '\b' || byte == 0x7f) {
        if (s->con_col > 0) {
            --s->con_col;
        }
    } else if (byte >= ALM_FONT_FIRST && byte <= ALM_FONT_LAST) {
        if (s->con_col == ALM_SCREEN_COLS) {
            alm_screen_start_console_row(s);
        }
        alm_screen_draw_char(s->scr, s->con_row << 16 | s->con_col << 8 |
                                     byte);
        ++s->con_col;
    }

    alm_screen_draw_cursor(s, true);
    s->dirty = true;
}

/* Takes the screen from the console for a program: the frame starts dark. */
static void alm_screen_leave_console(AlmScreen *s)
{
    if (s->console) {
        s->console = false;
        memset(s->scr, 0, ALM_SCREEN_SIZE);
    }
}

/* Gives the screen back to the console, cleared, as only a kernel does. */
static void alm_screen_enter_console(AlmScreen *s)
{
    s->console = true;
    memset(s->scr, 0, ALM_SCREEN_SIZE);
    s->con_row = 0;
    s->con_col = 0;
    s->con_esc = 0;
    alm_screen_draw_cursor(s, true);
    s->dirty = true;
}

/* The Frames */

/* A frame starts on its way to the screen. */
static void alm_screen_send(AlmScreen *s)
{
    memcpy(s->sent, s->scr, ALM_SCREEN_SIZE);
    s->stat = ALM_SCREEN_FLAG_BUSY;
    if (s->lockstep) {
        s->steps = ALM_SCREEN_STEPS;
    } else {
        timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                            ALM_SCREEN_SEND_NS);
    }
}

/* The frame on its way reaches the screen. */
static void alm_screen_arrive(void *opaque)
{
    AlmScreen *s = opaque;

    memcpy(s->shown, s->sent, ALM_SCREEN_SIZE);
    ++s->frames;
    s->stat = 0;
    s->redraw = true;
}

void alm_screen_sync(AlmScreen *s)
{
    if (s->console && s->dirty) {
        memcpy(s->shown, s->scr, ALM_SCREEN_SIZE);
        s->dirty = false;
        s->redraw = true;
    }
}

void alm_screen_step(AlmScreen *s)
{
    if ((s->stat & ALM_SCREEN_FLAG_BUSY) && --s->steps == 0) {
        alm_screen_arrive(s);
    }
    alm_screen_sync(s);
}

/* The Registers, as `rp_access_reg` of `asc.h` has them */

bool alm_screen_owns(hwaddr addr)
{
    return (addr >= ALM_SCREEN_STAT && addr <= ALM_SCREEN_LINE) ||
           (addr >= ALM_SCREEN_BASE &&
            addr < ALM_SCREEN_BASE + ALM_SCREEN_SIZE);
}

/* The command register: "show" is ignored while a frame is on its way. */
static void alm_screen_command(AlmScreen *s, uint32_t cmd, bool user)
{
    if (cmd == ALM_SCREEN_CMD_CLEAR) {
        alm_screen_leave_console(s);
        memset(s->scr, 0, ALM_SCREEN_SIZE);
    } else if (cmd == ALM_SCREEN_CMD_SHOW) {
        alm_screen_leave_console(s);
        if (!(s->stat & ALM_SCREEN_FLAG_BUSY)) {
            alm_screen_send(s);
        }
    } else if (cmd == ALM_SCREEN_CMD_CONSOLE && !user) {
        alm_screen_enter_console(s);
    }
}

/*
 * A user program draws one of the pictures that its kernel has named; one
 * that the kernel has not named, with both of its addresses, draws nothing.
 */
static void alm_screen_blit(AlmScreen *s, uint32_t value, bool user)
{
    uint32_t *pic = s->pic[(value >> 18) & (ALM_SCREEN_PICS - 1)];

    alm_screen_leave_console(s);
    if (!user) {
        alm_screen_draw_picture(s, s->src, 0, value);
    } else if (pic[0] != 0 && pic[1] != 0) {
        alm_screen_draw_picture(s, pic[0], pic[1], value);
    }
}

bool alm_screen_access(AlmScreen *s, hwaddr addr, bool write, bool user,
                       uint32_t *data)
{
    uint32_t pic, *reg;

    if (addr >= ALM_SCREEN_BASE && addr < ALM_SCREEN_BASE + ALM_SCREEN_SIZE) {
        if (write) {
            alm_screen_leave_console(s);
            stl_le_p(s->scr + (addr - ALM_SCREEN_BASE), *data);
        } else {
            *data = ldl_le_p(s->scr + (addr - ALM_SCREEN_BASE));
        }
        return true;
    }
    if (addr >= ALM_SCREEN_PIC && addr < ALM_SCREEN_PIC + ALM_SCREEN_PICS * 8) {
        pic = addr - ALM_SCREEN_PIC;
        reg = &s->pic[pic / 8][pic / 4 % 2];
        if (write) {
            *reg = *data;
        } else {
            *data = *reg;
        }
        return true;
    }

    switch (addr) {
    case ALM_SCREEN_STAT:
        if (write) {
            return false;
        }
        *data = s->stat;
        return true;
    case ALM_SCREEN_CMD:
        if (write) {
            alm_screen_command(s, *data, user);
        } else {
            *data = s->stat & ALM_SCREEN_FLAG_BUSY ? ALM_SCREEN_CMD_SHOW : 0;
        }
        return true;
    case ALM_SCREEN_FRAMES:
        if (write) {
            return false;
        }
        *data = s->frames;
        return true;
    case ALM_SCREEN_SRC:
        if (write) {
            s->src = *data;
        } else {
            *data = s->src;
        }
        return true;
    }

    // the rest are written only
    if (!write) {
        return false;
    }
    switch (addr) {
    case ALM_SCREEN_CHAR:
        alm_screen_leave_console(s);
        alm_screen_draw_char(s->scr, *data);
        return true;
    case ALM_SCREEN_RECT:
        alm_screen_leave_console(s);
        alm_screen_draw_rect(s->scr, *data);
        return true;
    case ALM_SCREEN_BLIT:
        alm_screen_blit(s, *data, user);
        return true;
    case ALM_SCREEN_MOVE:
        s->point = *data;
        return true;
    case ALM_SCREEN_LINE:
        alm_screen_leave_console(s);
        alm_screen_draw_line(s->scr, s->point, *data);
        s->point = *data;
        return true;
    default:
        return false;
    }
}

/* The Window of the Host */

static void alm_screen_invalidate(void *opaque)
{
    AlmScreen *s = opaque;

    s->redraw = true;
}

/* Draws what the screen shows, a lit pixel white and a dark one black. */
static bool alm_screen_update(void *opaque)
{
    AlmScreen *s = opaque;
    DisplaySurface *surface = qemu_console_surface(s->con);
    int x, y;

    if (!s->redraw || !surface || surface_bits_per_pixel(surface) != 32) {
        return true;
    }
    for (y = 0; y < ALM_SCREEN_HEIGHT * ALM_SCREEN_SCALE; ++y) {
        uint32_t *row = (uint32_t *)((uint8_t *)surface_data(surface) +
                                     y * surface_stride(surface));
        const uint8_t *pixels = s->shown + y / ALM_SCREEN_SCALE *
                                           ALM_SCREEN_ROW_SIZE;

        for (x = 0; x < ALM_SCREEN_WIDTH * ALM_SCREEN_SCALE; ++x) {
            int i = x / ALM_SCREEN_SCALE;

            row[x] = (pixels[i / 8] >> (i % 8)) & 1 ? ALM_SCREEN_LIT :
                                                      ALM_SCREEN_UNLIT;
        }
    }
    qemu_console_update_full(s->con);
    s->redraw = false;
    return true;
}

static const GraphicHwOps alm_screen_ops = {
    .invalidate = alm_screen_invalidate,
    .gfx_update = alm_screen_update,
};

/* The Screen File */

int alm_screen_write_file(AlmScreen *s, const char *path)
{
    FILE *file = fopen(path, "w");
    int x, y;

    if (!file) {
        error_report("Failed to create the screen file '%s': %s", path,
                     strerror(errno));
        return -1;
    }
    fprintf(file, "frames %u\n", s->frames);
    for (y = 0; y < ALM_SCREEN_HEIGHT; ++y) {
        for (x = 0; x < ALM_SCREEN_WIDTH; ++x) {
            uint8_t byte = s->shown[y * ALM_SCREEN_ROW_SIZE + x / 8];
            bool on = (byte >> (x % 8)) & 1;

            fputc(on ? '#' : '.', file);
        }
        fputc('\n', file);
    }
    if (fclose(file) != 0) {
        error_report("Failed to write the screen file '%s': %s", path,
                     strerror(errno));
        return -1;
    }
    return 0;
}

/* Setup */

void alm_screen_init(AlmScreen *s, DeviceState *dev)
{
    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, alm_screen_arrive, s);
    s->con = qemu_graphic_console_create(dev, 0, &alm_screen_ops, s);
    qemu_console_resize(s->con, ALM_SCREEN_WIDTH * ALM_SCREEN_SCALE,
                        ALM_SCREEN_HEIGHT * ALM_SCREEN_SCALE);
}

void alm_screen_reset(AlmScreen *s)
{
    memset(s->scr, 0, ALM_SCREEN_SIZE);
    memset(s->sent, 0, ALM_SCREEN_SIZE);
    memset(s->shown, 0, ALM_SCREEN_SIZE);
    s->point = 0;
    s->src = 0;
    memset(s->pic, 0, sizeof(s->pic));
    s->console = true;
    s->dirty = false;
    s->con_row = 0;
    s->con_col = 0;
    s->con_esc = 0;
    s->stat = 0;
    s->frames = 0;
    s->steps = 0;
    timer_del(s->timer);
    s->redraw = true;
}

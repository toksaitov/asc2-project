/*
    The transport of GDB's remote serial protocol (RSP) for `asc_gdb`: a TCP
    socket of the loopback address or a pair of pipes, the frame of a packet
    with its escapes and checksum, and the hex digits that carry numbers.
*/

#ifndef RSP_H
#define RSP_H

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "transport.h"

#define RSP_PACKET_MAX 0x1000 // longest packet that is taken or sent, without its frame

// A debugger's connection: a socket, or the standard input and output
typedef struct rsp_conn
{
    endpoint_t in;                     // descriptor that the debugger's bytes come from, or -1 when none is attached
    endpoint_t out;
    uint8_t rx[RSP_PACKET_MAX]; // bytes from the debugger not yet taken
    size_t rx_pos;
    size_t rx_len;
    bool (*fill)(void *arg);    // waits for the debugger's next bytes and puts them in `rx`; false when the connection has closed
    void *fill_arg;
} rsp_conn_t;

/* Sockets */

/*
    Opens a socket that waits on a port of the loopback address and says the
    port on stderr. Port 0 takes a free one, which a test reads from the line.
*/
static endpoint_t listen_on(int port, const char *what)
{
    endpoint_t fd = (endpoint_t) socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("Failed to create a socket");
        return -1;
    }

    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *) &on, sizeof(on));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t) port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr); // macOS hides INADDR_LOOPBACK under _POSIX_C_SOURCE

    socklen_t addr_len = sizeof(addr);
    if (bind(fd, (struct sockaddr *) &addr, sizeof(addr)) != 0 || listen(fd, 1) != 0 ||
        getsockname(fd, (struct sockaddr *) &addr, &addr_len) != 0) {
        perror("Failed to listen on the port");
        endpoint_close(fd);
        return -1;
    }

    fprintf(stderr, "Waiting for %s on port %u\n", what, (unsigned) ntohs(addr.sin_port));
    return fd;
}

/*
    Takes the client that waits on a socket of `listen_on`. Small writes go
    out at once: a reply follows its `+`, and would otherwise wait for the
    client's delayed acknowledgement of that byte, some 40 ms a packet.
*/
static endpoint_t accept_on(endpoint_t listen_fd)
{
    endpoint_t fd = (endpoint_t) accept(listen_fd, NULL, NULL);
    if (fd >= 0) {
        int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *) &on, sizeof(on));
    }
    return fd;
}

static bool write_all(endpoint_t fd, const void *data, size_t len)
{
    const uint8_t *bytes = data;
    while (len > 0) {
        ssize_t n = endpoint_write(fd, bytes, len);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        bytes += n;
        len -= (size_t) n;
    }

    return true;
}

/* Hex Digits */

static int hex_val(int c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }

    return -1;
}

// Reads a hex number at `*text`; returns false if there is no digit or it is too long
static bool parse_hex(const char **text, uint32_t *val)
{
    const char *p = *text;
    uint64_t parsed = 0;
    while (hex_val(*p) >= 0) {
        parsed = parsed << 4 | (uint64_t) hex_val(*p++);
        if (parsed > 0xffffffff) {
            return false;
        }
    }
    if (p == *text) {
        return false;
    }

    *val = (uint32_t) parsed;
    *text = p;
    return true;
}

// Reads `len` bytes given as pairs of hex digits
static bool parse_bytes(const char *text, size_t len, uint8_t *out)
{
    for (size_t i = 0; i < len; ++i) {
        int high = hex_val(text[2 * i]);
        int low = high < 0 ? -1 : hex_val(text[2 * i + 1]);
        if (low < 0) {
            return false;
        }
        out[i] = (uint8_t) (high << 4 | low);
    }

    return true;
}

static char *put_bytes(char *out, const uint8_t *bytes, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        out += sprintf(out, "%02x", bytes[i]);
    }

    return out;
}

// A register is four bytes in target byte order, little-endian
static char *put_reg(char *out, uint32_t val)
{
    uint8_t bytes[4] = { (uint8_t) val, (uint8_t) (val >> 8), (uint8_t) (val >> 16), (uint8_t) (val >> 24) };
    return put_bytes(out, bytes, 4);
}

static bool parse_reg(const char *text, uint32_t *val)
{
    uint8_t bytes[4];
    if (!parse_bytes(text, 4, bytes)) {
        return false;
    }

    *val = (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8 | (uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
    return true;
}

/* Packets */

// Reads the debugger's next bytes into the empty `rx`, waiting for them; false when the connection has closed
static bool rsp_read(rsp_conn_t *conn)
{
    for (;;) {
        ssize_t n = endpoint_read(conn->in, conn->rx, sizeof(conn->rx));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        conn->rx_pos = 0;
        conn->rx_len = (size_t) n;
        return true;
    }
}

/*
    Takes the next byte from the debugger; -1 when the connection has closed.
    Once every byte read has been taken, it waits with the connection's
    `fill`, which the server gives: the server serves its other sockets
    there, in the middle of a packet and before an acknowledgement as well
    as between packets.
*/
static int rsp_getc(rsp_conn_t *conn)
{
    while (conn->rx_pos == conn->rx_len) {
        if (!conn->fill(conn->fill_arg)) {
            return -1;
        }
    }

    return conn->rx[conn->rx_pos++];
}

/*
    Sends a packet, `$data#cs` with the bytes # $ } * escaped by 0x7d, and
    waits for its acknowledgement: `+`, or `-` for a send again.
*/
static bool rsp_send(rsp_conn_t *conn, const char *data, size_t len)
{
    static char frame[2 * RSP_PACKET_MAX + 4];
    size_t pos = 0;
    uint8_t sum = 0;

    frame[pos++] = '$';
    for (size_t i = 0; i < len && pos < sizeof(frame) - 4; ++i) {
        char c = data[i];
        if (c == '#' || c == '$' || c == '}' || c == '*') {
            frame[pos++] = '}';
            sum += '}';
            c ^= 0x20;
        }
        frame[pos++] = c;
        sum += (uint8_t) c;
    }
    pos += (size_t) sprintf(frame + pos, "#%02x", sum);

    for (;;) {
        if (!write_all(conn->out, frame, pos)) {
            return false;
        }

        int c = rsp_getc(conn);
        if (c == '-') {
            continue;
        }
        if (c < 0) {
            return false;
        }
        if (c != '+') {
            --conn->rx_pos; // the start of the next packet
        }
        return true;
    }
}

static bool rsp_reply(rsp_conn_t *conn, const char *text)
{
    return rsp_send(conn, text, strlen(text));
}

/*
    Takes the next packet into `out`, which holds RSP_PACKET_MAX bytes and the
    0 after them, with its escapes undone, and acknowledges it. Returns its
    length, or -1 when the connection has closed.
*/
static long rsp_recv(rsp_conn_t *conn, char *out)
{
    for (;;) {
        int c;
        while ((c = rsp_getc(conn)) != '$') { // acknowledgements and 0x03 of a stopped machine are dropped
            if (c < 0) {
                return -1;
            }
        }

        size_t len = 0;
        uint8_t sum = 0;
        bool is_long = false;
        while ((c = rsp_getc(conn)) != '#') {
            if (c < 0) {
                return -1;
            }
            sum += (uint8_t) c;
            if (c == '}') {
                if ((c = rsp_getc(conn)) < 0) {
                    return -1;
                }
                sum += (uint8_t) c;
                c ^= 0x20;
            }
            if (len < RSP_PACKET_MAX) {
                out[len++] = (char) c;
            } else {
                is_long = true;
            }
        }
        out[len] = '\0';

        int high = rsp_getc(conn);
        int low = rsp_getc(conn);
        if (high < 0 || low < 0) {
            return -1;
        }

        bool is_good = !is_long && hex_val(high) >= 0 && hex_val(low) >= 0 && (hex_val(high) << 4 | hex_val(low)) == sum;
        if (!write_all(conn->out, is_good ? "+" : "-", 1)) {
            return -1;
        }
        if (is_good) {
            return (long) len;
        }
    }
}

#endif

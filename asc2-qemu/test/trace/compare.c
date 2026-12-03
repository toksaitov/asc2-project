/*
 * Runs `asc_reftrace` and `qemu-system-alm` on the same program, each
 * writing its retirement trace into a pipe, and compares the two streams as
 * they come without writing a trace to disk. Keeps only the first
 * difference and checks headers, a nonzero count of rows, the optional
 * `retired N` trailer, the end condition, and both exit statuses.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define STREAM_BUF_SIZE 65536
#define LINE_BUF_SIZE   1024

#define EXPECTED_HEADER \
    "order,ip,inst,r0,r1,r2,r3,r4,r5,r6,r7,fp,ksp,usp,lr,next_ip,flags," \
    "cr0,cr1,cr2,cr3,cr4,cr5,halted"

enum end_kind
{
    END_PARK = 0,
    END_DFAULT = 1,
    END_UNTIL = 2,
};

typedef struct stream
{
    int fd;
    char buf[STREAM_BUF_SIZE];
    size_t pos;
    size_t len;
    bool eof;
    int err;
} stream_t;

static volatile sig_atomic_t timed_out = 0;
static volatile sig_atomic_t interrupted = 0;

static void on_alarm(int sig)
{
    (void) sig;
    timed_out = 1;
}

static void on_term(int sig)
{
    (void) sig;
    interrupted = 1;
}

/* Buffered Pipe Reader */

static void stream_init(stream_t *s, int fd)
{
    s->fd = fd;
    s->pos = 0;
    s->len = 0;
    s->eof = false;
    s->err = 0;
}

static bool stream_fill(stream_t *s)
{
    if (s->pos < s->len) {
        return true;
    }
    s->pos = 0;
    s->len = 0;
    if (s->eof || s->err != 0) {
        return false;
    }

    for (;;) {
        ssize_t n = read(s->fd, s->buf, sizeof(s->buf));
        if (n > 0) {
            s->len = (size_t) n;
            return true;
        }
        if (n == 0) {
            s->eof = true;
            return false;
        }
        if (errno == EINTR) {
            if (timed_out || interrupted) {
                s->err = EINTR;
                return false;
            }
            continue;
        }
        s->err = errno;
        return false;
    }
}

/*
 * Reads one line ending in '\n' into `out` (NUL-terminated, without '\n').
 * Returns:
 *   1  a complete line was read (`*out_len` bytes)
 *   0  clean EOF at the start of a line
 *  -1  read error or timeout
 *  -2  truncated line (EOF before '\n')
 *  -3  line longer than `cap - 1`
 */
static int stream_readline(stream_t *s, char *out, size_t cap, size_t *out_len)
{
    size_t n = 0;

    for (;;) {
        if (s->pos == s->len && !stream_fill(s)) {
            if (s->err != 0) {
                return -1;
            }
            if (n == 0) {
                return 0;
            }
            out[n] = '\0';
            *out_len = n;
            return -2;
        }

        char *start = s->buf + s->pos;
        size_t avail = s->len - s->pos;
        char *nl = memchr(start, '\n', avail);
        size_t chunk = nl != NULL ? (size_t) (nl - start) : avail;

        if (n + chunk >= cap) {
            return -3;
        }
        memcpy(out + n, start, chunk);
        n += chunk;

        if (nl != NULL) {
            s->pos += chunk + 1;
            out[n] = '\0';
            *out_len = n;
            return 1;
        }
        s->pos += avail;
    }
}

/* Helpers */

static bool parse_u64_strict(const char *s, size_t len, uint64_t *out)
{
    uint64_t val = 0;

    if (len == 0) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        uint64_t digit = (uint64_t) (s[i] - '0');
        if (val > (UINT64_MAX - digit) / 10) {
            return false;
        }
        val = val * 10 + digit;
    }
    *out = val;
    return true;
}

static bool parse_retired_line(const char *line, size_t len, uint64_t *out)
{
    if (len <= 8 || memcmp(line, "retired ", 8) != 0) {
        return false;
    }
    return parse_u64_strict(line + 8, len - 8, out);
}

static bool is_retired_prefix(const char *line, size_t len)
{
    return len >= 8 && memcmp(line, "retired ", 8) == 0;
}

static char *replace_placeholder(const char *arg, const char *token,
                                 const char *value, bool *matched)
{
    const char *hit = strstr(arg, token);
    if (hit == NULL) {
        *matched = false;
        return NULL;
    }
    *matched = true;

    size_t prefix = (size_t) (hit - arg);
    size_t tlen = strlen(token);
    size_t vlen = strlen(value);
    size_t suffix = strlen(hit + tlen);
    char *out = malloc(prefix + vlen + suffix + 1);
    if (out == NULL) {
        perror("Not enough memory to build command line");
        return NULL;
    }
    memcpy(out, arg, prefix);
    memcpy(out + prefix, value, vlen);
    memcpy(out + prefix + vlen, hit + tlen, suffix + 1);
    return out;
}

static void redirect_fd_to_file(int target_fd, const char *path, int flags)
{
    int fd = open(path, flags, 0644);
    if (fd < 0) {
        perror(path);
        _exit(126);
    }
    if (fd != target_fd) {
        if (dup2(fd, target_fd) < 0) {
            perror("dup2");
            _exit(126);
        }
        close(fd);
    }
}

static void stop_child(pid_t pid, int *wstatus, bool *reaped)
{
    if (pid <= 0 || *reaped) {
        return;
    }
    if (waitpid(pid, wstatus, WNOHANG) == pid) {
        *reaped = true;
        return;
    }
    kill(pid, SIGTERM);
    for (int i = 0; i < 20; ++i) {
        if (waitpid(pid, wstatus, WNOHANG) == pid) {
            *reaped = true;
            return;
        }
        struct timespec ts = { 0, 50000000 }; // 50 ms
        nanosleep(&ts, NULL);
    }
    kill(pid, SIGKILL);
    while (waitpid(pid, wstatus, 0) < 0 && errno == EINTR) {
    }
    *reaped = true;
}

static bool wait_child(pid_t pid, int *wstatus, bool *reaped)
{
    if (pid <= 0 || *reaped) {
        return true;
    }
    for (;;) {
        pid_t r = waitpid(pid, wstatus, 0);
        if (r == pid) {
            *reaped = true;
            return true;
        }
        if (r < 0 && errno == EINTR) {
            if (timed_out || interrupted) {
                return false;
            }
            continue;
        }
        return false;
    }
}

static void report_line_error(const char *who, int rc, uint64_t row)
{
    if (rc == -2) {
        fprintf(stderr, "compare: %s stream truncated mid-line at row %" PRIu64 "\n",
                who, row);
    } else if (rc == -3) {
        fprintf(stderr, "compare: %s line too long at row %" PRIu64 "\n",
                who, row);
    } else {
        fprintf(stderr, "compare: failed to read %s stream at row %" PRIu64 "\n",
                who, row);
    }
}

static void print_escaped(FILE *f, const char *s, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char) s[i];
        if (c >= 0x20 && c <= 0x7e) {
            fputc(c, f);
        } else {
            fprintf(f, "\\x%02x", c);
        }
    }
}

static bool check_exit_status(const char *who, int wstatus, int expected)
{
    if (WIFSIGNALED(wstatus)) {
        fprintf(stderr, "compare: %s died from signal %d\n",
                who, WTERMSIG(wstatus));
        return false;
    }
    if (!WIFEXITED(wstatus)) {
        fprintf(stderr, "compare: %s ended abnormally\n", who);
        return false;
    }
    int code = WEXITSTATUS(wstatus);
    if (code != expected) {
        fprintf(stderr, "compare: %s exited with status %d, expected %d\n",
                who, code, expected);
        return false;
    }
    return true;
}

int main(int argc, char *argv[])
{
    int status = 1;
    int expect_status = 0;
    enum end_kind expect_end = END_PARK;
    unsigned int timeout_sec = 600;
    const char *ref_log = NULL;
    const char *qemu_log = NULL;
    char **ref_argv = NULL;
    char **qemu_argv = NULL;
    int ref_argc = 0;
    int qemu_argc = 0;
    char **qemu_alloc = NULL;
    int ref_pipe[2] = { -1, -1 };
    int qemu_pipe[2] = { -1, -1 };
    pid_t ref_pid = -1;
    pid_t qemu_pid = -1;
    bool ref_reaped = false;
    bool qemu_reaped = false;
    int ref_ws = 0;
    int qemu_ws = 0;

    /* Parse options before the first `--`. */
    int i = 1;
    while (i < argc && strcmp(argv[i], "--") != 0) {
        if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            expect_status = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            const char *kind = argv[++i];
            if (strcmp(kind, "park") == 0) {
                expect_end = END_PARK;
            } else if (strcmp(kind, "dfault") == 0) {
                expect_end = END_DFAULT;
            } else if (strcmp(kind, "until") == 0) {
                expect_end = END_UNTIL;
            } else {
                fprintf(stderr, "compare: invalid end kind '%s'\n", kind);
                return 2;
            }
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            timeout_sec = (unsigned int) strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
            ref_log = argv[++i];
        } else if (strcmp(argv[i], "-q") == 0 && i + 1 < argc) {
            qemu_log = argv[++i];
        } else {
            fprintf(stderr,
                    "Usage: compare [-s status] [-e park|dfault|until] "
                    "[-t sec] [-r ref.log] [-q qemu.log] -- REF... -- QEMU...\n");
            return 2;
        }
        ++i;
    }

    if (i >= argc || strcmp(argv[i], "--") != 0) {
        fprintf(stderr, "compare: missing '--' before asc_reftrace command\n");
        return 2;
    }
    ++i;

    int ref_start = i;
    while (i < argc && strcmp(argv[i], "--") != 0) {
        ++i;
    }
    ref_argc = i - ref_start;
    if (ref_argc == 0 || i >= argc) {
        fprintf(stderr, "compare: missing '--' before qemu command\n");
        return 2;
    }
    ++i;

    int qemu_start = i;
    qemu_argc = argc - qemu_start;
    if (qemu_argc == 0) {
        fprintf(stderr, "compare: empty qemu command\n");
        return 2;
    }

    ref_argv = calloc((size_t) ref_argc + 1, sizeof(*ref_argv));
    qemu_argv = calloc((size_t) qemu_argc + 1, sizeof(*qemu_argv));
    qemu_alloc = calloc((size_t) qemu_argc, sizeof(*qemu_alloc));
    if (ref_argv == NULL || qemu_argv == NULL || qemu_alloc == NULL) {
        perror("Not enough memory");
        goto end;
    }
    for (int k = 0; k < ref_argc; ++k) {
        ref_argv[k] = argv[ref_start + k];
    }

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_alarm;
    sigaction(SIGALRM, &sa, NULL);
    sa.sa_handler = on_term;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (pipe(ref_pipe) != 0 || pipe(qemu_pipe) != 0) {
        perror("Failed to create pipes");
        goto end;
    }
    if (qemu_pipe[1] <= STDERR_FILENO) {
        int moved = fcntl(qemu_pipe[1], F_DUPFD, STDERR_FILENO + 1);
        if (moved < 0) {
            perror("fcntl");
            goto end;
        }
        close(qemu_pipe[1]);
        qemu_pipe[1] = moved;
    }

    /* Substitute `{TRACE}` in QEMU arguments with `/dev/fd/N`. */
    char trace_fd_path[64];
    snprintf(trace_fd_path, sizeof(trace_fd_path), "/dev/fd/%d", qemu_pipe[1]);
    bool has_trace_token = false;
    for (int k = 0; k < qemu_argc; ++k) {
        bool matched = false;
        char *sub = replace_placeholder(argv[qemu_start + k], "{TRACE}",
                                        trace_fd_path, &matched);
        if (matched) {
            if (sub == NULL) {
                goto end;
            }
            qemu_alloc[k] = sub;
            qemu_argv[k] = sub;
            has_trace_token = true;
        } else {
            qemu_argv[k] = argv[qemu_start + k];
        }
    }
    if (!has_trace_token) {
        fprintf(stderr, "compare: qemu command must contain {TRACE}\n");
        goto end;
    }

    if (timeout_sec > 0) {
        alarm(timeout_sec);
    }

    ref_pid = fork();
    if (ref_pid < 0) {
        perror("Failed to fork asc_reftrace");
        goto end;
    }
    if (ref_pid == 0) {
        redirect_fd_to_file(STDIN_FILENO, "/dev/null", O_RDONLY);
        if (ref_pipe[1] != STDOUT_FILENO) {
            if (dup2(ref_pipe[1], STDOUT_FILENO) < 0) {
                perror("dup2");
                _exit(126);
            }
            close(ref_pipe[1]);
        }
        if (ref_log != NULL) {
            redirect_fd_to_file(STDERR_FILENO, ref_log,
                                O_WRONLY | O_CREAT | O_TRUNC);
        }
        close(ref_pipe[0]);
        close(qemu_pipe[0]);
        close(qemu_pipe[1]);
        execvp(ref_argv[0], ref_argv);
        perror(ref_argv[0]);
        _exit(127);
    }

    qemu_pid = fork();
    if (qemu_pid < 0) {
        perror("Failed to fork qemu");
        goto end;
    }
    if (qemu_pid == 0) {
        redirect_fd_to_file(STDIN_FILENO, "/dev/null", O_RDONLY);
        redirect_fd_to_file(STDOUT_FILENO, "/dev/null", O_WRONLY);
        if (qemu_log != NULL) {
            redirect_fd_to_file(STDERR_FILENO, qemu_log,
                                O_WRONLY | O_CREAT | O_TRUNC);
        }
        close(ref_pipe[0]);
        close(ref_pipe[1]);
        close(qemu_pipe[0]);
        /* Keep qemu_pipe[1] open so QEMU opens /dev/fd/N for its trace. */
        execvp(qemu_argv[0], qemu_argv);
        perror(qemu_argv[0]);
        _exit(127);
    }

    close(ref_pipe[1]);
    ref_pipe[1] = -1;
    close(qemu_pipe[1]);
    qemu_pipe[1] = -1;

    stream_t ref_s, qemu_s;
    stream_init(&ref_s, ref_pipe[0]);
    stream_init(&qemu_s, qemu_pipe[0]);

    char line_a[LINE_BUF_SIZE];
    char line_b[LINE_BUF_SIZE];
    char last_row[LINE_BUF_SIZE];
    size_t len_a = 0;
    size_t len_b = 0;
    size_t last_row_len = 0;
    uint64_t rows = 0;
    bool ref_has_retired = false;
    bool qemu_has_retired = false;
    uint64_t ref_retired = 0;
    uint64_t qemu_retired = 0;
    bool failed = false;

    /* 1. Check the CSV header on both streams. */
    int ha = stream_readline(&ref_s, line_a, sizeof(line_a), &len_a);
    size_t expected_hdr_len = strlen(EXPECTED_HEADER);
    if (ha != 1 || len_a != expected_hdr_len ||
        memcmp(line_a, EXPECTED_HEADER, expected_hdr_len) != 0) {
        fprintf(stderr, "compare: bad asc_reftrace header");
        if (ha == 1) {
            fputs(": ", stderr);
            print_escaped(stderr, line_a, len_a);
        } else if (ha == 0) {
            fputs(" (empty stream)", stderr);
        } else {
            fprintf(stderr, " (read code %d)", ha);
        }
        fputc('\n', stderr);
        failed = true;
    }
    if (!failed) {
        int hb = stream_readline(&qemu_s, line_b, sizeof(line_b), &len_b);
        if (hb != 1 || len_b != expected_hdr_len ||
            memcmp(line_b, EXPECTED_HEADER, expected_hdr_len) != 0) {
            fprintf(stderr, "compare: bad qemu header");
            if (hb == 1) {
                fputs(": ", stderr);
                print_escaped(stderr, line_b, len_b);
            } else if (hb == 0) {
                fputs(" (empty stream)", stderr);
            } else {
                fprintf(stderr, " (read code %d)", hb);
            }
            fputc('\n', stderr);
            failed = true;
        }
    }

    /* 2. Compare rows as they stream through the pipes. */
    while (!failed) {
        bool have_a = stream_fill(&ref_s);
        bool have_b = stream_fill(&qemu_s);

        if (timed_out) {
            fprintf(stderr, "compare: timed out after %u s at row %" PRIu64 "\n",
                    timeout_sec, rows);
            failed = true;
            break;
        }
        if (interrupted) {
            fprintf(stderr, "compare: interrupted at row %" PRIu64 "\n", rows);
            failed = true;
            break;
        }

        if (have_a && have_b) {
            char *a = ref_s.buf + ref_s.pos;
            char *b = qemu_s.buf + qemu_s.pos;
            size_t avail_a = ref_s.len - ref_s.pos;
            size_t avail_b = qemu_s.len - qemu_s.pos;
            size_t n = avail_a < avail_b ? avail_a : avail_b;

            /* Fast path: identical buffered prefix containing whole rows. */
            if (a[0] >= '0' && a[0] <= '9' && b[0] >= '0' && b[0] <= '9' &&
                memcmp(a, b, n) == 0) {
                size_t last_nl = n;
                for (size_t k = n; k > 0; --k) {
                    if (a[k - 1] == '\n') {
                        last_nl = k - 1;
                        break;
                    }
                }
                if (last_nl < n) {
                    size_t off = 0;
                    size_t last_off = 0;
                    size_t last_len = 0;
                    while (off <= last_nl) {
                        if (a[off] < '0' || a[off] > '9') {
                            break;
                        }
                        char *nl = memchr(a + off, '\n', last_nl + 1 - off);
                        last_off = off;
                        last_len = (size_t) (nl - (a + off));
                        ++rows;
                        off = (size_t) (nl - a) + 1;
                    }
                    if (off > 0) {
                        if (last_len < sizeof(last_row)) {
                            memcpy(last_row, a + last_off, last_len);
                            last_row[last_len] = '\0';
                            last_row_len = last_len;
                        } else {
                            last_row_len = 0;
                        }
                        ref_s.pos += off;
                        qemu_s.pos += off;
                        continue;
                    }
                }
            }
        }

        /* Slow path: compare one line, or handle EOF / `retired N`. */
        int ra = stream_readline(&ref_s, line_a, sizeof(line_a), &len_a);
        int rb = stream_readline(&qemu_s, line_b, sizeof(line_b), &len_b);

        if (timed_out) {
            fprintf(stderr, "compare: timed out after %u s at row %" PRIu64 "\n",
                    timeout_sec, rows);
            failed = true;
            break;
        }
        if (interrupted) {
            fprintf(stderr, "compare: interrupted at row %" PRIu64 "\n", rows);
            failed = true;
            break;
        }
        if (ra < 0) {
            report_line_error("asc_reftrace", ra, rows);
            failed = true;
            break;
        }
        if (rb < 0) {
            report_line_error("qemu", rb, rows);
            failed = true;
            break;
        }
        if (ra == 0 && rb == 0) {
            break;
        }
        if (ra == 0) {
            fprintf(stderr,
                    "compare: first difference at row %" PRIu64
                    ": asc_reftrace ended early\n  qemu: ", rows);
            print_escaped(stderr, line_b, len_b);
            fputc('\n', stderr);
            failed = true;
            break;
        }
        if (rb == 0) {
            fprintf(stderr,
                    "compare: first difference at row %" PRIu64
                    ": qemu ended early\n  asc_reftrace: ", rows);
            print_escaped(stderr, line_a, len_a);
            fputc('\n', stderr);
            failed = true;
            break;
        }

        if (is_retired_prefix(line_a, len_a) || is_retired_prefix(line_b, len_b)) {
            if (!parse_retired_line(line_a, len_a, &ref_retired) ||
                !parse_retired_line(line_b, len_b, &qemu_retired)) {
                fprintf(stderr,
                        "compare: first difference at row %" PRIu64
                        " (retired trailer):\n  asc_reftrace: ", rows);
                print_escaped(stderr, line_a, len_a);
                fputs("\n  qemu:         ", stderr);
                print_escaped(stderr, line_b, len_b);
                fputc('\n', stderr);
                failed = true;
                break;
            }
            ref_has_retired = true;
            qemu_has_retired = true;
            if (ref_retired != qemu_retired) {
                fprintf(stderr,
                        "compare: retired count differs: "
                        "asc_reftrace %" PRIu64 ", qemu %" PRIu64 "\n",
                        ref_retired, qemu_retired);
                failed = true;
                break;
            }

            /* Nothing may follow `retired N` on either stream. */
            int ea = stream_readline(&ref_s, line_a, sizeof(line_a), &len_a);
            int eb = stream_readline(&qemu_s, line_b, sizeof(line_b), &len_b);
            if (ea != 0 || eb != 0) {
                fprintf(stderr,
                        "compare: unexpected data after retired line "
                        "(asc_reftrace=%d, qemu=%d)\n", ea, eb);
                failed = true;
            }
            break;
        }

        if (len_a != len_b || memcmp(line_a, line_b, len_a) != 0) {
            fprintf(stderr, "compare: first difference at row %" PRIu64 ":\n",
                    rows);
            fputs("  asc_reftrace: ", stderr);
            print_escaped(stderr, line_a, len_a);
            fputs("\n  qemu:         ", stderr);
            print_escaped(stderr, line_b, len_b);
            fputc('\n', stderr);
            failed = true;
            break;
        }

        if (len_a == 0 || line_a[0] < '0' || line_a[0] > '9') {
            fprintf(stderr, "compare: unexpected line at row %" PRIu64 ": ",
                    rows);
            print_escaped(stderr, line_a, len_a);
            fputc('\n', stderr);
            failed = true;
            break;
        }

        memcpy(last_row, line_a, len_a + 1);
        last_row_len = len_a;
        ++rows;
    }

    close(ref_pipe[0]);
    ref_pipe[0] = -1;
    close(qemu_pipe[0]);
    qemu_pipe[0] = -1;

    if (failed) {
        stop_child(ref_pid, &ref_ws, &ref_reaped);
        stop_child(qemu_pid, &qemu_ws, &qemu_reaped);
        goto end;
    }

    if (!wait_child(ref_pid, &ref_ws, &ref_reaped) ||
        !wait_child(qemu_pid, &qemu_ws, &qemu_reaped)) {
        fprintf(stderr, "compare: timed out waiting for children\n");
        stop_child(ref_pid, &ref_ws, &ref_reaped);
        stop_child(qemu_pid, &qemu_ws, &qemu_reaped);
        goto end;
    }

    alarm(0);

    /* 3. Verify row count, end condition, and both exit statuses. */
    if (rows == 0) {
        fprintf(stderr, "compare: empty trace (0 rows)\n");
        goto end;
    }

    if (expect_end == END_UNTIL) {
        if (!ref_has_retired || !qemu_has_retired) {
            fprintf(stderr, "compare: missing 'retired N' trailer\n");
            goto end;
        }
        if (ref_retired != rows || qemu_retired != rows) {
            fprintf(stderr,
                    "compare: retired count %" PRIu64 " does not equal "
                    "row count %" PRIu64 "\n", ref_retired, rows);
            goto end;
        }
    } else {
        if (ref_has_retired || qemu_has_retired) {
            fprintf(stderr, "compare: unexpected 'retired N' trailer\n");
            goto end;
        }
    }

    if (!check_exit_status("asc_reftrace", ref_ws, expect_status) ||
        !check_exit_status("qemu", qemu_ws, expect_status)) {
        goto end;
    }

    if (expect_end == END_PARK) {
        if (last_row_len < 2 || last_row[last_row_len - 2] != ',' ||
            last_row[last_row_len - 1] != '1') {
            fprintf(stderr,
                    "compare: expected parked end (halted=1) on last row: %s\n",
                    last_row);
            goto end;
        }
    }

    if (expect_end == END_UNTIL) {
        printf("rows %" PRIu64 " retired %" PRIu64 "\n", rows, ref_retired);
    } else {
        printf("rows %" PRIu64 "\n", rows);
    }
    status = 0;

end:
    alarm(0);
    if (ref_pipe[0] >= 0) {
        close(ref_pipe[0]);
    }
    if (ref_pipe[1] >= 0) {
        close(ref_pipe[1]);
    }
    if (qemu_pipe[0] >= 0) {
        close(qemu_pipe[0]);
    }
    if (qemu_pipe[1] >= 0) {
        close(qemu_pipe[1]);
    }
    stop_child(ref_pid, &ref_ws, &ref_reaped);
    stop_child(qemu_pid, &qemu_ws, &qemu_reaped);
    if (qemu_alloc != NULL) {
        for (int k = 0; k < qemu_argc; ++k) {
            free(qemu_alloc[k]);
        }
        free(qemu_alloc);
    }
    free(ref_argv);
    free(qemu_argv);
    return status;
}

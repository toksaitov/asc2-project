/*
 * The rows of the retirement trace, in the format of `asc_reftrace`, for
 * the end file of a run and for the trace of a lockstep run.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/error-report.h"
#include "cpu.h"

/*
 * The CSV header of `asc_reftrace` (`asc2-tools/reftrace/trace_common.h`).
 */
#define ALM_TRACE_CSV_HEADER \
    "order,ip,inst,r0,r1,r2,r3,r4,r5,r6,r7,fp,ksp,usp,lr,next_ip,flags," \
    "cr0,cr1,cr2,cr3,cr4,cr5,halted"

/*
 * A trace of tens of millions of rows runs through a pipe; a 64 KB buffer
 * matches the pipe capacity and keeps the number of write calls small.
 */
#define ALM_TRACE_BUF_SIZE 65536

static const char alm_hex_digits[16] = "0123456789abcdef";

static char *alm_put_u64(char *p, uint64_t value)
{
    char digits[24];
    int n = 0;

    do {
        digits[n++] = '0' + (value % 10);
        value /= 10;
    } while (value != 0);
    while (n > 0) {
        *p++ = digits[--n];
    }
    return p;
}

static char *alm_put_hex32(char *p, uint32_t value)
{
    for (int shift = 28; shift >= 0; shift -= 4) {
        *p++ = alm_hex_digits[(value >> shift) & 0xf];
    }
    return p;
}

/* Formats as `%02x`: two lowercase hex digits, or more if above 0xff. */
static char *alm_put_hex_min2(char *p, uint32_t value)
{
    if (value > 0xff) {
        return p + sprintf(p, "%02x", value);
    }
    *p++ = alm_hex_digits[(value >> 4) & 0xf];
    *p++ = alm_hex_digits[value & 0xf];
    return p;
}

/* Formats as `%x`: no leading zero on `cr0`. */
static char *alm_put_hex_min1(char *p, uint32_t value)
{
    if (value > 0xff) {
        return p + sprintf(p, "%x", value);
    }
    if (value > 0xf) {
        *p++ = alm_hex_digits[(value >> 4) & 0xf];
    }
    *p++ = alm_hex_digits[value & 0xf];
    return p;
}

/*
 * Formats one row into `buf` (at least 256 bytes): the state of the CPU
 * after the instruction at `ret_ip`, the retirement `order` from 0, has
 * retired. The columns and formats are those of `trace_print_row` in
 * `asc2-tools/reftrace/trace_common.h`.
 */
static size_t alm_trace_format_row(char *buf, uint64_t order, uint32_t ret_ip,
                                   const CPUAlmState *env)
{
    char *p = buf;

    p = alm_put_u64(p, order);
    *p++ = ',';
    p = alm_put_hex32(p, ret_ip);
    *p++ = ',';
    p = alm_put_hex32(p, env->inst);
    for (int i = 0; i < 8; ++i) {
        *p++ = ',';
        p = alm_put_hex32(p, env->r[i]);
    }
    *p++ = ',';
    p = alm_put_hex32(p, env->fp);
    *p++ = ',';
    p = alm_put_hex32(p, env->ksp);
    *p++ = ',';
    p = alm_put_hex32(p, env->usp);
    *p++ = ',';
    p = alm_put_hex32(p, env->lr);
    *p++ = ',';
    p = alm_put_hex32(p, env->ip);
    *p++ = ',';
    p = alm_put_hex_min2(p, env->flags);
    *p++ = ',';
    p = alm_put_hex_min1(p, env->ctrl);
    *p++ = ',';
    p = alm_put_hex32(p, env->saved_ip);
    *p++ = ',';
    p = alm_put_hex32(p, env->fault_addr);
    *p++ = ',';
    p = alm_put_hex32(p, env->pt_root);
    *p++ = ',';
    p = alm_put_hex_min2(p, env->saved_flags);
    *p++ = ',';
    p = alm_put_hex32(p, env->cause);
    *p++ = ',';
    *p++ = env->halted ? '1' : '0';
    *p++ = '\n';
    return (size_t)(p - buf);
}

/*
 * Prints one row to `file`, for `end-file` and any caller with an open
 * stream.
 */
void alm_trace_print_row(FILE *file, uint64_t order, uint32_t ret_ip,
                         CPUAlmState *env)
{
    char row[256];
    size_t len = alm_trace_format_row(row, order, ret_ip, env);

    fwrite(row, 1, len, file);
}

/*
 * Opens the trace stream at `path` and writes the CSV header. Returns false
 * on failure with a diagnostic on stderr.
 */
bool alm_trace_open(AlmTrace *trace, const char *path)
{
    FILE *file;
    char *buf;

    trace->file = NULL;
    trace->path = NULL;
    trace->buf = NULL;
    trace->failed = false;

    file = fopen(path, "wb");
    if (!file) {
        error_report("Failed to open the trace file '%s': %s", path,
                     strerror(errno));
        return false;
    }

    buf = g_malloc(ALM_TRACE_BUF_SIZE);
    setvbuf(file, buf, _IOFBF, ALM_TRACE_BUF_SIZE);

    if (fputs(ALM_TRACE_CSV_HEADER "\n", file) == EOF) {
        error_report("Failed to write the trace header to '%s': %s", path,
                     strerror(errno));
        fclose(file);
        g_free(buf);
        return false;
    }

    trace->file = file;
    trace->path = g_strdup(path);
    trace->buf = buf;
    return true;
}

/*
 * Writes one retired-instruction row to the open trace stream. Returns
 * false on a write error, so the machine can stop instead of running on
 * into a closed pipe.
 */
bool alm_trace_write_row(AlmTrace *trace, uint64_t order, uint32_t ret_ip,
                         CPUAlmState *env)
{
    char row[256];
    size_t len;

    if (!trace->file || trace->failed) {
        return !trace->failed;
    }

    len = alm_trace_format_row(row, order, ret_ip, env);
    if (fwrite(row, 1, len, trace->file) != len) {
        trace->failed = true;
        return false;
    }
    return true;
}

/*
 * Finishes and closes the trace stream. When `print_count` is true (as for
 * `asc_reftrace -u`), writes the trailing `retired N` line after the last
 * row. Returns false if any write or close failed.
 */
bool alm_trace_close(AlmTrace *trace, uint64_t retired, bool print_count)
{
    bool ok;

    if (!trace->file) {
        return true;
    }

    ok = !trace->failed;
    if (ok && print_count) {
        if (fprintf(trace->file, "retired %" PRIu64 "\n", retired) < 0) {
            ok = false;
        }
    }
    if (ferror(trace->file)) {
        ok = false;
    }
    if (fclose(trace->file) != 0) {
        ok = false;
    }
    if (!ok && !trace->failed) {
        error_report("Failed to write the trace file '%s': %s", trace->path,
                     strerror(errno));
    }

    trace->file = NULL;
    g_free(trace->path);
    trace->path = NULL;
    g_free(trace->buf);
    trace->buf = NULL;
    trace->failed = false;
    return ok;
}

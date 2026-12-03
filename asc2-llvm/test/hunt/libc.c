/*
 * The few functions of the C library that the programs of the hunt call,
 * built the same way for Alm and for the computer that runs the tests, so
 * that both print the same bytes. `put_char` writes one byte: console.s of
 * the C suite on Alm, host.c on the other computer.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// One byte to the output; console.s on Alm, host.c on the other computer.
void put_char(int c);
// The end of the program; halt.s on Alm, host.c on the other computer.
void halt(int status) __attribute__((noreturn));

/* The End of the Program */

/*
 * `exit` prints the status, so that a test that ends with `exit(1)` and one
 * that returns 0 differ in their output, which is all the hunt compares.
 */
#define ATEXIT_MAX 32

static void (*atexit_handlers[ATEXIT_MAX])(void);
static int atexit_count;

// The handlers run in the reverse of the order they were registered.
int atexit(void (*handler)(void))
{
    if (atexit_count == ATEXIT_MAX) {
        return -1;
    }
    atexit_handlers[atexit_count++] = handler;
    return 0;
}

void exit(int status)
{
    while (atexit_count > 0) {
        atexit_handlers[--atexit_count]();
    }
    printf("exit %d\n", status);
    halt(status);
}

void abort(void)
{
    puts("abort");
    halt(134);
}

/* Output */

/*
 * Where formatted output goes: the console, when `str` is NULL, or a string
 * of `size` bytes. `length` counts every byte formatted, also those that do
 * not fit.
 */
typedef struct
{
    char *str;
    size_t size;
    size_t length;
} sink_t;

struct file
{
    int fd;
};

// The three streams are one console: the hunt compares all the output.
static FILE streams[3] = {{0}, {1}, {2}};
FILE *stdin = &streams[0];
FILE *stdout = &streams[1];
FILE *stderr = &streams[2];

static void put(sink_t *sink, int c)
{
    if (sink->str == NULL) {
        put_char(c);
    } else if (sink->length + 1 < sink->size) {
        sink->str[sink->length] = (char) c;
    }
    ++sink->length;
}

static void put_padding(sink_t *sink, int count, char pad)
{
    for (; count > 0; --count) {
        put(sink, pad);
    }
}

/*
 * Prints `prefix`, a sign or the `0x` of `#`, and `value` in `base`, at
 * least `width` characters wide: padded on the left with `pad`, or on the
 * right with spaces when `left` is set. The digits are made from the lowest
 * up, so they are kept in a buffer and printed backwards.
 */
static void put_number(sink_t *sink, unsigned long long value, unsigned int base,
                       int upper, const char *prefix, int width, int left, char pad)
{
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char buffer[24];
    int count = 0;

    do {
        buffer[count++] = digits[value % base];
        value /= base;
    } while (value != 0);
    width -= count + (int) strlen(prefix);
    if (!left && pad == ' ') {
        put_padding(sink, width, ' ');
    }
    while (*prefix != '\0') {
        put(sink, *prefix++);
    }
    if (!left && pad == '0') {
        put_padding(sink, width, '0');
    }
    while (count > 0) {
        put(sink, buffer[--count]);
    }
    if (left) {
        put_padding(sink, width, ' ');
    }
}

/*
 * The conversions `%d`, `%i`, `%u`, `%o`, `%x`, `%X`, `%p`, `%c`, `%s` and
 * `%%`, with the flags `-`, `0` and `#`, a width, a precision for `%s`, and the
 * lengths `hh`, `h`, `l`, `ll`, `j` and `z`. `long` and `size_t` have 32 bits
 * on both machines.
 */
static void format(sink_t *sink, const char *format, va_list args)
{
    for (; *format != '\0'; ++format) {
        if (*format != '%') {
            put(sink, *format);
            continue;
        }
        ++format;
        char pad = ' ';
        int width = 0, precision = -1, left = 0, alternate = 0, longs = 0, shorts = 0;
        for (;; ++format) {
            if (*format == '0') {
                pad = '0';
            } else if (*format == '-') {
                left = 1;
            } else if (*format == '#') {
                alternate = 1;
            } else if (*format != '+' && *format != ' ') {
                break;
            }
        }
        if (*format == '*') {
            width = va_arg(args, int);
            ++format;
        }
        while (*format >= '0' && *format <= '9') {
            width = width * 10 + (*format - '0');
            ++format;
        }
        if (*format == '.') {
            precision = 0;
            ++format;
            while (*format >= '0' && *format <= '9') {
                precision = precision * 10 + (*format - '0');
                ++format;
            }
        }
        for (;; ++format) {
            if (*format == 'l') {
                ++longs;
            } else if (*format == 'j') {
                longs = 2;
            } else if (*format == 'h') {
                ++shorts;
            } else if (*format != 'z' && *format != 't') {
                break;
            }
        }
        unsigned long long value;
        long long signed_value;
        const char *str, *prefix;
        int length;
        switch (*format) {
        case 'd':
        case 'i':
            signed_value = longs == 2 ? va_arg(args, long long) : va_arg(args, int);
            if (shorts == 1) {
                signed_value = (short) signed_value;
            } else if (shorts == 2) {
                signed_value = (signed char) signed_value;
            }
            value = signed_value < 0 ? 0 - (unsigned long long) signed_value
                                     : (unsigned long long) signed_value;
            put_number(sink, value, 10, 0, signed_value < 0 ? "-" : "", width, left, pad);
            break;
        case 'u':
        case 'o':
        case 'x':
        case 'X':
        case 'p':
            value = longs == 2 ? va_arg(args, unsigned long long)
                               : va_arg(args, unsigned int);
            if (shorts == 1) {
                value = (unsigned short) value;
            } else if (shorts == 2) {
                value = (unsigned char) value;
            }
            prefix = "";
            if (alternate && value != 0) {
                prefix = *format == 'o' ? "0" : *format == 'x' ? "0x" : *format == 'X' ? "0X" : "";
            }
            put_number(sink, value,
                       *format == 'u' ? 10 : *format == 'o' ? 8 : 16,
                       *format == 'X', prefix, width, left, pad);
            break;
        case 'c':
            put_padding(sink, left ? 0 : width - 1, ' ');
            put(sink, va_arg(args, int));
            put_padding(sink, left ? width - 1 : 0, ' ');
            break;
        case 's':
            str = va_arg(args, const char *);
            if (str == NULL) {
                str = "(null)";
            }
            for (length = 0; str[length] != '\0' && length != precision; ++length) {
            }
            put_padding(sink, left ? 0 : width - length, ' ');
            for (int i = 0; i < length; ++i) {
                put(sink, str[i]);
            }
            put_padding(sink, left ? width - length : 0, ' ');
            break;
        case '%':
            put(sink, '%');
            break;
        default:
            put(sink, '%');
            put(sink, *format);
            if (*format == '\0') {
                return;
            }
            break;
        }
    }
}

int vprintf(const char *fmt, va_list args)
{
    sink_t sink = {NULL, 0, 0};

    format(&sink, fmt, args);
    return (int) sink.length;
}

int printf(const char *fmt, ...)
{
    va_list args;
    int printed;

    va_start(args, fmt);
    printed = vprintf(fmt, args);
    va_end(args);
    return printed;
}

int vfprintf(FILE *stream, const char *fmt, va_list args)
{
    (void) stream;
    return vprintf(fmt, args);
}

int fprintf(FILE *stream, const char *fmt, ...)
{
    va_list args;
    int printed;

    va_start(args, fmt);
    printed = vfprintf(stream, fmt, args);
    va_end(args);
    return printed;
}

int vsnprintf(char *str, size_t size, const char *fmt, va_list args)
{
    sink_t sink = {str, size, 0};

    format(&sink, fmt, args);
    if (size > 0) {
        str[sink.length < size ? sink.length : size - 1] = '\0';
    }
    return (int) sink.length;
}

int snprintf(char *str, size_t size, const char *fmt, ...)
{
    va_list args;
    int printed;

    va_start(args, fmt);
    printed = vsnprintf(str, size, fmt, args);
    va_end(args);
    return printed;
}

int vsprintf(char *str, const char *fmt, va_list args)
{
    return vsnprintf(str, (size_t) -1 / 2, fmt, args);
}

int sprintf(char *str, const char *fmt, ...)
{
    va_list args;
    int printed;

    va_start(args, fmt);
    printed = vsprintf(str, fmt, args);
    va_end(args);
    return printed;
}

int putchar(int c)
{
    put_char(c);
    return (unsigned char) c;
}

int fputc(int c, FILE *stream)
{
    (void) stream;
    return putchar(c);
}

int putc(int c, FILE *stream)
{
    return fputc(c, stream);
}

int fputs(const char *str, FILE *stream)
{
    (void) stream;
    while (*str != '\0') {
        put_char(*str);
        ++str;
    }
    return 0;
}

int puts(const char *str)
{
    fputs(str, stdout);
    put_char('\n');
    return 0;
}

size_t fwrite(const void *ptr, size_t size, size_t count, FILE *stream)
{
    const unsigned char *bytes = ptr;

    (void) stream;
    for (size_t i = 0; i < size * count; ++i) {
        put_char(bytes[i]);
    }
    return count;
}

int fflush(FILE *stream)
{
    (void) stream;
    return 0;
}

void perror(const char *str)
{
    printf("%s: error\n", str);
}

/* Strings */

// The number of the lowest set bit, counted from 1, or 0 when none is set.
int ffsll(long long x)
{
    unsigned long long u = (unsigned long long) x;
    int bit = 1;

    if (u == 0) {
        return 0;
    }
    for (; (u & 1) == 0; u >>= 1) {
        ++bit;
    }
    return bit;
}

int ffs(int x) { return ffsll((unsigned int) x); }
int ffsl(long x) { return ffsll((unsigned long) x); }

size_t strlen(const char *str)
{
    size_t length = 0;

    while (str[length] != '\0') {
        ++length;
    }
    return length;
}

int strcmp(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return (unsigned char) *a - (unsigned char) *b;
}

int strncmp(const char *a, const char *b, size_t size)
{
    for (; size > 0; --size, ++a, ++b) {
        if (*a != *b || *a == '\0') {
            return (unsigned char) *a - (unsigned char) *b;
        }
    }
    return 0;
}

char *strcpy(char *dest, const char *src)
{
    char *d = dest;

    while ((*d++ = *src++) != '\0') {
    }
    return dest;
}

char *strncpy(char *dest, const char *src, size_t size)
{
    size_t i = 0;

    for (; i < size && src[i] != '\0'; ++i) {
        dest[i] = src[i];
    }
    for (; i < size; ++i) {
        dest[i] = '\0';
    }
    return dest;
}

char *strcat(char *dest, const char *src)
{
    strcpy(dest + strlen(dest), src);
    return dest;
}

char *strchr(const char *str, int c)
{
    for (;; ++str) {
        if (*str == (char) c) {
            return (char *) str;
        }
        if (*str == '\0') {
            return NULL;
        }
    }
}

char *strrchr(const char *str, int c)
{
    const char *last = NULL;

    for (;; ++str) {
        if (*str == (char) c) {
            last = str;
        }
        if (*str == '\0') {
            return (char *) last;
        }
    }
}

int memcmp(const void *a, const void *b, size_t size)
{
    const unsigned char *p = a, *q = b;

    for (; size > 0; --size, ++p, ++q) {
        if (*p != *q) {
            return *p - *q;
        }
    }
    return 0;
}

void *memchr(const void *ptr, int c, size_t size)
{
    const unsigned char *bytes = ptr;

    for (size_t i = 0; i < size; ++i) {
        if (bytes[i] == (unsigned char) c) {
            return (void *) (bytes + i);
        }
    }
    return NULL;
}

void *mempcpy(void *dest, const void *src, size_t size)
{
    return (char *) memcpy(dest, src, size) + size;
}

char *strdup(const char *str)
{
    char *copy = malloc(strlen(str) + 1);

    return copy != NULL ? strcpy(copy, str) : NULL;
}

/* Characters */

/*
 * The tests of <ctype.h> for ASCII, as functions: a program that calls one
 * without the header calls it by name.
 */
int isdigit(int c) { return (unsigned) c - '0' < 10; }
int islower(int c) { return (unsigned) c - 'a' < 26; }
int isupper(int c) { return (unsigned) c - 'A' < 26; }
int isalpha(int c) { return islower(c) || isupper(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || (unsigned) c - '\t' < 5; }
int isprint(int c) { return (unsigned) c - ' ' < 95; }
int isgraph(int c) { return (unsigned) c - '!' < 94; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int iscntrl(int c) { return (unsigned) c < 32 || c == 127; }
int isxdigit(int c) { return isdigit(c) || (unsigned) (c | 0x20) - 'a' < 6; }
int tolower(int c) { return isupper(c) ? c | 0x20 : c; }
int toupper(int c) { return islower(c) ? c & ~0x20 : c; }

/* Numbers */

int abs(int value)
{
    return value < 0 ? -value : value;
}

long labs(long value)
{
    return value < 0 ? -value : value;
}

long long llabs(long long value)
{
    return value < 0 ? -value : value;
}

/*
 * The number at the start of `str`, after blanks and a sign, in `base`, or
 * in the base its prefix gives when `base` is 0. A number too large wraps:
 * the programs of the hunt do not test the overflow.
 */
unsigned long long strtoull(const char *str, char **end, int base)
{
    const char *s = str;
    unsigned long long value = 0;
    int negative = 0, digits = 0;

    while (isspace(*s)) {
        ++s;
    }
    if (*s == '-' || *s == '+') {
        negative = *s++ == '-';
    }
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] | 0x20) == 'x' && isxdigit(s[2])) {
        s += 2;
        base = 16;
    } else if (base == 0) {
        base = *s == '0' ? 8 : 10;
    }
    for (;; ++s, ++digits) {
        int digit = isdigit(*s) ? *s - '0' : isalpha(*s) ? (*s | 0x20) - 'a' + 10 : 99;
        if (digit >= base) {
            break;
        }
        value = value * base + digit;
    }
    if (end != NULL) {
        *end = (char *) (digits > 0 ? s : str);
    }
    return negative ? 0 - value : value;
}

long long strtoll(const char *str, char **end, int base)
{
    return (long long) strtoull(str, end, base);
}

unsigned long strtoul(const char *str, char **end, int base)
{
    return (unsigned long) strtoull(str, end, base);
}

long strtol(const char *str, char **end, int base)
{
    return (long) strtoull(str, end, base);
}

long atol(const char *str)
{
    return strtol(str, NULL, 10);
}

int atoi(const char *str)
{
    return (int) strtol(str, NULL, 10);
}

long long atoll(const char *str)
{
    return strtoll(str, NULL, 10);
}

/* The generator of the C standard's example, the same on both computers. */
static unsigned long rand_next = 1;

int rand(void)
{
    rand_next = rand_next * 1103515245 + 12345;
    return (unsigned int) (rand_next / 65536) % 32768;
}

void srand(unsigned int seed)
{
    rand_next = seed;
}

/* Insertion sort: short, and enough for the tests' arrays. */
void qsort(void *base, size_t count, size_t size,
           int (*compare)(const void *, const void *))
{
    unsigned char *array = base;

    for (size_t i = 1; i < count; ++i) {
        for (size_t j = i; j > 0; --j) {
            unsigned char *a = array + (j - 1) * size;
            unsigned char *b = array + j * size;

            if (compare(a, b) <= 0) {
                break;
            }
            for (size_t k = 0; k < size; ++k) {
                unsigned char t = a[k];
                a[k] = b[k];
                b[k] = t;
            }
        }
    }
}

/* Memory */

/*
 * A heap of HEAP_SIZE bytes that only grows: `free` gives nothing back.
 * Each block keeps its size in the word before it, for `realloc`, and is
 * aligned to 8 bytes on both computers.
 */
#define HEAP_SIZE (4 * 1024 * 1024)

static unsigned long long heap[HEAP_SIZE / 8];
static size_t heap_used;

void *malloc(size_t size)
{
    size_t words = (size + 7) / 8 + 1;
    unsigned long long *block;

    if (size > HEAP_SIZE || words > HEAP_SIZE / 8 - heap_used) {
        return NULL;
    }
    block = heap + heap_used;
    heap_used += words;
    block[0] = size;
    return block + 1;
}

void *calloc(size_t count, size_t size)
{
    void *ptr;

    if (size != 0 && count > (size_t) -1 / size) {
        return NULL;
    }
    ptr = malloc(count * size);
    if (ptr != NULL) {
        memset(ptr, 0, count * size);
    }
    return ptr;
}

void *realloc(void *ptr, size_t size)
{
    void *moved;
    size_t old;

    if (ptr == NULL) {
        return malloc(size);
    }
    old = (size_t) ((unsigned long long *) ptr)[-1];
    moved = malloc(size);
    if (moved != NULL) {
        memcpy(moved, ptr, old < size ? old : size);
    }
    return moved;
}

void free(void *ptr)
{
    (void) ptr;
}

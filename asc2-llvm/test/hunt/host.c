/*
 * What the programs of the hunt need on the computer that runs the tests,
 * built for i386 with no C library, because many 64-bit computers have no
 * 32-bit C library: the entry `_start`, `put_char` and `halt` by Linux's system
 * calls through `int 0x80`, the memory functions, and the division of 64-bit
 * numbers that GCC calls in libgcc.
 */

#include <stddef.h>
#include <string.h>

#define SYS_EXIT 1
#define SYS_WRITE 4

int main(void);

static char out_buffer[4096];
static int out_count;

/* Linux on i386: the call's number in eax, its arguments in ebx, ecx, edx. */
static int system_call(int number, int a, int b, int c)
{
    int result;

    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "b"(a), "c"(b), "d"(c)
                     : "memory");
    return result;
}

static void flush(void)
{
    int done = 0;

    while (done < out_count) {
        int written = system_call(SYS_WRITE, 1, (int) (out_buffer + done), out_count - done);
        if (written <= 0) {
            break;
        }
        done += written;
    }
    out_count = 0;
}

void put_char(int c)
{
    if (out_count == sizeof(out_buffer)) {
        flush();
    }
    out_buffer[out_count++] = (char) c;
}

// The end of the program; the status is the exit code of the process.
void halt(int status)
{
    flush();
    system_call(SYS_EXIT, status, 0, 0);
    __builtin_unreachable();
}

/* The kernel enters with `esp` at `argc`, not aligned as for a call. */
__attribute__((force_align_arg_pointer)) void _start(void)
{
    halt(main());
}

/* Memory */

void *memcpy(void *dest, const void *src, size_t size)
{
    char *d = dest;
    const char *s = src;

    while (size-- > 0) {
        *d++ = *s++;
    }
    return dest;
}

void *memmove(void *dest, const void *src, size_t size)
{
    char *d = dest;
    const char *s = src;

    if (d < s) {
        return memcpy(dest, src, size);
    }
    while (size-- > 0) {
        d[size] = s[size];
    }
    return dest;
}

void *memset(void *dest, int c, size_t size)
{
    char *d = dest;

    while (size-- > 0) {
        *d++ = (char) c;
    }
    return dest;
}

/* Division of 64-bit numbers */

/*
 * Long division, one bit of the quotient at a time; `*rem` gets the rest.
 * GCC calls it when a function needs both the quotient and the rest.
 */
unsigned long long __udivmoddi4(unsigned long long n, unsigned long long d,
                                unsigned long long *rem)
{
    unsigned long long q = 0, r = 0;

    for (int bit = 63; bit >= 0; --bit) {
        r = r << 1 | (n >> bit & 1);
        if (r >= d) {
            r -= d;
            q |= 1ULL << bit;
        }
    }
    *rem = r;
    return q;
}

/* The quotient rounds toward zero, and the rest has the sign of `n`. */
long long __divmoddi4(long long n, long long d, long long *rem)
{
    unsigned long long un = n < 0 ? 0 - (unsigned long long) n : (unsigned long long) n;
    unsigned long long ud = d < 0 ? 0 - (unsigned long long) d : (unsigned long long) d;
    unsigned long long r, q = __udivmoddi4(un, ud, &r);

    *rem = (long long) (n < 0 ? 0 - r : r);
    return (long long) ((n < 0) != (d < 0) ? 0 - q : q);
}

unsigned long long __udivdi3(unsigned long long n, unsigned long long d)
{
    unsigned long long r;

    return __udivmoddi4(n, d, &r);
}

unsigned long long __umoddi3(unsigned long long n, unsigned long long d)
{
    unsigned long long r;

    __udivmoddi4(n, d, &r);
    return r;
}

long long __divdi3(long long n, long long d)
{
    long long r;

    return __divmoddi4(n, d, &r);
}

long long __moddi3(long long n, long long d)
{
    long long r;

    __divmoddi4(n, d, &r);
    return r;
}

/* Counting Bits */

/*
 * GCC calls these for `__builtin_popcount` and `__builtin_clrsbll` on i386,
 * which has no instruction for them; Alm's clang expands them in line. Both
 * count with plain shifts, so the loop cannot become a builtin again.
 */
int __popcountsi2(unsigned int x)
{
    int count = 0;

    for (; x != 0; x >>= 1) {
        count += x & 1;
    }
    return count;
}

int __popcountdi2(unsigned long long x)
{
    return __popcountsi2((unsigned int) x) + __popcountsi2((unsigned int) (x >> 32));
}

// The redundant sign bits: those below the top that equal it.
int __clrsbdi2(long long x)
{
    unsigned long long u = x < 0 ? ~(unsigned long long) x : (unsigned long long) x;
    int count = 0;

    for (int bit = 62; bit >= 0 && (u >> bit & 1) == 0; --bit) {
        ++count;
    }
    return count;
}

int __clrsbsi2(int x)
{
    unsigned int u = x < 0 ? ~(unsigned int) x : (unsigned int) x;
    int count = 0;

    for (int bit = 30; bit >= 0 && (u >> bit & 1) == 0; --bit) {
        ++count;
    }
    return count;
}

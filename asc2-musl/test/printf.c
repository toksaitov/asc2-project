/*
 * printf of every kind: each conversion with its flags, widths, precisions
 * and length modifiers, the return values of snprintf and %n. Every value
 * printed has the same meaning on a 32-bit and a 64-bit machine.
 */

#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void integers(void)
{
    printf("[%d] [%i] [%d] [%d]\n", 0, 42, -42, INT_MIN);
    printf("[%u] [%u] [%o] [%x] [%X]\n", 0u, UINT_MAX, 511u, 0xbeefu, 0xbeefu);
    printf("[%5d] [%-5d] [%05d] [%+d] [% d] [%+d]\n", 42, 42, 42, 42, 42, -42);
    printf("[%.3d] [%8.3d] [%-8.3d|] [%.0d] [%5.0d]\n", 7, 7, 7, 0, 0);
    printf("[%#o] [%#x] [%#X] [%#o] [%#x]\n", 8u, 255u, 255u, 0u, 0u);
    printf("[%*d] [%-*d] [%.*d] [%*.*d]\n", 6, 1, 6, 1, 4, 1, 6, 4, 1);
    printf("[%hhd] [%hhu] [%hd] [%hu]\n", 300, 300, 70000, 70000);
    printf("[%ld] [%lu] [%li]\n", 2147483647L, 4000000000UL, -2147483647L - 1);
    printf("[%lld] [%lld] [%llu] [%llx]\n", LLONG_MAX, LLONG_MIN, ULLONG_MAX,
           0x123456789abcdefULL);
    printf("[%jd] [%ju] [%zu] [%zd] [%td]\n", (intmax_t)-5, (uintmax_t)5,
           (size_t)123, (ptrdiff_t)-123, (ptrdiff_t)77);
    printf("[%" PRId64 "] [%" PRIu32 "] [%" PRIx16 "]\n", (int64_t)-1,
           (uint32_t)4294967295u, (uint16_t)0xfffe);
}

static void characters(void)
{
    printf("[%c] [%3c] [%-3c|] [%%]\n", 'a', 'b', 'c');
    printf("[%s] [%10s] [%-10s|] [%.3s] [%10.3s] [%*s]\n", "text", "text", "text",
           "abcdef", "abcdef", 6, "ab");
    printf("[%s] [%.0s]\n", "", "gone");
    printf("[%p]\n", (void *)0x1234);
}

static void floats(void)
{
    printf("[%f] [%.2f] [%10.3f] [%-10.1f|] [%+.1f] [% .1f] [%010.2f]\n",
           3.14159, 3.14159, -2.5, 2.25, 1.0, 1.0, -1.5);
    printf("[%e] [%.2e] [%E] [%12.4e]\n", 12345.678, 0.000123, 1e100, -6.02e23);
    printf("[%g] [%g] [%g] [%g] [%.3g] [%#g] [%G]\n", 100000.0, 1000000.0,
           0.0001, 0.00001, 3.14159, 1.0, 1e-20);
    printf("[%.0f] [%.0f] [%.0f] [%.0f] [%#.0f]\n", 0.5, 1.5, 2.5, -0.5, 3.0);
    printf("[%a] [%a] [%A] [%.2a]\n", 1.0, -0.5, 3.0, 1.0 / 3.0);
}

static void counts(void)
{
    char buf[16];
    int n1 = 0, n2 = 0;
    int r;

    r = snprintf(buf, sizeof buf, "%s", "a string longer than the buffer");
    printf("snprintf: %d [%s]\n", r, buf);
    r = snprintf(NULL, 0, "%d-%d", 1234, 5678);
    printf("snprintf to nothing: %d\n", r);
    r = snprintf(buf, 1, "abc");
    printf("snprintf of size 1: %d [%s]\n", r, buf);
    printf("abc%n defg%n\n", &n1, &n2);
    printf("%%n: %d %d\n", n1, n2);
    r = printf("%s\n", "the return value of printf");
    printf("printf returned %d\n", r);
    r = sprintf(buf, "%x", 0xabcdu);
    printf("sprintf: %d [%s] %d\n", r, buf, (int)strlen(buf));
}

int main(void)
{
    integers();
    characters();
    floats();
    counts();
    return 0;
}

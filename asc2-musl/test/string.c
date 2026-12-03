/*
 * The string and memory functions, with every alignment and a range of
 * lengths for the copies, and the conversions of strtol and its family.
 * A position is printed as an offset, never as an address.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checksum(const unsigned char *p, size_t n)
{
    unsigned sum = 0;

    for (size_t i = 0; i < n; i++)
        sum = sum * 31 + p[i];
    return sum;
}

static int offset(const char *base, const char *p)
{
    return p == NULL ? -1 : (int)(p - base);
}

static void strings(void)
{
    char buf[64];
    const char *s = "the quick brown fox jumps over the lazy dog";

    printf("strlen %d\n", (int)strlen(s));
    strcpy(buf, "abc");
    strcat(buf, "def");
    printf("strcpy and strcat [%s]\n", buf);
    memset(buf, 'x', sizeof buf);
    strncpy(buf, "ab", 5);
    printf("strncpy pads: %d %d %d %c\n", buf[2], buf[3], buf[4], buf[5]);
    printf("strcmp %d %d %d\n", strcmp("abc", "abd") < 0, strcmp("abc", "abc"),
           strcmp("b", "abc") > 0);
    printf("strncmp %d %d\n", strncmp("abcx", "abcy", 3), strncmp("abcx", "abcy", 4) < 0);
    printf("strchr %d, strrchr %d, strchr of 0 %d, missing %d\n",
           offset(s, strchr(s, 'o')), offset(s, strrchr(s, 'o')),
           offset(s, strchr(s, '\0')), offset(s, strchr(s, '!')));
    printf("strstr %d %d %d\n", offset(s, strstr(s, "fox")), offset(s, strstr(s, "")),
           offset(s, strstr(s, "cat")));
    printf("strspn %d, strcspn %d, strpbrk %d\n", (int)strspn(s, "eht "),
           (int)strcspn(s, "qz"), offset(s, strpbrk(s, "xyz")));

    char words[] = "one, two,,three ,four";
    int n = 0;
    for (char *w = strtok(words, ", "); w != NULL; w = strtok(NULL, ", "))
        printf("%s[%s]", n++ ? " " : "strtok ", w);
    printf("\n");

    char *copy = strdup(s);
    char *part = strndup(s, 9);
    printf("strdup %d [%s]\n", strcmp(copy, s) == 0, part);
    free(copy);
    free(part);

    strcpy(buf, "Mixed Case 123");
    for (char *p = buf; *p; p++)
        *p = toupper((unsigned char)*p);
    printf("toupper [%s]\n", buf);
}

static void memory(void)
{
    static unsigned char src[300], dst[300];
    unsigned sum = 0;

    for (int i = 0; i < 300; i++)
        src[i] = (unsigned char)(i * 37 + 11);

    /* Every source and destination alignment and lengths up to 70. */
    for (int from = 0; from < 4; from++) {
        for (int to = 0; to < 4; to++) {
            for (int len = 0; len <= 70; len++) {
                memset(dst, 0xee, sizeof dst);
                memcpy(dst + to, src + from, len);
                if (memcmp(dst + to, src + from, len) != 0 || dst[to + len] != 0xee)
                    printf("memcpy wrong: from %d to %d len %d\n", from, to, len);
                sum = sum * 7 + checksum(dst, 80);
            }
        }
    }
    printf("memcpy checksum %u\n", sum);

    memcpy(dst, src, 300);
    memmove(dst + 5, dst, 200);
    printf("memmove up %u\n", checksum(dst, 300));
    memcpy(dst, src, 300);
    memmove(dst, dst + 7, 200);
    printf("memmove down %u\n", checksum(dst, 300));

    memset(dst, 0, sizeof dst);
    memset(dst + 3, 0x5a, 101);
    printf("memset %u %d %d\n", checksum(dst, 300), dst[2], dst[103]);
    printf("memcmp %d %d\n", memcmp(src, src, 300), memcmp("ab\x80", "ab\x01", 3) > 0);
    printf("memchr %d %d\n", offset((char *)src, memchr(src, src[123], 300)),
           offset((char *)src, memchr(src, 0x100 + src[5], 300)));
}

static void numbers(void)
{
    char *end;

    printf("strtol %ld %ld %ld %ld\n", strtol("  -1234xyz", &end, 10),
           strtol("0x1f", NULL, 16), strtol("0x1f", NULL, 0), strtol("777", NULL, 8));
    printf("strtol stops at [%s]\n", end);
    printf("strtol of base 36 %ld, of 2 %ld\n", strtol("zz", NULL, 36),
           strtol("101101", NULL, 2));
    printf("strtoul %lu, strtoll %lld, strtoull %llu\n", strtoul("4000000000", NULL, 10),
           strtoll("-9223372036854775808", NULL, 10),
           strtoull("18446744073709551615", NULL, 10));
    printf("strtol of too much %ld\n", strtol("99999999999999999999", NULL, 10) > 0
                                           ? 1L : -1L);
    printf("atoi %d %d\n", atoi("  42 apples"), atoi("-0"));
}

int main(void)
{
    strings();
    memory();
    numbers();
    return 0;
}

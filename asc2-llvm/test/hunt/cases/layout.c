/*
 * layout.c: a `long long` after an `int` in a struct is at offset 8, on Alm
 * and on the host, so a union that writes the one through a struct and
 * reads it back as a whole prints the same on both. Reduced from csmith's
 * seed 10598, whose reference put the member at offset 4, as i386 does
 * without `-malign-double`, and printed another checksum than Alm.
 */

#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

struct s3 {
    uint32_t f0;
    uint64_t f1;
};

union u8 {
    uint64_t f0[2];
    struct s3 f1;
};

// A volatile value keeps the compiler from folding the union at build time.
static volatile uint64_t seed = 0x0123456789abcdefULL;

int main(void)
{
    union u8 u = { { 0, 0 } };

    u.f1.f0 = 0x11111111;
    u.f1.f1 = seed;
    printf("%u %u %u %08x %08x\n", (unsigned)offsetof(struct s3, f1),
           (unsigned)sizeof(struct s3), (unsigned)_Alignof(struct s3),
           (unsigned)(u.f0[1] >> 32), (unsigned)u.f0[1]);
    return 0;
}

/*
 * 64-bit arithmetic, which Alm does in its runtime library: division and
 * remainder with and without a sign, products, and shifts by counts that
 * are not constants, on edge values and on 2000 random pairs.
 */

#include <stdint.h>
#include <stdio.h>

static uint64_t seed = 12345;

/* The generator of Knuth's MMIX, with 64-bit products of its own. */
static uint64_t next(void)
{
    seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
    return seed;
}

static const int64_t edges[] = {
    0, 1, -1, 2, -2, 3, 7, -7, 10, 1000000007, -1000000007, 0x7fffffff,
    -0x7fffffffLL - 1, 0x80000000LL, 0xffffffffLL, 0x100000000LL,
    0x123456789abcdefLL, -0x123456789abcdefLL, INT64_MAX, INT64_MIN + 1
};

#define EDGES ((int)(sizeof edges / sizeof edges[0]))

int main(void)
{
    uint64_t sum = 0;

    for (int i = 0; i < EDGES; i++) {
        for (int j = 0; j < EDGES; j++) {
            int64_t a = edges[i], b = edges[j];
            uint64_t ua = (uint64_t)a, ub = (uint64_t)b;

            if (b == 0)
                continue;
            sum = sum * 31 + (uint64_t)(a / b);
            sum = sum * 31 + (uint64_t)(a % b);
            sum = sum * 31 + ua / ub;
            sum = sum * 31 + ua % ub;
            sum = sum * 31 + ua * ub;
        }
    }
    printf("edges: %016llx\n", (unsigned long long)sum);

    printf("%lld %lld %lld %lld\n", (long long)(edges[12] / 3), (long long)(edges[12] % 3),
           (long long)(INT64_MAX / -7), (long long)(INT64_MAX % -7));
    printf("%llu %llu\n", (unsigned long long)(UINT64_MAX / 10),
           (unsigned long long)(UINT64_MAX % 10));
    printf("%lld %lld\n", (long long)(-0x123456789abcdefLL / 1000),
           (long long)(-0x123456789abcdefLL % 1000));

    sum = 0;
    for (int i = 0; i < 2000; i++) {
        uint64_t a = next(), b = next();
        int shift = (int)(next() % 64);

        /* Divisors of every size: from one bit to all 64. */
        b >>= next() % 64;
        if (b == 0)
            b = 1;
        sum = sum * 31 + a / b;
        sum = sum * 31 + a % b;
        sum = sum * 31 + (uint64_t)((int64_t)a / (int64_t)b);
        sum = sum * 31 + (uint64_t)((int64_t)a % (int64_t)b);
        sum = sum * 31 + (a << shift);
        sum = sum * 31 + (a >> shift);
        sum = sum * 31 + (uint64_t)((int64_t)a >> shift);
        sum = sum * 31 + (uint64_t)(uint32_t)a * (uint32_t)b;
    }
    printf("random: %016llx\n", (unsigned long long)sum);
    return 0;
}

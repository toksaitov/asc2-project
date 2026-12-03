/*
 * A torture of malloc: 512 slots, 20000 random steps of malloc, calloc,
 * realloc and free, small blocks and large ones that the library maps with
 * mmap. Each block is filled with a pattern of its slot and its size and
 * checked before it changes; the output names no address.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 512
#define STEPS 20000

static unsigned seed = 1;

/* The generator of the C standard's example, the same on every machine. */
static unsigned next(void)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16) & 0x7fff;
}

static unsigned char *block[SLOTS];
static size_t length[SLOTS];
static int errors;

static unsigned char pattern(int slot, size_t i)
{
    return (unsigned char)(slot * 7 + i * 13 + 1);
}

static void fill(int slot, size_t from)
{
    for (size_t i = from; i < length[slot]; i++)
        block[slot][i] = pattern(slot, i);
}

static void check(int slot, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (block[slot][i] != pattern(slot, i)) {
            printf("slot %d: byte %d of %d is wrong\n", slot, (int)i, (int)n);
            errors++;
            return;
        }
    }
}

/* Mostly small blocks, one in 64 from 64 KB to 128 KB. */
static size_t random_size(void)
{
    if (next() % 64 == 0)
        return 65536 + next() * 2;
    return 1 + next() % 2048;
}

int main(void)
{
    int mallocs = 0, callocs = 0, reallocs = 0, frees = 0;
    unsigned long long total = 0;

    for (int step = 0; step < STEPS; step++) {
        int slot = next() % SLOTS;
        size_t n = random_size();

        if (block[slot] == NULL) {
            if (next() % 4 == 0) {
                block[slot] = calloc(n, 1);
                for (size_t i = 0; block[slot] != NULL && i < n; i++) {
                    if (block[slot][i] != 0) {
                        printf("calloc: byte %d of %d is not 0\n", (int)i, (int)n);
                        errors++;
                        break;
                    }
                }
                callocs++;
            } else {
                block[slot] = malloc(n);
                mallocs++;
            }
            if (block[slot] == NULL) {
                printf("out of memory at step %d for %d bytes\n", step, (int)n);
                return 1;
            }
            length[slot] = n;
            fill(slot, 0);
            total += n;
        } else if (next() % 3 == 0) {
            unsigned char *p = realloc(block[slot], n);

            if (p == NULL) {
                printf("realloc failed at step %d for %d bytes\n", step, (int)n);
                return 1;
            }
            block[slot] = p;
            check(slot, n < length[slot] ? n : length[slot]);
            size_t old = length[slot];
            length[slot] = n;
            fill(slot, n < old ? n : old);
            reallocs++;
            total += n;
        } else {
            check(slot, length[slot]);
            free(block[slot]);
            block[slot] = NULL;
            length[slot] = 0;
            frees++;
        }
    }

    for (int slot = 0; slot < SLOTS; slot++) {
        if (block[slot] != NULL) {
            check(slot, length[slot]);
            free(block[slot]);
            frees++;
        }
    }

    void *zero = malloc(0);
    printf("malloc(0) is %s\n", zero != NULL ? "not NULL" : "NULL");
    free(zero);

    printf("malloc %d, calloc %d, realloc %d, free %d, %llu bytes asked\n",
           mallocs, callocs, reallocs, frees, total);
    printf("%d errors\n", errors);
    return errors != 0;
}

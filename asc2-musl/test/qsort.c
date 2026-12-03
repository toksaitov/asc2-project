/*
 * qsort on arrays of numbers in random, sorted, reversed and constant order,
 * on strings and on structures, and bsearch in the sorted result. The
 * structures sort by two fields, so the result is one order whatever the
 * algorithm.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 5000

static unsigned seed = 7;

static unsigned next(void)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16) & 0x7fff;
}

static int compare_int(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;

    return (x > y) - (x < y);
}

static int compare_string(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

struct pair
{
    int key;
    int order;
};

static int compare_key(const void *a, const void *b)
{
    const struct pair *x = a, *y = b;

    return (x->key > y->key) - (x->key < y->key);
}

/* By key, and by the original order among equal keys. */
static int compare_pair(const void *a, const void *b)
{
    const struct pair *x = a, *y = b;

    if (x->key != y->key)
        return (x->key > y->key) - (x->key < y->key);
    return (x->order > y->order) - (x->order < y->order);
}

static int numbers[N];

static void sort_numbers(const char *name)
{
    unsigned long long sum = 0;
    int sorted = 1;

    qsort(numbers, N, sizeof numbers[0], compare_int);
    for (int i = 0; i < N; i++) {
        if (i > 0 && numbers[i - 1] > numbers[i])
            sorted = 0;
        sum = sum * 31 + (unsigned)numbers[i];
    }
    printf("%-9s %s, first %d, last %d, sum %llu\n", name,
           sorted ? "sorted" : "NOT SORTED", numbers[0], numbers[N - 1], sum);
}

int main(void)
{
    for (int i = 0; i < N; i++) {
        unsigned high = next();

        numbers[i] = (int)(high << 15 | next()) - (1 << 29);
    }
    sort_numbers("random");
    sort_numbers("sorted");
    for (int i = 0; i < N; i++)
        numbers[i] = N - i;
    sort_numbers("reversed");
    for (int i = 0; i < N; i++)
        numbers[i] = 42;
    sort_numbers("constant");
    for (int i = 0; i < N; i++)
        numbers[i] = next() % 10;
    sort_numbers("few");

    static char text[N][8];
    static char *words[N];

    for (int i = 0; i < N; i++) {
        int n = 1 + next() % 6;

        for (int j = 0; j < n; j++)
            text[i][j] = 'a' + next() % 26;
        text[i][n] = '\0';
        words[i] = text[i];
    }
    qsort(words, N, sizeof words[0], compare_string);
    int in_order = 1;
    for (int i = 1; i < N; i++)
        if (strcmp(words[i - 1], words[i]) > 0)
            in_order = 0;
    printf("strings   %s, first %s, middle %s, last %s\n",
           in_order ? "sorted" : "NOT SORTED", words[0], words[N / 2], words[N - 1]);

    static struct pair pairs[N];

    for (int i = 0; i < N; i++) {
        pairs[i].key = next() % 100;
        pairs[i].order = i;
    }
    qsort(pairs, N, sizeof pairs[0], compare_pair);
    unsigned long long sum = 0;
    for (int i = 0; i < N; i++)
        sum = sum * 31 + (unsigned)(pairs[i].key * N + pairs[i].order);
    printf("pairs     first (%d %d), last (%d %d), sum %llu\n", pairs[0].key,
           pairs[0].order, pairs[N - 1].key, pairs[N - 1].order, sum);

    int found = 0, missing = 0;
    for (int key = -1; key <= 101; key++) {
        struct pair probe = { key, 0 };
        struct pair *p = bsearch(&probe, pairs, N, sizeof pairs[0], compare_key);

        if (p != NULL)
            found++;
        else
            missing++;
    }
    printf("bsearch   %d found, %d missing\n", found, missing);
    return 0;
}

/*
    The program of the LLDB sessions of session.sh, built by clang at -O0
    and at -O2 with -g.

    `main` calls `outer`, `outer` calls `middle`, and `middle` calls `scale`:
    three frames above the innermost one, each with its call frame
    information. `middle` keeps a structure and an array in its frame and
    passes their addresses on, so at -O2 they stay in memory where the
    session reads them. `mirror` returns a structure through the place that
    its caller passes. `relay`, in chain.c, has no call frame information,
    and `leaf`, in leaf.s, has neither that nor a frame. `wide` returns a
    64-bit result whose high word is not zero.

    The input comes from a `volatile` variable, so that clang at -O2 does not
    compute the results while it compiles; `noinline` keeps each function a
    frame of its own. `main` returns 0 when the results are the expected
    ones.
*/

struct point
{
    int x;
    int y;
};

volatile int seed = 4;

int relay(int (*function)(int), int value);
int leaf(int value);

__attribute__((noinline)) int scale(const struct point *p, const int *values)
{
    int sum = p->x * values[2] + p->y;

    return sum;
}

__attribute__((noinline)) int middle(int k)
{
    struct point p = { k, k + 1 };
    int values[4] = { k, 2 * k, 3 * k, 4 * k };
    int total;

    total = scale(&p, values);
    return total + values[3];
}

__attribute__((noinline)) int outer(int n)
{
    int k = n + 1;

    return middle(k) + 1;
}

__attribute__((noinline)) struct point mirror(struct point p)
{
    struct point q = { p.y, p.x };

    return q;
}

__attribute__((noinline)) int twice(int value)
{
    return 2 * value;
}

__attribute__((noinline)) long long wide(int value)
{
    return (long long)value << 32 | 3;
}

int main(void)
{
    struct point p = { seed - 1, seed + 3 };
    struct point q;
    int a;
    int b;
    int c;
    long long w;

    a = outer(seed);
    q = mirror(p);
    b = relay(twice, a);
    c = leaf(b);
    w = wide(seed);
    return a == 102 && q.x == 7 && q.y == 3 && b == 205 && c == 411 &&
        w == 0x400000003 ? 0 : 1;
}

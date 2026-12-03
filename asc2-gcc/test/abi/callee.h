/* The functions that every compiler defines, under the prefix that SELF
   gives. They use only what the first patterns of GCC's port compile:
   moves, loads, adds, subtracts, compares of int, and calls.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

// The arguments are 1 to 8 in order
int SELF(eight)(int a, int b, int c, int d, int e, int f, int g, int h)
{
    return a == 1 && b == 2 && c == 3 && d == 4 && e == 5 && f == 6 &&
           g == 7 && h == 8;
}

// The sum of the n ints after n
int SELF(vsum)(int n, ...)
{
    va_list ap;
    int s;

    s = 0;
    va_start(ap, n);
    while (n > 0) {
        s = s + va_arg(ap, int);
        n = n - 1;
    }
    va_end(ap);
    return s;
}

// The k-th of the long longs after k
long long SELF(vpick)(int k, ...)
{
    va_list ap;
    long long x;

    x = 0;
    va_start(ap, k);
    while (k > 0) {
        x = va_arg(ap, long long);
        k = k - 1;
    }
    va_end(ap);
    return x;
}

// An int, a long long and a structure, all after the dots
int SELF(vmix)(int n, ...)
{
    va_list ap;
    int a;
    long long b;
    struct pair p;

    va_start(ap, n);
    a = va_arg(ap, int);
    b = va_arg(ap, long long);
    p = va_arg(ap, struct pair);
    va_end(ap);
    return n == 3 && a == 5 && b == LL1 && p.a == 6 && p.b == 7;
}

struct pair SELF(swap)(struct pair p)
{
    struct pair r;

    r.a = p.b;
    r.b = p.a;
    return r;
}

// The words in reverse order, each plus k
struct big SELF(rev)(int k, struct big b)
{
    struct big r;

    r.v[0] = b.v[8] + k;
    r.v[1] = b.v[7] + k;
    r.v[2] = b.v[6] + k;
    r.v[3] = b.v[5] + k;
    r.v[4] = b.v[4] + k;
    r.v[5] = b.v[3] + k;
    r.v[6] = b.v[2] + k;
    r.v[7] = b.v[1] + k;
    r.v[8] = b.v[0] + k;
    return r;
}

// The bytes turned by one place
struct bytes SELF(turn)(struct bytes b)
{
    struct bytes r;

    r.c[0] = b.c[2];
    r.c[1] = b.c[0];
    r.c[2] = b.c[1];
    return r;
}

struct wide SELF(widen)(int y, struct wide w, int z)
{
    struct wide r;

    r.x = w.x;
    r.y = w.y + y + z;
    return r;
}

struct biggest SELF(bump)(int y, struct biggest b, int z)
{
    struct biggest r;

    r.c = b.c + 1;
    r.x = b.x + y + z;
    return r;
}

long long SELF(pick)(long long a, int k, long long b)
{
    if (k == 1)
        return a;
    return b;
}

/* The second byte or halfword of p. The result is extended to 32 bits by
   the callee, by its sign or with zeros, and the caller uses all 32. */
signed char SELF(sbyte)(const signed char *p)
{
    return p[1];
}

unsigned char SELF(ubyte)(const unsigned char *p)
{
    return p[1];
}

short SELF(shalf)(const short *p)
{
    return p[1];
}

unsigned short SELF(uhalf)(const unsigned short *p)
{
    return p[1];
}

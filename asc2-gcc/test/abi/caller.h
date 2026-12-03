/* CHECK calls each function of callee.h under the prefix that PEER gives,
   and returns 0, or the number of the first call that has failed.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int CHECK(void)
{
    static struct big b = { { 0, 1, 2, 3, 4, 5, 6, 7, 8 } };
    // Each second element has its top bit set
    static const signed char sb[] = { 1, -128 };
    static const unsigned char ub[] = { 1, 200 };
    static const short sh[] = { 1, -30000 };
    static const unsigned short uh[] = { 1, 60000 };
    int (*f)(int, ...);
    struct pair p, q;
    struct big r;
    struct bytes s;
    struct wide w, x;
    struct biggest m, n;
    // The three bytes are read as one word, whose top byte stays 0
    union {
        struct bytes b;
        int w;
    } u;

    if (PEER(eight)(1, 2, 3, 4, 5, 6, 7, 8) != 1)
        return 1;
    if (PEER(vsum)(4, 10, 20, 30, 40) != 100)
        return 2;
    if (PEER(vpick)(2, LL1, LL2, LL3) != LL2 ||
        PEER(vpick)(3, LL1, LL2, LL3) != LL3)
        return 3;
    p.a = 6;
    p.b = 7;
    if (PEER(vmix)(3, 5, LL1, p) != 1)
        return 4;
    q = PEER(swap)(p);
    if (q.a != 7 || q.b != 6)
        return 5;
    r = PEER(rev)(100, b);
    if (r.v[0] != 108 || r.v[4] != 104 || r.v[8] != 100)
        return 6;
    s.c[0] = 1;
    s.c[1] = 2;
    s.c[2] = 3;
    u.w = 0;
    u.b = PEER(turn)(s);
    if (u.w != 0x020103)
        return 7;
    w.x = LL2;
    w.y = 1;
    x = PEER(widen)(2, w, 3);
    if (x.x != LL2 || x.y != 6)
        return 8;
    if (PEER(pick)(LL1, 1, LL2) != LL1 || PEER(pick)(LL1, 2, LL2) != LL2)
        return 9;
    // A call through a pointer
    f = PEER(vsum);
    if (f(2, 1, 2) != 3)
        return 10;
    // A char and a short come back extended to 32 bits
    if (PEER(sbyte)(sb) != -128 || PEER(ubyte)(ub) != 200)
        return 11;
    if (PEER(shalf)(sh) != -30000 || PEER(uhalf)(uh) != 60000)
        return 12;
    // __attribute__((aligned)) with no number aligns to 4 in each compiler,
    // as __BIGGEST_ALIGNMENT__ of GCC and clang says; TinyCC lacks it
#ifdef __BIGGEST_ALIGNMENT__
    if (__BIGGEST_ALIGNMENT__ != 4)
        return 13;
#endif
    if (sizeof(struct biggest) != 8)
        return 13;
    m.c = 5;
    m.x = 40;
    n = PEER(bump)(1, m, 2);
    if (n.c != 6 || n.x != 43)
        return 14;
    return 0;
}

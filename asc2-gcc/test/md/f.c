/* One small function for each pattern of alm.md. run.sh compiles this
   file on its own, so that GCC cannot fold a call from main.c, and once
   more with the host's compiler to get the values main.c expects.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

/* Constants */

int c_small(void) { return -5; }
int c_big(void) { return 0x12345678; }
unsigned c_high(void) { return 0x89abcdefu; }

/* Loads and stores of 8, 16 and 32 bits */

int ld_s8(const signed char *p) { return p[1]; }
int ld_u8(const unsigned char *p) { return p[1]; }
int ld_s16(const short *p) { return p[1]; }
int ld_u16(const unsigned short *p) { return p[1]; }
int ld_32(const int *p) { return p[1]; }
void st_8(signed char *p, int x) { p[1] = x; }
void st_16(short *p, int x) { p[1] = x; }
void st_32(int *p, int x) { p[1] = x; }

/* Extensions of a value in a register */

int ext_s8(int a, int b) { return (signed char)(a + b); }
int ext_u8(int a, int b) { return (unsigned char)(a + b); }
int ext_s16(int a, int b) { return (short)(a + b); }
int ext_u16(int a, int b) { return (unsigned short)(a + b); }

/* Arithmetic */

int add(int a, int b) { return a + b; }
int add_imm(int a) { return a + 1000; }
int sub(int a, int b) { return a - b; }
int neg(int a) { return -a; }
int mul(int a, int b) { return a * b; }
int mul_imm(int a) { return a * 100; }
int sdiv(int a, int b) { return a / b; }
unsigned udiv(unsigned a, unsigned b) { return a / b; }
int smod(int a, int b) { return a % b; }

/* 64-bit arithmetic: a carry chain of add and adc, and of sub and sbb */

unsigned long long add64(unsigned long long a, unsigned long long b)
{
    return a + b;
}

unsigned long long sub64(unsigned long long a, unsigned long long b)
{
    return a - b;
}

long long neg64(long long a) { return -a; }
long long mul64(long long a, long long b) { return a * b; }
long long div64(long long a, long long b) { return a / b; }

/* Three words added in a row keep the carry from one add to the next */
unsigned long long sum3_64(unsigned long long a, unsigned long long b,
                           unsigned long long c)
{
    return a + b + c;
}

/* Logic, shifts and counts */

int and(int a, int b) { return a & b; }
int and_imm(int a) { return a & 0x0ff0; }
int or(int a, int b) { return a | b; }
int xor(int a, int b) { return a ^ b; }
int not(int a) { return ~a; }
int shl(int a, int n) { return a << n; }
int sar(int a, int n) { return a >> n; }
unsigned shr(unsigned a, int n) { return a >> n; }
int shl_imm(int a) { return a << 7; }
int sar_imm(int a) { return a >> 9; }
unsigned shr_imm(unsigned a) { return a >> 31; }
int popcnt(unsigned a) { return __builtin_popcount(a); }

/* Compare and branch, signed and unsigned, on every condition */

int br_eq(int a, int b) { if (a == b) return 7; return 9; }
int br_ne(int a, int b) { if (a != b) return 7; return 9; }
int br_lt(int a, int b) { if (a < b) return 7; return 9; }
int br_le(int a, int b) { if (a <= b) return 7; return 9; }
int br_gt(int a, int b) { if (a > b) return 7; return 9; }
int br_ge(int a, int b) { if (a >= b) return 7; return 9; }
int br_b(unsigned a, unsigned b) { if (a < b) return 7; return 9; }
int br_be(unsigned a, unsigned b) { if (a <= b) return 7; return 9; }
int br_a(unsigned a, unsigned b) { if (a > b) return 7; return 9; }
int br_ae(unsigned a, unsigned b) { if (a >= b) return 7; return 9; }
int br_imm(int a) { if (a < -300) return 7; return 9; }
int br_lt64(long long a, long long b) { if (a < b) return 7; return 9; }

/* Set by comparison */

int set_eq(int a, int b) { return a == b; }
int set_ne(int a, int b) { return a != b; }
int set_lt(int a, int b) { return a < b; }
int set_le(int a, int b) { return a <= b; }
int set_gt(int a, int b) { return a > b; }
int set_ge(int a, int b) { return a >= b; }
int set_b(unsigned a, unsigned b) { return a < b; }
int set_be(unsigned a, unsigned b) { return a <= b; }
int set_a(unsigned a, unsigned b) { return a > b; }
int set_ae(unsigned a, unsigned b) { return a >= b; }

/* A compare whose branch comes after arithmetic that changes the flags */
int cmp_clobber(int a, int b, int c, int d)
{
    int s = c + d;
    int t = (c ^ d) << 3;

    if (a < b)
        return s - t;
    return s + t;
}

/* A compare of two values that live across calls among more such values
   than the four registers a call keeps, r4 to r7. p and q are used by the
   compare alone, so they are the ones spilled to the frame and reloaded
   for it; id stays a call at -O2 */
__attribute__((noinline)) int id(int a) { return a; }

int cmp_spill(int a, int b, int c, int d)
{
    int p = id(a), q = id(b);
    int x0 = id(c), x1 = id(d), x2 = id(c + d), x3 = id(c - d);
    int r = id(x0 ^ x1) + id(x2 ^ x3);

    r += x0 * x1 + x2 * x3;
    if (p < q)
        return r + x0 + x1 + x2 + x3;
    return r - x0 - x1 - x2 - x3;
}

/* Jumps, jump tables and calls */

int jump_table(int i, int a)
{
    switch (i) {
    case 0: return a * 3;
    case 1: return a + 7;
    case 2: return a ^ 0x55;
    case 3: return a << 2;
    case 4: return a - 100;
    case 5: return a | 1;
    case 6: return a & 6;
    case 7: return ~a;
    default: return 0;
    }
}

int indirect_jump(int i)
{
    static void *const target[] = { &&one, &&two, &&three };

    goto *target[i];
one:
    return 11;
two:
    return 22;
three:
    return 33;
}

int direct_call(int a) { return id(a) + 1; }
int indirect_call(int (*f)(int), int a) { return f(a) + 1; }

/* Branches across 132,096 bytes of code, beyond the 128 KB that a jump
   reaches, which take the long form: a jump through lr, and for a
   conditional one a jump over it. The body of the loop is 33,024 nops of
   inline assembly, whose length GCC counts as one instruction each, and
   an increment of *p. At -O0 the loop is entered by an unconditional jump
   to its test, and at -O2 by a jump past it when n is 0.  */

#define NOP1 __asm__ volatile ("nop");
#define NOP2 NOP1 NOP1
#define NOP4 NOP2 NOP2
#define NOP8 NOP4 NOP4
#define NOP16 NOP8 NOP8
#define NOP32 NOP16 NOP16
#define NOP64 NOP32 NOP32
#define NOP128 NOP64 NOP64
#define NOP256 NOP128 NOP128
#define NOP512 NOP256 NOP256
#define NOP1024 NOP512 NOP512
#define NOP2048 NOP1024 NOP1024
#define NOP4096 NOP2048 NOP2048
#define NOP8192 NOP4096 NOP4096
#define NOP16384 NOP8192 NOP8192
#define NOP32768 NOP16384 NOP16384

int far_loop(int n, volatile int *p)
{
    int i;

    for (i = 0; i < n; i++) {
        NOP32768 NOP256
        *p = *p + 1;
    }
    return i;
}

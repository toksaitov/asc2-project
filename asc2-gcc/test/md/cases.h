/* The checks of the test, shared by main.c, which runs them on Alm, and
   expect.c, which runs them on the host. Each X() is one check: a call
   to a function of f.c, whose value is compared as a long long.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int c_small(void);
int c_big(void);
unsigned c_high(void);
int ld_s8(const signed char *p);
int ld_u8(const unsigned char *p);
int ld_s16(const short *p);
int ld_u16(const unsigned short *p);
int ld_32(const int *p);
void st_8(signed char *p, int x);
void st_16(short *p, int x);
void st_32(int *p, int x);
int ext_s8(int a, int b);
int ext_u8(int a, int b);
int ext_s16(int a, int b);
int ext_u16(int a, int b);
int add(int a, int b);
int add_imm(int a);
int sub(int a, int b);
int neg(int a);
int mul(int a, int b);
int mul_imm(int a);
int sdiv(int a, int b);
unsigned udiv(unsigned a, unsigned b);
int smod(int a, int b);
unsigned long long add64(unsigned long long a, unsigned long long b);
unsigned long long sub64(unsigned long long a, unsigned long long b);
long long neg64(long long a);
long long mul64(long long a, long long b);
long long div64(long long a, long long b);
unsigned long long sum3_64(unsigned long long a, unsigned long long b,
                           unsigned long long c);
int and(int a, int b);
int and_imm(int a);
int or(int a, int b);
int xor(int a, int b);
int not(int a);
int shl(int a, int n);
int sar(int a, int n);
unsigned shr(unsigned a, int n);
int shl_imm(int a);
int sar_imm(int a);
unsigned shr_imm(unsigned a);
int popcnt(unsigned a);
int br_eq(int a, int b);
int br_ne(int a, int b);
int br_lt(int a, int b);
int br_le(int a, int b);
int br_gt(int a, int b);
int br_ge(int a, int b);
int br_b(unsigned a, unsigned b);
int br_be(unsigned a, unsigned b);
int br_a(unsigned a, unsigned b);
int br_ae(unsigned a, unsigned b);
int br_imm(int a);
int br_lt64(long long a, long long b);
int set_eq(int a, int b);
int set_ne(int a, int b);
int set_lt(int a, int b);
int set_le(int a, int b);
int set_gt(int a, int b);
int set_ge(int a, int b);
int set_b(unsigned a, unsigned b);
int set_be(unsigned a, unsigned b);
int set_a(unsigned a, unsigned b);
int set_ae(unsigned a, unsigned b);
int cmp_clobber(int a, int b, int c, int d);
int id(int a);
int cmp_spill(int a, int b, int c, int d);
int jump_table(int i, int a);
int indirect_jump(int i);
int direct_call(int a);
int indirect_call(int (*f)(int), int a);
int far_loop(int n, volatile int *p);

static const signed char s8[] = { 1, -100 };
static const unsigned char u8[] = { 1, 200 };
static const short s16[] = { 1, -30000 };
static const unsigned short u16[] = { 1, 60000 };
static const int w32[] = { 1, -123456789 };
// Signed, so that 0x1ab stored is -85 on a host of either char
static signed char b8[2];
static short b16[2];
static int b32[2];

/* A compare on the pairs that tell less, equal and greater apart, and
   signed from unsigned */
#define PAIRS(f) X(f(1, 2)) X(f(2, 2)) X(f(3, 2)) X(f(-1, 1)) X(f(1, -1))

#define CASES                                                           \
    X(c_small()) X(c_big()) X(c_high())                                 \
    X(ld_s8(s8)) X(ld_u8(u8)) X(ld_s16(s16)) X(ld_u16(u16))             \
    X(ld_32(w32))                                                       \
    X((st_8(b8, 0x1ab), b8[1])) X((st_16(b16, 0x18765), b16[1]))        \
    X((st_32(b32, -42), b32[1]))                                        \
    X(ext_s8(0x170, 0x10)) X(ext_u8(0x170, 0x10))                       \
    X(ext_s16(0x17000, 0x1000)) X(ext_u16(0x17000, 0x1000))             \
    X(add(123456, -654321)) X(add_imm(-5)) X(sub(5, 123456))            \
    X(neg(77)) X(neg(-77)) X(mul(-1234, 5678)) X(mul_imm(-31))          \
    X(sdiv(-100, 7)) X(udiv(0xfffffff0u, 3)) X(smod(-100, 7))           \
    X(add64(0x1ffffffffull, 1)) X(add64(0xffffffffffffffffull, 2))      \
    X(sub64(0x100000000ull, 1)) X(sub64(1, 2))                          \
    X(sum3_64(0xffffffffull, 0xffffffffull, 0xfffffffeull))             \
    X(neg64(5)) X(neg64(-0x100000000ll))                                \
    X(mul64(0x123456789ll, -1000)) X(div64(-0x123456789abll, 1000))     \
    X(and(0x5a5a, 0x0ff0)) X(and_imm(0x12345)) X(or(0x5000, 0x0a0a))    \
    X(xor(-1, 0x1234)) X(not(0x1234))                                   \
    X(shl(0x1234, 0)) X(sar(-0x1234, 0)) X(shr(0x80001234u, 0))         \
    X(shl(3, 29)) X(sar(-0x40000000, 30)) X(shr(0x80000000u, 31))       \
    X(shl_imm(3)) X(sar_imm(-0x12345)) X(shr_imm(0x80000000u))          \
    X(popcnt(0)) X(popcnt(0xf0f0f0f1u))                                 \
    PAIRS(br_eq) PAIRS(br_ne) PAIRS(br_lt) PAIRS(br_le)                 \
    PAIRS(br_gt) PAIRS(br_ge) PAIRS(br_b) PAIRS(br_be)                  \
    PAIRS(br_a) PAIRS(br_ae)                                            \
    X(br_imm(-301)) X(br_imm(-300))                                     \
    X(br_lt64(-1, 0)) X(br_lt64(0x100000000ll, 0xffffffffll))           \
    X(br_lt64(0xffffffffll, 0x100000000ll))                             \
    PAIRS(set_eq) PAIRS(set_ne) PAIRS(set_lt) PAIRS(set_le)             \
    PAIRS(set_gt) PAIRS(set_ge) PAIRS(set_b) PAIRS(set_be)              \
    PAIRS(set_a) PAIRS(set_ae)                                          \
    X(cmp_clobber(1, 2, 5, 6)) X(cmp_clobber(2, 1, 5, 6))               \
    X(cmp_spill(1, 2, 5, 6)) X(cmp_spill(2, 1, 5, 6))                   \
    X(jump_table(0, 10)) X(jump_table(1, 10)) X(jump_table(2, 10))      \
    X(jump_table(3, 10)) X(jump_table(4, 10)) X(jump_table(5, 10))      \
    X(jump_table(6, 10)) X(jump_table(7, 10)) X(jump_table(8, 10))      \
    X(jump_table(-1, 10))                                               \
    X(indirect_jump(0)) X(indirect_jump(1)) X(indirect_jump(2))         \
    X(direct_call(41)) X(indirect_call(id, 99))                         \
    X(far_loop(0, b32)) X(far_loop(2, b32)) X(b32[0])

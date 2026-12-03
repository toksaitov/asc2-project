/*
    The program of the sessions of session.sh: three frames with arguments,
    a global, a structure and an array, a loop, functions for GDB to call,
    a structure returned through memory, a function with the name of a
    trap entry of Linux, and the functions of frames.s. clang builds it
    with -g at -O0 and at -O2 into a firmware image with the start file of
    the C suite and frames.s, which parks the CPU when `main` returns 0.
*/

/* A function that the optimizer must keep, so that it has a frame of its
   own and GDB a place to stop at -O2 too */
#define KEEP __attribute__((noinline))

struct point
{
    int x;
    int y;
};

int counter = 7;
struct point origin = { 3, -4 };
int squares[5] = { 0, 1, 4, 9, 16 };

/* The number of turns of the loop of `main`, which the optimizer cannot
   know, so that the loop stays a loop at -O2 */
volatile int turns = 5;

/* The result of `narrow`, which a session replaces with `return` */
int narrowed;

KEEP int inner(int a, int b, int c)
{
    int sum = a + b * 2 + c * 3;

    counter += sum;
    return sum * 2;
}

KEEP int middle(int a, int b)
{
    int r = inner(a, b, a + b);

    return r + 1;
}

KEEP int outer(int n)
{
    struct point p = { n, n + origin.x };

    return middle(p.x, p.y) - p.x;
}

/* For `call` from GDB */
KEEP int weigh(int a, int b, int c)
{
    return a * 100 + b * 10 + c;
}

/* A result narrower than a register, which the ABI extends to 32 bits:
   the caller takes all of `r0` */
KEEP signed char narrow(int x)
{
    return (signed char) (x + 1);
}

/* A structure, which comes back through the place that the caller
   passes, for `finish` and `call` */
KEEP struct point mirror(struct point p)
{
    struct point q = { p.y, p.x };

    return q;
}

/* A 64-bit result, its high word in r1, for `call` */
KEEP long long widen(int high, int low)
{
    return (long long) high << 32 | (unsigned int) low;
}

/* A function with the name of an entry of Linux's traps, which GDB must
   unwind by its call frame information or its prologue, never as a trap */
KEEP int handle_irq(int x)
{
    return x * 3;
}

/* The functions of frames.s */
int seed_registers(void);
int keep_registers(int x);

int main(void)
{
    int total = outer(5);
    struct point m;
    int i;

    for (i = 0; i < turns; i++) {
        total += squares[i];
    }
    narrowed = narrow(5);
    m = mirror(origin);
    total += handle_irq(m.x * 10 + m.y);
    total += keep_registers(7) + seed_registers();
    return total == 499 ? 0 : 1;
}

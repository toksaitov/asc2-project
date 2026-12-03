/*
    The atomic part of the runtime library with interrupts on. An operation
    of `lib/atomic.c` is atomic because it runs between `cli` and `sti`, so
    here the timer raises its request at each instruction of an operation in
    turn, and its handler adds 1 to the same objects as the program does with
    the library. Round d sets the timer to raise its request d instructions
    later, and the next one 65280 or more after that, and calls the
    operation; the handler checks where it was entered, from `cr1`.

    A request raised between `cli` and `sti` must wait for `sti`: the handler
    must never be entered at an address after a `cli` up to its `sti`, and in
    each function a request must have waited for the `sti` at least once,
    which shows that the rounds have reached the window. A request raised by
    the `sti` itself is also taken right after it, so the handler tells the
    two apart by the timer: the count goes down by 1 at each instruction from
    the period that it takes again at the request, and the handler reads its
    low byte at the same instruction of its own each time. A request that has
    waited is read lower than one taken at once, whose count a request in an
    idle loop gives before the rounds. When the handler runs between the load
    and the store, the store also loses its 1, and the totals come out short.

    The `cli` and `sti` of a function are looked for in its own words only;
    `test/lib.sh` passes the size of each function from the symbol table of
    the library as SIZE_FETCH_ADD_4, SIZE_FETCH_ADD_8, SIZE_LOAD and
    SIZE_COMPARE_EXCHANGE.

    Four operations are checked: a fetch-and-add of 4 and of 8 bytes, a
    compare-and-exchange of 12 bytes, the size with no function of its own,
    which loads the object first, and the same compare-and-exchange with an
    expected value that differs from the object in every byte, which must
    store nothing and copy the object into the expected value. After each,
    the I flag must be set again; after an operation with interrupts off, it
    must still be clear. The failing compare-and-exchange runs before the
    loop of `add_triple`, which would not end if the object were not copied
    back. `main` returns 0 if every check has passed, or the
    number of the check that has failed:

        1-3    an operation with interrupts on leaves the I flag clear
        4      a round was not interrupted
        5      the handler was entered between `cli` and `sti`
        6      a function has no `cli` and `sti`
        7      no request waited for the `sti` of a function
        8-10   the totals of the 4-byte, 8-byte and 12-byte objects
        11     an operation with interrupts off sets the I flag
        12     a compare-and-exchange with a stale expected value stores or
               does not copy the object back
*/

#define CPU_FLAG_I 0x10

#define PIC_CMD_IO_PORT  0x20
#define PIC_DATA_IO_PORT 0x21
#define PIT_CMD_IO_PORT  0x43
#define PIT_DATA_IO_PORT 0x40

// The entry of the timer's line, 0, at the vector 8 of the table at 0
#define TIMER_VECTOR_ADDR 0x80000020

// The words of `cli` and `sti`, and the size of an instruction
#define INST_CLI  0x00000002
#define INST_STI  0x00000003
#define INST_SIZE 4

// The timer's delays, in instructions; the last is past the end of each operation
#define ROUNDS 512

// The delay of the request taken at once, past the end of `start_round`
#define IDLE_DELAY 1000

// The longest wait for a request, in loops
#define MAX_WAIT 1000

struct triple
{
    unsigned int a, b, c;
};

volatile unsigned int ticks;
volatile unsigned int inside;
unsigned int word;
unsigned long long dword;
struct triple triple;

// The low byte of the timer's period in this round
unsigned int period;

// The instructions from the last request to the handler's reading of the count
volatile unsigned int since;

// The same for a request taken at once
unsigned int at_once;

// The functions of the library that hold interrupts off
extern const unsigned int fetch_add_4[] __asm__("__atomic_fetch_add_4");
extern const unsigned int fetch_add_8[] __asm__("__atomic_fetch_add_8");
extern const unsigned int load[] __asm__("__atomic_load");
extern const unsigned int compare_exchange[] __asm__("__atomic_compare_exchange");

#define WINDOWS 4

/*
    The size of each function in bytes, the addresses of its `cli` and `sti`,
    and the entries right after `sti` of the requests that waited for it
*/
struct window
{
    const unsigned int *code;
    unsigned int size;
    unsigned int cli, sti;
    unsigned int held;
};

struct window windows[WINDOWS] = {
    { fetch_add_4, SIZE_FETCH_ADD_4 },
    { fetch_add_8, SIZE_FETCH_ADD_8 },
    { load, SIZE_LOAD },
    { compare_exchange, SIZE_COMPARE_EXCHANGE }
};

/*
    The handler of the timer keeps the registers that a C function may
    change, `r0`-`r3` and `lr`, and calls `tick`. `iret` gives back the
    flags.
*/
void on_timer(void);

__asm__(
    "    .text\n"
    "    .globl on_timer\n"
    "on_timer:\n"
    "    push r0\n"
    "    push r1\n"
    "    push r2\n"
    "    push r3\n"
    "    mov lr r0\n"
    "    push r0\n"
    "    call tick\n"
    "    pop r0\n"
    "    mov r0 lr\n"
    "    pop r3\n"
    "    pop r2\n"
    "    pop r1\n"
    "    pop r0\n"
    "    iret\n");

static void outb(unsigned int value, unsigned int port)
{
    __asm__ volatile("outb %0 %1" : : "r"(value), "r"(port));
}

static unsigned int inb(unsigned int port)
{
    unsigned int value;

    __asm__ volatile("inb %1 %0" : "=r"(value) : "r"(port));
    return value;
}

static unsigned int flags(void)
{
    unsigned int value;

    __asm__ volatile("mov flags %0" : "=r"(value));
    return value;
}

// Opens or masks the timer's line in the interrupt controller.
static void set_irq_mask(unsigned int mask)
{
    outb(0, PIC_CMD_IO_PORT);
    outb(mask, PIC_DATA_IO_PORT);
}

// The request comes after the given number of instructions; 0 stands for 65536.
static void set_timer(unsigned int period)
{
    outb(0, PIT_CMD_IO_PORT);
    outb(period >> 8, PIT_DATA_IO_PORT);
    outb(1, PIT_CMD_IO_PORT);
    outb(period & 0xff, PIT_DATA_IO_PORT);
}

/*
    The request of a round comes the given number of instructions after the
    low byte is written, from 1 to 65535. The high byte written after it
    changes only the period that the timer reloads, to 65280 or more, whose
    low byte is that of the delay. With interrupts off until then, a short
    delay cannot raise a request at each instruction: the requests raised
    before `sti` wait for it, and a delay shorter than this function brings
    one more request after the first.
*/
static void start_round(unsigned int delay)
{
    __asm__ volatile("cli" : : : "memory");
    period = delay & 0xff;
    set_timer(delay);
    outb(0, PIT_CMD_IO_PORT);
    outb(0xff, PIT_DATA_IO_PORT);
    __asm__ volatile("sti" : : : "memory");
}

// Finds the first `cli` of a function and the `sti` after it, within the function.
static int find_window(struct window *w)
{
    unsigned int words = w->size / INST_SIZE;
    unsigned int i = 0;

    while (i < words && w->code[i] != INST_CLI) {
        ++i;
    }
    w->cli = (unsigned int) &w->code[i];
    while (i < words && w->code[i] != INST_STI) {
        ++i;
    }
    w->sti = (unsigned int) &w->code[i];
    return i < words;
}

void tick(void)
{
    unsigned int ip;

    // The low byte of the count is read first, before any branch.
    since = (period - inb(PIT_DATA_IO_PORT)) & 0xff;

    // The trap keeps the address to resume at in `cr1`.
    __asm__ volatile("mov cr1 %0" : "=r"(ip));
    for (int i = 0; i < WINDOWS; ++i) {
        struct window *w = &windows[i];

        if (ip > w->cli && ip <= w->sti) {
            ++inside;
        }
        if (ip == w->sti + INST_SIZE && since != at_once) {
            ++w->held;
        }
    }

    ++ticks;
    ++word;
    ++dword;
    ++triple.a;
}

// Waits for a request after the given count of them.
static int wait_tick(unsigned int before)
{
    for (int n = 0; ticks == before; ++n) {
        if (n == MAX_WAIT) {
            return 0;
        }
    }
    return 1;
}

static void add_triple(void)
{
    struct triple old, new;

    __atomic_load(&triple, &old, __ATOMIC_SEQ_CST);
    do {
        new = old;
        ++new.a;
    } while (!__atomic_compare_exchange(&triple, &old, &new, 0,
                                        __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}

/*
    Fails to exchange the triple for zeros, and returns whether the object is
    unchanged and its value has been copied into the expected one, both
    against `seen`, the object before the call. A request before the `cli` of
    the operation adds 1 to `a` of the object and of the copy, and one after
    its `sti` to `a` of the object alone.
*/
static int miss_triple(void)
{
    struct triple seen = triple;
    struct triple stale = { ~seen.a, ~seen.b, ~seen.c };
    struct triple zero = { 0, 0, 0 };

    if (__atomic_compare_exchange(&triple, &stale, &zero, 0,
                                  __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
        return 0;
    }
    return triple.a - seen.a <= 1 && triple.b == seen.b &&
           triple.c == seen.c && stale.a - seen.a <= 1 &&
           stale.a <= triple.a && stale.b == seen.b && stale.c == seen.c;
}

// Interrupts each operation at each instruction in turn.
static int run_rounds(void)
{
    for (unsigned int d = 1; d <= ROUNDS; ++d) {
        unsigned int before = ticks;

        start_round(d);
        __atomic_fetch_add(&word, 1, __ATOMIC_SEQ_CST);
        if (!(flags() & CPU_FLAG_I)) {
            return 1;
        }
        if (!wait_tick(before)) {
            return 4;
        }
    }
    for (unsigned int d = 1; d <= ROUNDS; ++d) {
        unsigned int before = ticks;

        start_round(d);
        __atomic_fetch_add(&dword, 1, __ATOMIC_SEQ_CST);
        if (!(flags() & CPU_FLAG_I)) {
            return 2;
        }
        if (!wait_tick(before)) {
            return 4;
        }
    }
    for (unsigned int d = 1; d <= ROUNDS; ++d) {
        unsigned int before = ticks;
        int missed;

        start_round(d);
        missed = miss_triple();
        if (!(flags() & CPU_FLAG_I)) {
            return 3;
        }
        if (!missed) {
            return 12;
        }
        if (!wait_tick(before)) {
            return 4;
        }
    }
    for (unsigned int d = 1; d <= ROUNDS; ++d) {
        unsigned int before = ticks;

        start_round(d);
        add_triple();
        if (!(flags() & CPU_FLAG_I)) {
            return 3;
        }
        if (!wait_tick(before)) {
            return 4;
        }
    }
    return 0;
}

int main(void)
{
    unsigned int before;
    int failed;

    for (int i = 0; i < WINDOWS; ++i) {
        if (!find_window(&windows[i])) {
            return 6;
        }
    }

    *(void (**)(void)) TIMER_VECTOR_ADDR = on_timer;
    set_timer(0);
    set_irq_mask(0xfe);
    __asm__ volatile("sti" : : : "memory");

    // A request raised in the idle loop of `wait_tick` is taken at once.
    before = ticks;
    start_round(IDLE_DELAY);
    if (!wait_tick(before)) {
        failed = 4;
    } else {
        at_once = since;
        failed = run_rounds();
    }

    // A program that ends with interrupts on is woken from `hlt` again.
    __asm__ volatile("cli" : : : "memory");
    set_irq_mask(0xff);

    if (failed != 0) {
        return failed;
    }
    if (inside != 0) {
        return 5;
    }
    for (int i = 0; i < WINDOWS; ++i) {
        if (windows[i].held == 0) {
            return 7;
        }
    }
    if (word != ROUNDS + ticks) {
        return 8;
    }
    if (dword != ROUNDS + ticks) {
        return 9;
    }
    if (triple.a != ROUNDS + ticks) {
        return 10;
    }

    __atomic_fetch_add(&word, 1, __ATOMIC_SEQ_CST);
    if (flags() & CPU_FLAG_I) {
        return 11;
    }

    return 0;
}

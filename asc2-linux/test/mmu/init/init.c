/*
    The `/init` of the test of the kernel with the MMU: a static ELF program
    that does what a program needs page tables for and prints a line for
    each thing through `/dev/kmsg`, as the kernel prints its own lines.

    It makes a hundred children, each of which writes to a page that it got
    from its parent; grows its heap and its stack by 2 MB; maps a file and
    unmaps it; and has children use addresses that they may not, to see the
    signal. The last line is `mmu: ok done`, and the build compares the lines
    with init.expect.

    TinyCC builds the program, with start.s for its first instructions and
    its system calls: it needs no C library.
*/

#define NR_openat            56
#define NR_write             64
#define NR_exit              93
#define NR_waitid            95
#define NR_kill              129
#define NR_rt_sigaction      134
#define NR_reboot            142
#define NR_brk               214
#define NR_munmap            215
#define NR_clone             220
#define NR_mmap2             222
#define NR_set_thread_area   244
#define NR_get_thread_area   245
#define NR_atomic_cmpxchg_32 246

#define AT_FDCWD   (-100)
#define O_RDONLY   0
#define O_WRONLY   1
#define PROT_READ  0x1
#define MAP_PRIVATE 0x2
#define SIGUSR1    10
#define SIGSEGV    11
#define SIGCHLD    17
#define SA_SIGINFO 0x4
#define P_ALL      0
#define P_PID      1
#define WNOHANG    0x1
#define WEXITED    0x4
#define CLD_EXITED 1
#define CLD_KILLED 2
#define CLD_DUMPED 3

#define REBOOT_MAGIC1 0xfee1dead
#define REBOOT_MAGIC2 672274793
#define REBOOT_HALT   0xcdef0123

#define PAGE_SIZE 4096
#define GROWTH    (2 * 1024 * 1024)
#define CHILDREN  100

/* -ERESTARTSYS as a word: what a system call returns that a signal has
   interrupted and that may be made again. */
#define RESTART_WORD  0xfffffe00
#define INTERRUPTIONS 20
#define SWAPS_MAX     1000000

/* What `waitid` tells of a child, and what a handler learns of a fault: the
   first words of the kernel's `siginfo_t`. */
struct child_info
{
    int signo;
    int error;
    int code;   // CLD_EXITED, or CLD_KILLED for a child that a signal has ended
    int pid;
    int uid;
    int status; // the number that the child gave `exit`, or the signal
    int rest[26];
};

struct fault_info
{
    int signo;
    int error;
    int code;
    void *addr;
};

/* The kernel's `struct sigaction` on a machine without `sa_restorer` */
struct action
{
    void (*handler)(int, struct fault_info *, void *);
    unsigned long flags;
    unsigned long mask[2];
};

/* In start.s */
long syscall(long number, long a, long b, long c, long d, long e, long f);

static int kmsg;
static int failures;
static volatile int interruptions;

/* A page that every child writes, and one that nobody touches before the
   kernel is asked to swap a word of it. */
static int own_page[PAGE_SIZE / sizeof(int)] = { 1 };
static int untouched[4 * PAGE_SIZE / sizeof(int)];

static void exit(int status)
{
    syscall(NR_exit, status, 0, 0, 0, 0, 0);
}

/* A write to `/dev/kmsg` is one line of the kernel's log. */
static void say(const char *what, int is_right)
{
    char line[128] = "mmu: ";
    const char *word = is_right ? "ok " : "FAILED ";
    int size = 5;

    while (*word != '\0') {
        line[size++] = *word++;
    }
    while (*what != '\0' && size < (int) sizeof(line) - 1) {
        line[size++] = *what++;
    }
    line[size++] = '\n';
    syscall(NR_write, kmsg, (long) line, size, 0, 0, 0);
    if (!is_right) {
        ++failures;
    }
}

static int fork(void)
{
    return syscall(NR_clone, SIGCHLD, 0, 0, 0, 0, 0);
}

/* Waits for a child. The result is the number that it gave `exit`, or the
   signal that has ended it, as a negative number. */
static int wait_for(int pid)
{
    struct child_info info;

    info.pid = 0;
    if (syscall(NR_waitid, P_ALL, 0, (long) &info, WEXITED, 0, 0) != 0 || info.pid != pid) {
        return -1000;
    }
    return info.code == CLD_EXITED ? info.status : -info.status;
}

/* Whether the child has ended; its status as wait_for() gives it, if so. */
static int has_ended(int pid, int *status)
{
    struct child_info info;

    info.pid = 0;
    if (syscall(NR_waitid, P_PID, pid, (long) &info, WEXITED | WNOHANG, 0, 0) != 0) {
        *status = -1000;
        return 1;
    }
    if (info.pid != pid) {
        return 0;
    }
    *status = info.code == CLD_EXITED ? info.status : -info.status;
    return 1;
}

static void check_children(void)
{
    int are_right = 1;

    for (int i = 0; i < CHILDREN; ++i) {
        int pid;

        own_page[0] = i;
        pid = fork();
        if (pid == 0) {
            /* The child: the page as the parent left it, then its own */
            if (own_page[0] != i || own_page[1] != 0) {
                exit(101);
            }
            own_page[0] = i + 1000;
            own_page[1] = i + 2000;
            exit(own_page[0] == i + 1000 && own_page[1] == i + 2000 ? i : 102);
        }
        if (pid < 0 || wait_for(pid) != i || own_page[0] != i || own_page[1] != 0) {
            are_right = 0;
        }
    }
    say("a hundred children have each written their copy of a page, and the parent has its own", are_right);
}

static void check_heap(void)
{
    char *start = (char *) syscall(NR_brk, 0, 0, 0, 0, 0, 0);
    char *end = (char *) syscall(NR_brk, (long) (start + GROWTH), 0, 0, 0, 0, 0);
    int is_right = end == start + GROWTH;

    if (is_right) {
        for (int i = 0; i < GROWTH / PAGE_SIZE; ++i) {
            if (*(int *) (start + i * PAGE_SIZE + 4) != 0) {
                is_right = 0;
            }
            *(int *) (start + i * PAGE_SIZE + 4) = i + 1;
        }
        for (int i = 0; i < GROWTH / PAGE_SIZE; ++i) {
            if (*(int *) (start + i * PAGE_SIZE + 4) != i + 1) {
                is_right = 0;
            }
        }
    }
    say("the heap has grown by 2 MB, every page of zeros at first and then as written", is_right);
    say("the heap is given back", (char *) syscall(NR_brk, (long) start, 0, 0, 0, 0, 0) == start);
}

/* Each call takes a page of the stack and more. */
static int descend(int depth)
{
    volatile int frame[PAGE_SIZE / sizeof(int)];

    frame[0] = depth;
    if (depth == 0) {
        return 0;
    }
    return descend(depth - 1) + frame[0];
}

static void check_stack(void)
{
    int depth = GROWTH / PAGE_SIZE;

    say("the stack has grown by 2 MB", descend(depth) == depth * (depth + 1) / 2);
}

static void check_file(void)
{
    int fd = syscall(NR_openat, AT_FDCWD, (long) "/init", O_RDONLY, 0, 0, 0);
    char *file = (char *) syscall(NR_mmap2, 0, PAGE_SIZE, PROT_READ, MAP_PRIVATE, fd, 0);
    int pid;

    say("the program's own file is mapped and starts as an ELF file does",
        fd >= 0 && (unsigned long) file < (unsigned long) -4095 && file[0] == 0x7f && file[1] == 'E' &&
        file[2] == 'L' && file[3] == 'F');

    /* The word of a page that the program may not write: a swap faults, as
       its own write would, whether the word holds the old value or not. */
    pid = fork();
    if (pid == 0) {
        syscall(NR_atomic_cmpxchg_32, (long) file, *(unsigned *) file, 0, 0, 0, 0);
        exit(0);
    }
    say("a swap of a word of the read-only file ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);
    pid = fork();
    if (pid == 0) {
        syscall(NR_atomic_cmpxchg_32, (long) file, *(unsigned *) file + 1, 0, 0, 0, 0);
        exit(0);
    }
    say("a failed swap of a word of the read-only file ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);

    say("the file is unmapped", syscall(NR_munmap, (long) file, PAGE_SIZE, 0, 0, 0, 0) == 0);

    pid = fork();
    if (pid == 0) {
        exit(file[0]);
    }
    say("a read of the unmapped file ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);
}

static void on_fault(int signo, struct fault_info *info, void *context)
{
    exit(signo == SIGSEGV && info->signo == SIGSEGV && info->addr == (void *) 8 ? 42 : 43);
}

static void check_signals(void)
{
    struct action action = { on_fault, SA_SIGINFO, { 0, 0 } };
    int pid;

    pid = fork();
    if (pid == 0) {
        exit(*(volatile int *) 0);
    }
    say("a read of the address 0 ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);

    pid = fork();
    if (pid == 0) {
        *(volatile int *) check_signals = 0;
        exit(0);
    }
    say("a write to its code ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);

    pid = fork();
    if (pid == 0) {
        if (syscall(NR_rt_sigaction, SIGSEGV, (long) &action, 0, sizeof(action.mask), 0, 0) != 0) {
            exit(44);
        }
        *(volatile int *) 8 = 0;
        exit(45);
    }
    say("a handler of SIGSEGV runs and learns the address", wait_for(pid) == 42);
}

static void on_interrupt(int signo, struct fault_info *info, void *context)
{
    ++interruptions;
}

/*
    A swap returns any word, -ERESTARTSYS too, and a signal that comes on
    the way out of the call must not take that for a call to make again or
    to end with EINTR. The child swaps a word that holds RESTART_WORD, and
    fails each time, while the parent sends it SIGUSR1; the timer moves the
    machine from one to the other, often at the end of a swap. The child has
    the handler from the parent, so no signal comes before it.
*/
static void check_restart(void)
{
    struct action action = { on_interrupt, 0, { 0, 0 } };
    int pid, status = -1;

    if (syscall(NR_rt_sigaction, SIGUSR1, (long) &action, 0, sizeof(action.mask), 0, 0) != 0) {
        pid = -1;
    } else {
        pid = fork();
    }
    if (pid == 0) {
        unsigned word = RESTART_WORD;
        int wrong = 0;

        for (int i = 0; i < SWAPS_MAX && interruptions < INTERRUPTIONS; ++i) {
            if ((unsigned) syscall(NR_atomic_cmpxchg_32, (long) &word, 0, 1, 0, 0, 0) != RESTART_WORD) {
                ++wrong;
            }
        }
        exit(wrong != 0 ? 1 : interruptions < INTERRUPTIONS ? 2 : 0);
    }
    while (pid > 0 && !has_ended(pid, &status)) {
        syscall(NR_kill, pid, SIGUSR1, 0, 0, 0, 0);
    }
    say("a swap that returns -ERESTARTSYS is not made again when a signal comes", pid > 0 && status == 0);
}

/* The system calls of sys_alm.c */
static void check_alm_calls(void)
{
    unsigned word = 5;
    int pid;

    say("the thread pointer is kept",
        syscall(NR_set_thread_area, 0x12345678, 0, 0, 0, 0, 0) == 0 &&
        syscall(NR_get_thread_area, 0, 0, 0, 0, 0, 0) == 0x12345678);
    say("a word that holds the old value is swapped",
        syscall(NR_atomic_cmpxchg_32, (long) &word, 5, 7, 0, 0, 0) == 5 && word == 7);
    say("a word that holds another value is left",
        syscall(NR_atomic_cmpxchg_32, (long) &word, 5, 9, 0, 0, 0) == 7 && word == 7);
    say("a word of a page that was never used is swapped",
        syscall(NR_atomic_cmpxchg_32, (long) &untouched[2 * PAGE_SIZE / sizeof(int)], 0, 3, 0, 0, 0) == 0 &&
        untouched[2 * PAGE_SIZE / sizeof(int)] == 3);

    pid = fork();
    if (pid == 0) {
        say("a child keeps the thread pointer of its parent",
            syscall(NR_get_thread_area, 0, 0, 0, 0, 0, 0) == 0x12345678);
        syscall(NR_atomic_cmpxchg_32, 0, 0, 1, 0, 0, 0);
        exit(0);
    }
    say("a swap at the address 0 ends a child with SIGSEGV", wait_for(pid) == -SIGSEGV);

    check_restart();
}

int main(void)
{
    kmsg = syscall(NR_openat, AT_FDCWD, (long) "/dev/kmsg", O_WRONLY, 0, 0, 0);

    say("a static ELF program runs", 1);
    check_children();
    check_heap();
    check_stack();
    check_file();
    check_signals();
    check_alm_calls();
    say(failures == 0 ? "done" : "done, with failures", failures == 0);

    syscall(NR_reboot, REBOOT_MAGIC1, REBOOT_MAGIC2, REBOOT_HALT, 0, 0, 0);
    return failures;
}

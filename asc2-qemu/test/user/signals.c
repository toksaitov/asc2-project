/*
 * The signals of a program of musl, run under qemu-alm and in the kernel
 * with the MMU: a handler for each exception of the CPU that the kernel
 * turns into a signal, for an address of the kernel's window and for a
 * page past the end of its file, one on an alternate stack, and one that
 * uses the array of the dot products. Every handler returns through
 * rt_sigreturn, and the program goes on. An `int` that another process
 * rewrites gives no signal. Each result is a line that begins with "= ".
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

// REG_IP of ucontext.h
#define _GNU_SOURCE

#include <alm_array.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

#define PAGE_SIZE 4096

// What a handler saw, which main prints after the handler has returned.
static volatile int seen_signo;
static volatile int seen_code;
static volatile uintptr_t seen_addr;
static volatile uintptr_t seen_ip;
static volatile uintptr_t seen_local;

// How far a handler moves ip on: 4 skips the instruction that faulted.
static volatile int skip;

static char altstack[16384];

/* The Faults */

static void handler(int signo, siginfo_t *info, void *context)
{
    ucontext_t *uc = context;
    int local;

    seen_signo = signo;
    seen_code = info->si_code;
    seen_addr = (uintptr_t)info->si_addr;
    seen_ip = uc->uc_mcontext.__gregs[REG_IP];
    seen_local = (uintptr_t)&local;
    uc->uc_mcontext.__gregs[REG_IP] += skip;
}

// Loads the word at `addr` into a register that holds 7 before.
static int load_word(uintptr_t addr)
{
    int value = 7;

    __asm__ __volatile__ ("lr 0x0(%1) %0" : "+r" (value) : "r" (addr));
    return value;
}

/*
 * Three functions of one instruction each and `ret`: an invalid word, `cli`,
 * which a program may not run, and `int 3`, the breakpoint.
 */
void invalid_word(void);
void run_cli(void);
void run_int3(void);

__asm__(
".section .text\n"
".global invalid_word\n"
"invalid_word:\n"
"    .long 0x000000ff\n"
"    ret\n"
".global run_cli\n"
"run_cli:\n"
"    cli\n"
"    ret\n"
".global run_int3\n"
"run_int3:\n"
"    int 0x3\n"
"    ret\n"
);

static void catch(int signo, int flags)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = handler;
    sa.sa_flags = SA_SIGINFO | flags;
    sigemptyset(&sa.sa_mask);
    sigaction(signo, &sa, NULL);
}

static void check_segv(void)
{
    int value;

    catch(SIGSEGV, 0);
    skip = 4;
    value = load_word(0x10);
    printf("= segv: signal %d code %d at the address %d, resumed with %d\n",
           seen_signo, seen_code, seen_addr == 0x10, value);

    // the chip refuses a program the window, and the kernel gives SIGSEGV
    seen_signo = seen_code = 0;
    value = load_word(0x80000000);
    printf("= segv in the kernel's window: signal %d code %d "
           "at the address %d, resumed with %d\n",
           seen_signo, seen_code, seen_addr == 0x80000000, value);
}

static void check_altstack(void)
{
    stack_t ss;
    int value, inside;

    ss.ss_sp = altstack;
    ss.ss_size = sizeof(altstack);
    ss.ss_flags = 0;
    sigaltstack(&ss, NULL);
    catch(SIGSEGV, SA_ONSTACK);
    skip = 4;
    seen_local = 0;
    value = load_word(0x20);
    inside = seen_local >= (uintptr_t)altstack &&
             seen_local < (uintptr_t)altstack + sizeof(altstack);
    printf("= segv on the alternate stack: signal %d, on it %d, "
           "resumed with %d\n", seen_signo, inside, value);

    ss.ss_flags = SS_DISABLE;
    sigaltstack(&ss, NULL);
}

static void check_sigill(void)
{
    uintptr_t word = (uintptr_t)invalid_word, insn = (uintptr_t)run_cli;

    catch(SIGILL, 0);
    skip = 4;
    invalid_word();
    printf("= sigill: signal %d code %d, at the word %d\n",
           seen_signo, seen_code, seen_addr == word && seen_ip == word);

    run_cli();
    printf("= sigill: signal %d code %d for cli, at it %d\n",
           seen_signo, seen_code, seen_addr == insn && seen_ip == insn);
}

// The program goes on after `int 3` with no help from the handler.
static void check_sigtrap(void)
{
    uintptr_t insn = (uintptr_t)run_int3;

    catch(SIGTRAP, 0);
    skip = 0;
    run_int3();
    printf("= sigtrap: signal %d code %d, at the int %d, after it %d\n",
           seen_signo, seen_code, seen_addr == insn, seen_ip == insn + 4);
}

static void check_sigbus(void)
{
    static int words[2];
    int value;

    catch(SIGBUS, 0);
    skip = 4;
    value = load_word((uintptr_t)words + 1);
    printf("= sigbus: signal %d code %d at the address %d, resumed with %d\n",
           seen_signo, seen_code, seen_addr == (uintptr_t)words + 1, value);
}

/*
 * A mapping of the program's own file, one page longer than the file: the
 * last page has no byte of the file, and a load from it is a bus error.
 */
static void check_sigbus_file(const char *path)
{
    struct stat st;
    uintptr_t end;
    char *map;
    int fd, value;

    fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) != 0) {
        perror("Failed to open the program's file");
        return;
    }
    end = (st.st_size + PAGE_SIZE - 1) & ~(uintptr_t)(PAGE_SIZE - 1);
    map = mmap(NULL, end + PAGE_SIZE, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) {
        perror("Failed to map the program's file");
        return;
    }

    catch(SIGBUS, 0);
    skip = 4;
    seen_signo = seen_code = 0;
    value = load_word((uintptr_t)map + end);
    printf("= sigbus past the end of the file: signal %d code %d "
           "at the address %d, resumed with %d\n",
           seen_signo, seen_code, seen_addr == (uintptr_t)map + end, value);
    munmap(map, end + PAGE_SIZE);
}

/* An Int That Another Process Rewrites */

#define INT_CALLS 20000

/*
 * A function that makes the system call getpid, copied into a page, and a
 * word that is no `int`: `li 0x0 r0`, whose upper half, read as the
 * operand of an `int`, would name none that a program may use.
 */
void int_code(void);
extern const uint32_t int_code_int[], int_code_other[];

__asm__(
".section .text\n"
".global int_code\n"
"int_code:\n"
"    push r7\n"
"    li 0xac r7\n"
".global int_code_int\n"
"int_code_int:\n"
"    int 0x80\n"
"    pop r7\n"
"    ret\n"
".global int_code_other\n"
"int_code_other:\n"
"    li 0x0 r0\n"
);

static volatile int sigills;

static void sigill_handler(int signo)
{
    ++sigills;
}

/*
 * Whether the child of fork has ended, waiting for its end if `hang` is
 * set. waitpid reaps it if so, and it is asked for no more. A child that
 * did not end with _exit(0) is told on stderr, so the output differs from
 * signals.expect.
 */
static int child_ended(pid_t pid, int hang)
{
    pid_t ended;
    int status;

    ended = waitpid(pid, &status, hang ? 0 : WNOHANG);
    if (ended == 0)
        return 0;
    if (ended < 0)
        perror("Failed to wait for the child");
    else if (WIFSIGNALED(status))
        fprintf(stderr, "Failed in the child: signal %d\n",
                WTERMSIG(status));
    else if (WEXITSTATUS(status) != 0)
        fprintf(stderr, "Failed in the child: status %d\n",
                WEXITSTATUS(status));
    return 1;
}

/*
 * The function runs from a page that the child of fork shares, while the
 * child changes its `int` into the other word and back. Each call runs one
 * of the two words, and neither gives a signal: the kernel takes the
 * operand of an `int` from the cause that the CPU gives it, not from the
 * word in memory, which may have changed since the `int` ran. The function
 * runs once before the child starts, so that QEMU has translated it; QEMU
 * does not see the stores of another process, and runs the `int` again.
 * The calls begin once the child runs. A child that has ended before
 * then would leave the wait endless, so the wait stops and the check fails.
 * The child ends only once the calls are done, so a child that has ended
 * before then, or that did not end with _exit(0), also fails the check.
 */
static void check_int_rewritten(void)
{
    size_t size = (const char *)int_code_other - (const char *)int_code;
    size_t offset = (const char *)int_code_int - (const char *)int_code;
    volatile uint32_t *word, *ready, *done;
    char *page;
    pid_t pid;
    int i;

    page = mmap(NULL, PAGE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
                MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
        perror("Failed to map a shared page");
        return;
    }
    memcpy(page, (const void *)int_code, size);
    word = (volatile uint32_t *)(page + offset);
    done = (volatile uint32_t *)(page + PAGE_SIZE) - 1;
    ready = done - 1;
    *ready = *done = 0;

    signal(SIGILL, sigill_handler);
    sigills = 0;
    ((void (*)(void))page)();
    pid = fork();
    if (pid < 0) {
        perror("Failed to fork");
        munmap(page, PAGE_SIZE);
        return;
    }
    if (pid == 0) {
        *ready = 1;
        while (!*done) {
            *word = *int_code_other;
            *word = *int_code_int;
        }
        _exit(0);
    }
    while (!*ready) {
        if (child_ended(pid, 0)) {
            fprintf(stderr, "Failed to start the child: it has ended\n");
            munmap(page, PAGE_SIZE);
            return;
        }
        sched_yield();
    }
    for (i = 0; i < INT_CALLS; i++)
        ((void (*)(void))page)();
    if (child_ended(pid, 0)) {
        fprintf(stderr, "Failed to rewrite the int: the child has ended\n");
    } else {
        *done = 1;
        child_ended(pid, 1);
    }
    printf("= int rewritten by another process: %d calls, %d SIGILL\n",
           INT_CALLS, sigills);
    munmap(page, PAGE_SIZE);
}

/* The Array */

/*
 * The kernel's ucontext in the frame of a signal, which the array of the
 * dot products follows. Its sigset_t has the 64 bits of the kernel, not
 * the 1024 of musl's, so ucontext_t of musl does not give the place.
 */
struct frame_array {
    unsigned long uc_flags;
    unsigned long uc_link;
    unsigned long uc_stack[3];
    unsigned long uc_mcontext[13];
    unsigned long uc_sigmask[2];
    unsigned long used;
    unsigned long regs[6];
};

static volatile unsigned long seen_used;

// The handler of SIGUSR2 reads the mark in its frame, and not the array.
static void mark_handler(int signo, siginfo_t *info, void *context)
{
    const struct frame_array *frame = context;

    seen_used = frame->used;
}

// The handler of SIGUSR1 writes its own values into all six registers.
static void array_handler(int signo)
{
    __builtin_alm_array_set(ALM_W0, 0x51);
    __builtin_alm_array_set(ALM_W1, 0x52);
    __builtin_alm_array_set(ALM_W2, 0x53);
    __builtin_alm_array_set(ALM_X0, 0x54);
    __builtin_alm_array_set(ALM_X1, 0x55);
    __builtin_alm_array_set(ALM_X2, 0x56);
}

// The number of the six registers that read 0.
static int count_zero(void)
{
    int zero = 0;

    zero += __builtin_alm_array_get(ALM_W0) == 0;
    zero += __builtin_alm_array_get(ALM_W1) == 0;
    zero += __builtin_alm_array_get(ALM_W2) == 0;
    zero += __builtin_alm_array_get(ALM_X0) == 0;
    zero += __builtin_alm_array_get(ALM_X1) == 0;
    zero += __builtin_alm_array_get(ALM_X2) == 0;
    return zero;
}

// The number of the six registers that hold BASE, BASE + 1 and so on.
static int count_held(unsigned base)
{
    int held = 0;

    held += (unsigned)__builtin_alm_array_get(ALM_W0) == base;
    held += (unsigned)__builtin_alm_array_get(ALM_W1) == base + 1;
    held += (unsigned)__builtin_alm_array_get(ALM_W2) == base + 2;
    held += (unsigned)__builtin_alm_array_get(ALM_X0) == base + 3;
    held += (unsigned)__builtin_alm_array_get(ALM_X1) == base + 4;
    held += (unsigned)__builtin_alm_array_get(ALM_X2) == base + 5;
    return held;
}

/*
 * A program that has not used the array is not marked after a handler that
 * did: the frame of the next signal, before any use, has no mark. It finds
 * its registers zero. One that has used it finds its own values back.
 */
static void check_array(void)
{
    struct sigaction sa;

    signal(SIGUSR1, array_handler);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = mark_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);

    raise(SIGUSR1);
    raise(SIGUSR2);
    printf("= array signal, unmarked: the next frame's mark %lu\n",
           seen_used);
    printf("= array signal, unmarked: %d of 6 registers zero\n",
           count_zero());

    __builtin_alm_array_set(ALM_W0, 0x11);
    __builtin_alm_array_set(ALM_W1, 0x12);
    __builtin_alm_array_set(ALM_W2, 0x13);
    __builtin_alm_array_set(ALM_X0, 0x14);
    __builtin_alm_array_set(ALM_X1, 0x15);
    __builtin_alm_array_set(ALM_X2, 0x16);
    raise(SIGUSR1);
    raise(SIGUSR2);
    printf("= array signal, marked: the next frame's mark %lu\n", seen_used);
    printf("= array signal, marked: %d of 6 registers kept\n",
           count_held(0x11));
}

int main(int argc, char **argv)
{
    check_array();
    check_segv();
    check_altstack();
    check_sigill();
    check_sigtrap();
    check_sigbus();
    check_sigbus_file(argv[0]);
    check_int_rewritten();
    return 0;
}

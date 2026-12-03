/*
 * The three system calls that only Alm has, run under qemu-alm and in the
 * kernel with the MMU: `set_thread_area` and `get_thread_area`, whose
 * thread pointer belongs to each thread, and `atomic_cmpxchg_32`, also in
 * a page past the end of its file and in a page that two processes share.
 * Each result is a line that begins with "= ".
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#define PAGE_SIZE 4096

/* The Calls, made with `int 0x80` as musl makes them */

static long call1(long nr, long a)
{
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;

    __asm__ __volatile__ ("int 0x80" : "+r" (r0) : "r" (r7) : "memory");
    return r0;
}

static long cmpxchg(uintptr_t addr, long old, long new)
{
    register long r7 __asm__("r7") = SYS_atomic_cmpxchg_32;
    register long r0 __asm__("r0") = addr;
    register long r1 __asm__("r1") = old;
    register long r2 __asm__("r2") = new;

    __asm__ __volatile__ ("int 0x80"
        : "+r" (r0) : "r" (r7), "r" (r1), "r" (r2) : "memory");
    return r0;
}

static uintptr_t get_tp(void)
{
    return call1(SYS_get_thread_area, 0);
}

/* The Thread Pointer */

static uintptr_t thread_tp;

static void *thread_main(void *arg)
{
    thread_tp = get_tp();
    return arg;
}

static void check_tp(void)
{
    uintptr_t own = get_tp();
    pthread_t thread;
    long result;

    result = call1(SYS_set_thread_area, 0x12345678);
    printf("= tp: set gives %ld, reads 0x%lx\n", result, (long)get_tp());
    call1(SYS_set_thread_area, own);

    pthread_create(&thread, NULL, thread_main, NULL);
    pthread_join(thread, NULL);
    printf("= tp: the thread has its own %d, the program kept its own %d\n",
           thread_tp != 0 && thread_tp != own, get_tp() == own);
}

/* Compare and Exchange */

static volatile int seen_signo;
static volatile int seen_code;
static volatile uintptr_t seen_addr;

static void handler(int signo, siginfo_t *info, void *context)
{
    seen_signo = signo;
    seen_code = info->si_code;
    seen_addr = (uintptr_t)info->si_addr;
}

/*
 * A word that the program may not write, or one at an address that is not
 * a multiple of 4, gives SIGSEGV, after which the call returns -EFAULT.
 */
static void check_bad(const char *what, uintptr_t addr)
{
    long result;

    seen_signo = 0;
    result = cmpxchg(addr, 0, 1);
    printf("= cmpxchg %s: result %ld, signal %d code %d at the word %d\n",
           what, result, seen_signo, seen_code, seen_addr == addr);
}

static const int read_only = 5;

static void check_cmpxchg(void)
{
    static int words[2] = { 5, 0 };
    struct sigaction sa;
    long result;

    result = cmpxchg((uintptr_t)&words[0], 5, 9);
    printf("= cmpxchg 5 to 9: result %ld, word %d\n", result, words[0]);
    result = cmpxchg((uintptr_t)&words[0], 5, 11);
    printf("= cmpxchg 5 to 11: result %ld, word %d\n", result, words[0]);

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    check_bad("read-only", (uintptr_t)&read_only);
    check_bad("misaligned", (uintptr_t)words + 2);
}

/*
 * A mapping of the program's own file that may be written, one page longer
 * than the file. The last page has no byte of the file, so it cannot be
 * brought in: the kernel gives SIGSEGV for the exchange, as for a word that
 * the program may not write, where a load or a store of the program would
 * get SIGBUS. The handler of SIGSEGV is that of check_cmpxchg.
 */
static void check_past_end(const char *path)
{
    struct stat st;
    uintptr_t end;
    char *map;
    int fd;

    fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) != 0) {
        perror("Failed to open the program's file");
        return;
    }
    end = (st.st_size + PAGE_SIZE - 1) & ~(uintptr_t)(PAGE_SIZE - 1);
    map = mmap(NULL, end + PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE,
               fd, 0);
    close(fd);
    if (map == MAP_FAILED) {
        perror("Failed to map the program's file");
        return;
    }
    check_bad("past the end of the file", (uintptr_t)map + end);
    munmap(map, end + PAGE_SIZE);
}

/*
 * A word may hold any value, -512, -513 and -514 among them: the codes by
 * which a system call asks to be made again, ERESTARTSYS and the next two
 * of the kernel, and by which do_syscall of QEMU asks its loop to make the
 * call again or to leave r0 alone. The call returns such a word as any
 * other, and is made once.
 */
static void check_codes(void)
{
    static const long codes[] = { -512, -513, -514 };
    static int word;
    long result;
    int i;

    for (i = 0; i < 3; i++) {
        word = codes[i];
        result = cmpxchg((uintptr_t)&word, codes[i], 3);
        printf("= cmpxchg %ld to 3: result %ld, word %d\n",
               codes[i], result, word);
    }
}

/* Across Processes */

// How often each process adds 1, and how many stores the child makes.
#define COUNT  20000
#define STORES 1000000

/*
 * Whether the child of fork has ended, waiting for its end if `hang` is
 * set. waitpid reaps it if so, and it is asked for no more. A child that
 * did not end with _exit(0) is told on stderr, so the output differs from
 * tls.expect.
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

// A page that the parent and the child of fork share.
struct shared {
    volatile int ready; // the child runs
    volatile int start; // the parent has seen it
    volatile int done;  // the child has made its stores
    volatile int word;
};

// Adds 1 to the word COUNT times, each with an exchange that succeeds.
static void count(volatile int *word)
{
    long seen;
    int i;

    for (i = 0; i < COUNT; i++) {
        do {
            seen = *word;
        } while (cmpxchg((uintptr_t)word, seen, seen + 1) != seen);
    }
}

/*
 * Starts the child, which runs `child` on the page and ends; the parent
 * goes on once the child runs, so that both work at the same time. -1 if
 * fork fails or the child ends before it runs.
 */
static pid_t start(struct shared *s, void (*child)(struct shared *))
{
    pid_t pid;

    s->ready = s->start = s->done = s->word = 0;
    pid = fork();
    if (pid < 0) {
        perror("Failed to fork");
        return -1;
    }
    if (pid == 0) {
        s->ready = 1;
        while (!s->start)
            sched_yield();
        child(s);
        _exit(0);
    }
    while (!s->ready) {
        if (child_ended(pid, 0)) {
            fprintf(stderr, "Failed to start the child: it has ended\n");
            return -1;
        }
        sched_yield();
    }
    s->start = 1;
    return pid;
}

static void child_count(struct shared *s)
{
    count(&s->word);
}

static void child_store(struct shared *s)
{
    int i;

    for (i = 0; i < STORES; i++)
        s->word = s->word + 1;
    s->done = 1;
}

/*
 * Two processes add 1 to one word of the page with exchanges, and the word
 * counts each. Then the child adds 1 with plain stores while the parent
 * makes exchanges that fail, since the word never holds -1: an exchange
 * that fails writes nothing, so the word keeps every store of the child.
 * A child that ends before its stores are done would leave the exchanges
 * endless, so the parent looks for its end after every 1024 of them, and
 * a child that has ended without `done` fails the check, whatever the word
 * counts.
 */
static void check_fork(void)
{
    struct shared *s;
    int ended, i;
    pid_t pid;

    s = mmap(NULL, sizeof(*s), PROT_READ | PROT_WRITE,
             MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (s == MAP_FAILED) {
        perror("Failed to map a shared page");
        return;
    }

    pid = start(s, child_count);
    if (pid < 0)
        goto end;
    count(&s->word);
    child_ended(pid, 1);
    printf("= cmpxchg in two processes: the word counts %d of %d\n",
           s->word, 2 * COUNT);

    pid = start(s, child_store);
    if (pid < 0)
        goto end;
    ended = 0;
    for (i = 1; !s->done && !ended; i++) {
        cmpxchg((uintptr_t)&s->word, -1, 0);
        if (i % 1024 == 0)
            ended = child_ended(pid, 0);
    }
    if (!s->done)
        fprintf(stderr, "Failed to make the child's stores: it has ended\n");
    if (!ended)
        child_ended(pid, 1);
    printf("= cmpxchg that fails beside stores: the word counts %d of %d\n",
           s->word, STORES);

end:
    munmap(s, sizeof(*s));
}

int main(int argc, char **argv)
{
    check_tp();
    check_cmpxchg();
    check_past_end(argv[0]);
    check_codes();
    check_fork();
    return 0;
}

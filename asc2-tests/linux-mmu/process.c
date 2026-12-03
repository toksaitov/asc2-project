/*
 * A program of musl that the session of the MMU suite runs from the ext2
 * disk: fork and copy-on-write, the growth of the heap and of the stack, and
 * the signal of a load from an address that no area maps. Each result is a
 * line that begins with "= ", which the suite compares as it is.
 */

#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

// The heap grows by 1 MB and the stack by 256 KB, of the 8 MB of RAM.
#define HEAP_SIZE (1024 * 1024)
#define FRAMES 64
#define FRAME_SIZE 4096
#define PAGE_SIZE 4096

// Below the program's image at 0x00400000, where no area lies.
#define BAD_ADDRESS 0x1000

static sigjmp_buf env;
static volatile uintptr_t fault_address;
static int shared = 1;

/* fork */

/*
 * The child writes the word and exits with 42. The page of the word is the
 * parent's and the child's until the write, which gives the child a copy of
 * its own, so the parent still reads 1.
 */
static void check_fork(void)
{
    pid_t pid;
    int status;

    pid = fork();
    if (pid == 0) {
        shared = 2;
        _exit(shared == 2 ? 42 : 1);
    }
    if (pid < 0 || waitpid(pid, &status, 0) != pid) {
        printf("= fork: FAILED\n");
        return;
    }
    printf("= fork: child exit %d, parent's word %d\n",
           WIFEXITED(status) ? WEXITSTATUS(status) : -1, shared);
}

/* The Heap */

/*
 * musl's sbrk refuses to move the break, so the program asks the kernel
 * itself: brk returns the break that holds after the call. Every page of the
 * new memory is written and read back, and the break goes back down.
 */
static void check_heap(void)
{
    uintptr_t start, end;
    int errors = 0;

    start = syscall(SYS_brk, 0);
    end = syscall(SYS_brk, start + HEAP_SIZE);
    if (end != start + HEAP_SIZE) {
        printf("= heap: FAILED to grow\n");
        return;
    }
    for (uintptr_t a = start; a < end; a += PAGE_SIZE)
        *(volatile uintptr_t *)a = a ^ 0xa5a5a5a5;
    for (uintptr_t a = start; a < end; a += PAGE_SIZE)
        errors += *(volatile uintptr_t *)a != (a ^ 0xa5a5a5a5);
    printf("= heap: %d KB grown, %d pages wrong, shrunk %d\n",
           HEAP_SIZE / 1024, errors, (uintptr_t)syscall(SYS_brk, start) == start);
}

/* The Stack */

/*
 * Each call keeps a frame of 4 KB below the last, past the pages that the
 * stack has at the start, so the kernel extends the stack on each fault. A
 * call writes a byte in every page of its frame and the frame's last byte,
 * and reads them back after the deeper calls have returned. The address of
 * the frame goes to the next call, which counts the frames that lie at
 * least FRAME_SIZE below the one above them: a frame that the compiler had
 * made smaller would not.
 */
static int frames, apart;

static int descend(int depth, uintptr_t above)
{
    volatile char frame[FRAME_SIZE];
    uintptr_t here = (uintptr_t)frame;
    int wrong = 0;

    frames++;
    if (above > here && above - here >= FRAME_SIZE)
        apart++;
    for (int i = 0; i < FRAME_SIZE; i += PAGE_SIZE)
        frame[i] = (char)depth;
    frame[FRAME_SIZE - 1] = (char)depth;
    if (depth > 0)
        wrong = descend(depth - 1, here);
    for (int i = 0; i < FRAME_SIZE; i += PAGE_SIZE)
        wrong += frame[i] != (char)depth;
    wrong += frame[FRAME_SIZE - 1] != (char)depth;
    return wrong;
}

static void check_stack(void)
{
    int wrong = descend(FRAMES - 1, 0);

    printf("= stack: %d frames, %d of them %d KB below the last, %d bytes wrong\n",
           frames, apart, FRAME_SIZE / 1024, wrong);
}

/* A Bad Address */

static void segv(int sig, siginfo_t *info, void *context)
{
    fault_address = (uintptr_t)info->si_addr;
    siglongjmp(env, 1);
}

/*
 * A handler gets SIGSEGV with the address of the load and leaves by
 * siglongjmp; a child without one is ended by the signal.
 */
static void check_bad_address(void)
{
    volatile int *volatile bad = (int *)BAD_ADDRESS;
    struct sigaction sa = { 0 };
    pid_t pid;
    int status, caught;

    sa.sa_sigaction = segv;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    switch (sigsetjmp(env, 1)) {
    case 0:
        caught = *bad;
        caught = 0;
        break;
    default:
        caught = 1;
    }
    printf("= bad address: SIGSEGV caught %d, at the address %d\n", caught,
           fault_address == BAD_ADDRESS);

    pid = fork();
    if (pid == 0) {
        signal(SIGSEGV, SIG_DFL);
        _exit(*bad);
    }
    if (pid < 0 || waitpid(pid, &status, 0) != pid) {
        printf("= bad address: FAILED to fork\n");
        return;
    }
    printf("= bad address: child ended by SIGSEGV %d\n",
           WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV);
}

int main(void)
{
    check_fork();
    check_heap();
    check_stack();
    check_bad_address();
    return 0;
}

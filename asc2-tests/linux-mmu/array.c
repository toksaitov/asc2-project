/*
 * A program of musl that the session of the MMU suite runs from the ext2
 * disk: the six registers of the array of the dot products as a part of each
 * process, across a switch, a signal handler, a `fork` and an `exec`. Each
 * result is a line that begins with "= ", which the suite compares as it is.
 */

#include <alm_array.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

// The two processes hand a byte back and forth this many times each.
#define ROUNDS 100

// The first byte of every value that each process writes.
#define PARENT 1
#define CHILD 2

// The value of the first register in a round: the process, the round and 1.
#define BASE(who, round) ((unsigned)(who) << 24 | (unsigned)(round) << 8 | 1)

/* The Registers */

// Writes BASE to w0, BASE + 1 to w1 and so on to x2.
static void set_array(unsigned base)
{
    __builtin_alm_array_set(ALM_W0, base);
    __builtin_alm_array_set(ALM_W1, base + 1);
    __builtin_alm_array_set(ALM_W2, base + 2);
    __builtin_alm_array_set(ALM_X0, base + 3);
    __builtin_alm_array_set(ALM_X1, base + 4);
    __builtin_alm_array_set(ALM_X2, base + 5);
}

// The number of the six registers that do not hold what set_array wrote.
static int count_wrong(unsigned base)
{
    int wrong = 0;

    wrong += (unsigned)__builtin_alm_array_get(ALM_W0) != base;
    wrong += (unsigned)__builtin_alm_array_get(ALM_W1) != base + 1;
    wrong += (unsigned)__builtin_alm_array_get(ALM_W2) != base + 2;
    wrong += (unsigned)__builtin_alm_array_get(ALM_X0) != base + 3;
    wrong += (unsigned)__builtin_alm_array_get(ALM_X1) != base + 4;
    wrong += (unsigned)__builtin_alm_array_get(ALM_X2) != base + 5;
    return wrong;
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

// The exit code of a child that has exited, or -1.
static int wait_child(pid_t pid)
{
    int status;

    if (pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status))
        return -1;
    return WEXITSTATUS(status);
}

/* A Switch */

/*
 * Each turn waits for the other process's byte, which it sends only after
 * its own turn, so the kernel switches between the two before every turn.
 * The turn checks the values of the process's last turn and writes new ones.
 * The child has ended when the parent's last turn is done, so the parent
 * sends no byte after it, which would raise SIGPIPE.
 */
static int take_turns(int who, int in, int out)
{
    char byte = 0;
    int wrong = 0;

    for (int round = 0; round < ROUNDS; round++) {
        if (read(in, &byte, 1) != 1)
            return -1;
        if (round > 0)
            wrong += count_wrong(BASE(who, round - 1));
        set_array(BASE(who, round));
        if (who == PARENT && round == ROUNDS - 1)
            break;
        if (write(out, &byte, 1) != 1)
            return -1;
    }
    return wrong;
}

static void check_switch(void)
{
    int to_child[2], to_parent[2];
    int wrong, child_wrong;
    char byte = 0;
    pid_t pid;

    if (pipe(to_child) < 0 || pipe(to_parent) < 0) {
        printf("= array switch: FAILED to make the pipes\n");
        return;
    }
    /*
     * Each process keeps only its own ends, so that a read sees the end of
     * the pipe when the other process has died, and the check ends.
     */
    pid = fork();
    if (pid == 0) {
        close(to_child[1]);
        close(to_parent[0]);
        wrong = take_turns(CHILD, to_child[0], to_parent[1]);
        _exit(wrong < 0 || wrong > 100 ? 100 : wrong);
    }
    close(to_child[0]);
    close(to_parent[1]);
    wrong = -1;
    if (pid > 0 && write(to_child[1], &byte, 1) == 1)
        wrong = take_turns(PARENT, to_parent[0], to_child[1]);
    close(to_child[1]);
    close(to_parent[0]);
    child_wrong = wait_child(pid);
    if (wrong >= 0)
        wrong += count_wrong(BASE(PARENT, ROUNDS - 1));
    printf("= array switch: %d rounds, %d registers wrong in the parent, %d in the child\n",
           ROUNDS, wrong, child_wrong);
}

/* A Signal */

// The number of the six registers that the handler read back as it wrote them.
static volatile int handler_read;

static void write_in_handler(int sig)
{
    (void)sig;
    set_array(BASE(CHILD, 0));
    handler_read = 6 - count_wrong(BASE(CHILD, 0));
}

/*
 * A handler writes the registers between two instructions of the program,
 * which still reads its own values after the handler has returned: the frame
 * of the signal holds the array as it holds the other registers.
 */
static void check_signal(void)
{
    struct sigaction sa;
    int kept;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = write_in_handler;
    handler_read = -1;
    set_array(BASE(PARENT, 0));
    if (sigaction(SIGUSR1, &sa, NULL) < 0 || raise(SIGUSR1) != 0) {
        printf("= array signal: FAILED to raise SIGUSR1\n");
        return;
    }
    kept = 6 - count_wrong(BASE(PARENT, 0));
    printf("= array signal: the handler wrote %d of 6, the program kept %d of 6\n",
           handler_read, kept);
}

/* fork */

/*
 * The child reads the registers its parent wrote just before `fork`, with no
 * switch between, and writes its own; the parent still reads its values.
 */
static void check_fork(void)
{
    int read, kept;
    pid_t pid;

    set_array(BASE(PARENT, 0));
    pid = fork();
    if (pid == 0) {
        read = 6 - count_wrong(BASE(PARENT, 0));
        set_array(BASE(CHILD, 0));
        _exit(read);
    }
    read = wait_child(pid);
    kept = 6 - count_wrong(BASE(PARENT, 0));
    printf("= array fork: the child read %d of 6, the parent kept %d of 6\n", read, kept);
}

/* exec */

/*
 * A child writes the registers and starts this program again, which exits
 * with the number of them that read 0: a new program gets a clear array.
 */
static void check_exec(const char *path)
{
    pid_t pid;

    pid = fork();
    if (pid == 0) {
        set_array(BASE(CHILD, 0));
        execl(path, path, "exec", (char *)NULL);
        _exit(255);
    }
    printf("= array exec: %d of 6 registers zero\n", wait_child(pid));
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "exec") == 0)
        return count_zero();
    check_switch();
    check_signal();
    check_fork();
    check_exec(argv[0]);
    return 0;
}

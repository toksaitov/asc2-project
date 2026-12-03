/*
    restart: sleeps for a second while a child stops and continues it, and
    checks that the sleep went on to its first end and kept the number of
    its system call in r7.

    A stop interrupts clock_nanosleep(), and the kernel goes on with the
    call as restart_syscall, a call of another number. A program expects
    r7, where the number goes, to survive the call, so the kernel must put
    the number of the sleep back in r7 before the program runs again. A
    restart_syscall that the program makes itself must leave r7 as it is.

    A kernel that made the sleep again from its start, as it makes a read,
    would also return 0 and keep r7, but would end a second after the
    stop: the sleep must take at least a second and less than SLEEP_MAX_MS.
*/

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__NR_clock_nanosleep)
#define SLEEP_NR __NR_clock_nanosleep
#else
#define SLEEP_NR __NR_clock_nanosleep_time64
#endif

// The child stops its parent 100 ms into the sleep and continues it 400 ms
// later, so a sleep made again would end at 1500 ms.
#define SLEEP_MAX_MS 1250

// The state of a process: the letter after its name in /proc/PID/stat.
static char state(pid_t pid)
{
    char path[32], buf[256], *p;
    ssize_t n;
    int fd;

    snprintf(path, sizeof(path), "/proc/%d/stat", pid);
    fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    p = strrchr(buf, ')');
    return p && p[1] == ' ' ? p[2] : 0;
}

// The child: stops its parent in the middle of the sleep, sees it stopped
// and continues it.
static int kick(void)
{
    struct timespec pause = { 0, 100000000 }, stop = { 0, 400000000 };
    pid_t parent = getppid();

    nanosleep(&pause, NULL);
    if (kill(parent, SIGSTOP) < 0) {
        perror("restart: SIGSTOP");
        return 1;
    }
    nanosleep(&stop, NULL);
    if (state(parent) != 'T') {
        puts("restart: the parent has not stopped");
        return 1;
    }
    if (kill(parent, SIGCONT) < 0) {
        perror("restart: SIGCONT");
        return 1;
    }

    return 0;
}

// A system call of up to four arguments as nolibc makes it. On ASC2, r7 is
// read back after the call; x86-64 returns the result in the register of
// the number, so there is no r7 to read.
static long call(long nr, long a1, long a2, long a3, long a4, long *r7)
{
#if defined(__alm__)
    register long arg1 __asm__ ("r0") = a1;
    register long arg2 __asm__ ("r1") = a2;
    register long arg3 __asm__ ("r2") = a3;
    register long arg4 __asm__ ("r3") = a4;
    register long num __asm__ ("r7") = nr;

    __asm__ volatile (
        "int 0x80\n"
        : "+r"(arg1), "+r"(num)
        : "r"(arg2), "r"(arg3), "r"(arg4)
        : "memory", "cc"
    );
    *r7 = num;
    return arg1;
#else
    *r7 = -1;
    return my_syscall4(nr, a1, a2, a3, a4);
#endif
}

int main(int argc, char *argv[])
{
    static char *kick_argv[] = { "restart", "kick", NULL };
    // ASC2 has only the call with a time of 64 bits.
    struct __kernel_timespec sleep = { 1, 0 };
    struct timespec start, end;
    long ret, ms, sleep_r7, restart_r7;
    pid_t child;
    int status = 0;

    if (argc == 2)
        return kick();

    child = vfork();
    if (child == 0) {
        execve("/proc/self/exe", kick_argv, NULL);
        _exit(127);
    }
    if (child < 0) {
        perror("restart: vfork");
        return 1;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);
    ret = call(SLEEP_NR, CLOCK_MONOTONIC, 0, (long)&sleep, 0, &sleep_r7);
    clock_gettime(CLOCK_MONOTONIC, &end);
    ms = (long)(end.tv_sec - start.tv_sec) * 1000 +
         (end.tv_nsec - start.tv_nsec) / 1000000;
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        printf("restart: the child failed with status 0x%x\n", status);
        return 1;
    }
    if (ret != 0 || ms < 1000 || ms >= SLEEP_MAX_MS) {
        printf("restart: the sleep returned %ld after %ld ms\n", ret, ms);
        return 1;
    }
    puts("restart: the sleep went on after a stop");

    // No call is left to go on. The kernel runs the sleep that has ended,
    // which returns at once.
    call(__NR_restart_syscall, 0, 0, 0, 0, &restart_r7);

#if defined(__alm__)
    if (sleep_r7 != SLEEP_NR) {
        printf("restart: r7 is %ld after the sleep, not %d\n",
               sleep_r7, SLEEP_NR);
        return 1;
    }
    puts("restart: r7 kept");
    if (restart_r7 != __NR_restart_syscall) {
        printf("restart: r7 is %ld after restart_syscall, not %d\n",
               restart_r7, __NR_restart_syscall);
        return 1;
    }
    puts("restart: r7 of restart_syscall kept");
#endif
    return 0;
}

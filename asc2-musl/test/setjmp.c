/*
 * setjmp and longjmp, sigsetjmp and siglongjmp with the signal mask, and
 * signal handlers: one that returns through the kernel's way back, one with
 * SA_SIGINFO, and one that leaves by siglongjmp.
 */

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>

static jmp_buf env;
static sigjmp_buf senv;
static volatile sig_atomic_t handled;
static volatile int info_signo, info_code;

static void deep(int depth)
{
    if (depth == 0)
        longjmp(env, 99);
    deep(depth - 1);
    printf("not reached\n");
}

static int blocked(int sig)
{
    sigset_t set;

    sigprocmask(SIG_BLOCK, NULL, &set);
    return sigismember(&set, sig);
}

static void count(int sig)
{
    handled += sig == SIGUSR1;
}

static void with_info(int sig, siginfo_t *info, void *context)
{
    info_signo = info->si_signo;
    info_code = info->si_code;
    handled += context != NULL;
}

static void escape(int sig)
{
    siglongjmp(senv, 7);
}

/*
 * C allows setjmp only as the whole controlling expression of a statement,
 * or compared with a constant in one, so each case is a switch on the value
 * that it returns, and `r` is the value of the case that came.
 */
int main(void)
{
    volatile int local = 1;
    int r;

    switch (setjmp(env)) {
    case 0:
        local = 2;
        longjmp(env, 5);
    case 5:
        r = 5;
        break;
    default:
        r = -1;
    }
    printf("longjmp: %d, local %d\n", r, local);

    switch (setjmp(env)) {
    case 0:
        longjmp(env, 0);
    case 1:
        r = 1;
        break;
    default:
        r = -1;
    }
    printf("longjmp with 0: %d\n", r);

    switch (setjmp(env)) {
    case 0:
        deep(20);
        r = 0;
        break;
    case 99:
        r = 99;
        break;
    default:
        r = -1;
    }
    printf("longjmp from 20 calls down: %d\n", r);

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    switch (sigsetjmp(senv, 1)) {
    case 0:
        sigprocmask(SIG_BLOCK, &set, NULL);
        printf("SIGUSR1 blocked before siglongjmp: %d\n", blocked(SIGUSR1));
        siglongjmp(senv, 3);
    case 3:
        r = 3;
        break;
    default:
        r = -1;
    }
    printf("siglongjmp: %d, SIGUSR1 blocked after: %d\n", r, blocked(SIGUSR1));

    switch (sigsetjmp(senv, 0)) {
    case 0:
        sigprocmask(SIG_BLOCK, &set, NULL);
        siglongjmp(senv, 4);
    case 4:
        r = 4;
        break;
    default:
        r = -1;
    }
    printf("siglongjmp without the mask: %d, SIGUSR1 blocked after: %d\n", r,
           blocked(SIGUSR1));
    sigprocmask(SIG_UNBLOCK, &set, NULL);

    struct sigaction sa = { 0 };
    sa.sa_handler = count;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, NULL);
    raise(SIGUSR1);
    raise(SIGUSR1);
    printf("handler returned %d times\n", (int)handled);

    handled = 0;
    sa.sa_sigaction = with_info;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGUSR2, &sa, NULL);
    raise(SIGUSR2);
    printf("SA_SIGINFO: signal %d, SI_TKILL %d, context %d\n", info_signo,
           info_code == SI_TKILL, (int)handled);

    sa.sa_handler = escape;
    sa.sa_flags = 0;
    sigaction(SIGUSR2, &sa, NULL);
    switch (sigsetjmp(senv, 1)) {
    case 0:
        raise(SIGUSR2);
        r = 0;
        break;
    case 7:
        r = 7;
        break;
    default:
        r = -1;
    }
    printf("siglongjmp from a handler: %d, SIGUSR2 blocked after: %d\n", r,
           blocked(SIGUSR2));
    return 0;
}

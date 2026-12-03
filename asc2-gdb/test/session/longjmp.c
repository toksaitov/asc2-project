/*
    The program of the session longjmp.gdb of session.sh, built by clang at
    -O0 and at -O2 with -g.

    `main` calls `land`, which calls the setjmp and then `relay`, which
    calls `jump`, whose `__builtin_longjmp` goes back to the setjmp in
    `land`, past the frames of `relay` and `jump`. The longjmp loads the
    `fp` of `land` first, and the session stops right after that load.

    `noinline` keeps each function a frame of its own. `main` returns 0
    when the setjmp has returned a second time with 1.
*/

volatile int go = 1;

__attribute__((noinline)) int jump(void **buf)
{
    if (go)
        __builtin_longjmp(buf, 1);
    return 1;
}

__attribute__((noinline)) int relay(void **buf)
{
    return jump(buf) + 1;
}

__attribute__((noinline)) int land(void)
{
    void *buf[5] = {0};
    volatile int result = __builtin_setjmp(buf);

    if (result == 0)
        relay(buf);
    return result;
}

int main(void)
{
    return land() == 1 ? 0 : 1;
}

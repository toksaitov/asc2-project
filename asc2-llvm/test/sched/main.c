/*
 * main.c: the program around block.c for test/sched.sh, which runs on the
 * emulator the code that clang has made of block.c. `twice` keeps the
 * value that `block` passes it and the value of `sink` it finds, and
 * `main` checks both, the result that `block` keeps across its stores and
 * returns, and the last value of `sink`. sched.sh gives ARG, the value of
 * `sink` at the call, and STORES, the number of stores. A store of the run
 * after the call moved before it, past the load of the argument, leaves
 * the argument right and `sink` one more at the call.
 *
 * `main` returns 0 when every check has passed, or the number of the check
 * that has failed, as the programs of the C suite do.
 */

extern volatile int sink;

int block(void);

static int passed = -1;
static int seen = -1;

int twice(int x)
{
    passed = x;
    seen = sink;
    return 2 * x;
}

int main(void)
{
    int r = block();

    if (passed != ARG)
        return 1;
    if (r != 2 * ARG)
        return 2;
    if (sink != STORES)
        return 3;
    if (seen != ARG)
        return 4;
    return 0;
}

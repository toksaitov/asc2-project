/*
 * block.c: a long basic block of volatile stores across which the value of
 * a call is kept, for test/sched.sh. `block` is two runs of 2048 stores
 * around the call; with -DLONG, the call and then a run of 8192. Each
 * store is one `sr`. LLVM's default list scheduler, Sched::ILP, took 10 s
 * and 99 s over them at -O2, while the same runs with no value kept across
 * them took less than half a second. main.c calls `block` and checks what
 * it has done.
 */

volatile int sink;

#define S1 sink = sink + 1;
#define S4 S1 S1 S1 S1
#define S16 S4 S4 S4 S4
#define S64 S16 S16 S16 S16
#define S256 S64 S64 S64 S64
#define S1K S256 S256 S256 S256
#define S2K S1K S1K
#define S8K S2K S2K S2K S2K

int twice(int x);

int block(void)
{
    int r;

#ifdef LONG
    r = twice(sink);
    S8K
#else
    S2K
    r = twice(sink);
    S2K
#endif
    return r;
}

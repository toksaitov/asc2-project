/*
    The program of the trap sessions of session.sh. `main` goes to user
    mode through `enter_user` of traps.s, and the code there makes a system
    call. The entry of the call is Linux's `handle_int`, which saves the
    frame of `struct pt_regs` as `arch/alm/kernel/entry.S` does and calls
    `do_int` with its address. `do_int` gives the call its result and sends
    it back to the kernel instead of the program, so that `enter_user`
    returns the result and the CPU parks. clang builds it with -g at -O2,
    with the start file of the C suite and traps.s.
*/

/* A function that the optimizer must keep, so that it has a frame of its
   own */
#define KEEP __attribute__((noinline))

/* The frame of a trap, `struct pt_regs` of Linux's
   `arch/alm/include/asm/ptrace.h` */
struct pt_regs
{
    unsigned long r0;
    unsigned long r1;
    unsigned long r2;
    unsigned long r3;
    unsigned long r4;
    unsigned long r5;
    unsigned long r6;
    unsigned long r7;
    unsigned long fp;
    unsigned long sp;
    unsigned long lr;
    unsigned long ip;
    unsigned long flags;
    unsigned long cause;
    unsigned long addr;
    unsigned long orig_r0;
};

/* The functions of traps.s */
int enter_user(void);
void kernel_return(void);

/* The system call: r1 + r2, returned to `kernel_return` in kernel mode */
KEEP void do_int(struct pt_regs *regs)
{
    regs->r0 = regs->r1 + regs->r2;
    regs->ip = (unsigned long) kernel_return;
    regs->flags = 0;
}

int main(void)
{
    return enter_user() == 0x33333333 ? 0 : 1;
}

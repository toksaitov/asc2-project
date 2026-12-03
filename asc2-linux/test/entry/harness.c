/*
    The test of head.S and entry.S of Linux for Alm, before a compiler for the
    kernel exists.

    The two files are built as they are, with `asa` in place of clang's
    assembler, and linked with this file in place of the kernel's C. The test
    is a firmware image for the emulator: boot.s plays the loader, and the
    functions here are the ones that the assembly calls: `start_kernel`,
    `do_exception`, `do_int`, `do_irq` and `ret_from_fork`. They check what
    the assembly hands them and print a line for each thing that the
    assembly must do.

    The trap frame is the kernel's own `struct pt_regs`, from its header.
*/

#include <asm/asm-offsets.h>
#include <asm/machine.h>
#include <asm/page.h>
#include <asm/processor.h>
#include <asm/ptrace.h>

#define NULL ((void *) 0)

#define THREAD_SIZE _THREAD_SIZE
#define PASS_CODE   0x600d

/* The numbers that the program of user.s puts in `int`. */
#define INT_SYSCALL 0x80
#define INT_EXIT    0x81

#define PIC_CMD_SET_MASK 0
#define PIC_MASK_ALL     0xff

/* What the kernel's `struct task_struct` is to entry.S: the place of the
   stack pointer of a task that does not run. */
struct task_struct
{
    struct
    {
        unsigned long sp;
        int array_used; // 0: no task of the test uses the dot-product unit
    } thread;
    unsigned long *stack;
};

/* The words that `__switch_to` pops, as in process.c of the kernel. */
struct switch_frame
{
    unsigned long r4;
    unsigned long r5;
    unsigned long r6;
    unsigned long r7;
    unsigned long fp;
    unsigned long lr;
};

/* The build stops here if an offset of asm-offsets.h is not the offset of
   its field. */
#define CHECK_OFFSET(name, type, field) \
    typedef char check_##name[(unsigned long) &((type *) 0)->field == name ? 1 : -1]

CHECK_OFFSET(PT_R0, struct pt_regs, r0);
CHECK_OFFSET(PT_R1, struct pt_regs, r1);
CHECK_OFFSET(PT_R2, struct pt_regs, r2);
CHECK_OFFSET(PT_R3, struct pt_regs, r3);
CHECK_OFFSET(PT_R4, struct pt_regs, r4);
CHECK_OFFSET(PT_R5, struct pt_regs, r5);
CHECK_OFFSET(PT_R6, struct pt_regs, r6);
CHECK_OFFSET(PT_R7, struct pt_regs, r7);
CHECK_OFFSET(PT_FP, struct pt_regs, fp);
CHECK_OFFSET(PT_SP, struct pt_regs, sp);
CHECK_OFFSET(PT_LR, struct pt_regs, lr);
CHECK_OFFSET(PT_IP, struct pt_regs, ip);
CHECK_OFFSET(PT_FLAGS, struct pt_regs, flags);
CHECK_OFFSET(PT_CAUSE, struct pt_regs, cause);
CHECK_OFFSET(PT_ADDR, struct pt_regs, addr);
CHECK_OFFSET(PT_ORIG_R0, struct pt_regs, orig_r0);
CHECK_OFFSET(TASK_THREAD_SP, struct task_struct, thread.sp);
CHECK_OFFSET(TASK_THREAD_ARRAY_USED, struct task_struct, thread.array_used);
typedef char check_PT_SIZE[sizeof(struct pt_regs) == PT_SIZE ? 1 : -1];

/* In head.S and entry.S */
void handle_exception(void);
void handle_int(void);
void handle_irq(void);
void ret_from_fork_asm(void);
struct task_struct *__switch_to(struct task_struct *prev, struct task_struct *next);

/* In user.s */
void user_program(void);
void user_after_syscall(void);
void user_privileged(void);
void user_misaligned(void);
int trap_in_kernel(void);
void kernel_invalid(void);
unsigned read_cr0(void);
void write_port(unsigned port, unsigned value);
void wait_for_interrupt(void);
void halt(unsigned code);

/* In console.s of the C tests */
void put_char(int c);

/* What head.S and entry.S name */
unsigned long init_thread_union[THREAD_SIZE / sizeof(unsigned long)];
unsigned long loader_ram_size;

/* The command line of the kernel has room for `_COMMAND_LINE_SIZE` bytes
   here; the four bytes after them must stay as they are. */
char boot_command_line[_COMMAND_LINE_SIZE + 5] = "????????????????????";

/* Where boot.s leaves the command line: a variable without a value. */
char loader_line[32];
struct task_struct *current_task;

static struct task_struct main_task;
static struct task_struct program_task;
static struct task_struct thread_task;
static unsigned long program_stack[THREAD_SIZE / sizeof(unsigned long)];
static unsigned long thread_stack[THREAD_SIZE / sizeof(unsigned long)];
static unsigned long user_stack[64];

/* A variable without a value, which head.S must clear: the runner fills RAM
   with other bytes than zeros. */
static unsigned long cleared[16];

static int failures;

/* What the handlers have seen */
static int kernel_exceptions;
static int forks;
static int thread_runs;
static int syscalls;
static int user_exceptions;
static int interrupts;
static int bad_interrupts;
static int exit_status = -1;

static void print(const char *text)
{
    while (*text != '\0') {
        put_char(*text++);
    }
}

static void check(const char *name, int is_right)
{
    print(is_right ? "ok      " : "FAILED  ");
    print(name);
    print("\n");
    if (!is_right) {
        ++failures;
    }
}

/* The address at which user mode reaches what the kernel has at `addr`: the
   kernel of the test runs in the upper half of the addresses, the window
   onto the same memory. */
static unsigned long user_addr(void *addr)
{
    return (unsigned long) addr & 0x7fffffff;
}

static int are_equal(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

/* The frame of a task is the top of its kernel stack. */
static struct pt_regs *task_regs(struct task_struct *task)
{
    return (struct pt_regs *) ((char *) task->stack + THREAD_SIZE) - 1;
}

/* Builds the kernel stack of a task that has never run, as `copy_thread` of
   the kernel does. */
static void make_task(struct task_struct *task, unsigned long *stack, void (*fn)(void *), void *fn_arg)
{
    task->stack = stack;

    struct pt_regs *regs = task_regs(task);
    struct switch_frame *frame = (struct switch_frame *) regs - 1;

    for (unsigned i = 0; i < sizeof(*regs) / sizeof(unsigned long); ++i) {
        ((unsigned long *) regs)[i] = 0;
    }
    frame->r4 = (unsigned long) fn;
    frame->r5 = (unsigned long) fn_arg;
    frame->r6 = 0;
    frame->r7 = 0;
    frame->fp = 0;
    frame->lr = (unsigned long) ret_from_fork_asm;

    task->thread.sp = (unsigned long) frame;
}

static void thread_fn(void *arg)
{
    ++thread_runs;
    check("a kernel thread gets its argument", (unsigned long) arg == 0x7777);
    check("a kernel thread is the current task", current_task == &thread_task);

    __switch_to(&thread_task, &main_task);
}

void ret_from_fork(struct task_struct *prev, void (*fn)(void *), void *fn_arg, struct pt_regs *regs)
{
    ++forks;
    check("a new task learns which task ran before", prev == &main_task);
    check("a new task gets the address of its frame", regs == task_regs(current_task));

    if (fn != NULL) {
        fn(fn_arg);
    }
}

void do_exception(struct pt_regs *regs)
{
    if (!user_mode(regs)) {
        ++kernel_exceptions;
        check("an exception in the kernel has its vector",
              regs_vector(regs) == CPU_EXCPT_INVALID_INSTR);
        check("an exception in the kernel has the address of its instruction",
              regs->ip == (unsigned long) kernel_invalid);
        check("an exception in the kernel has the registers",
              regs->r0 == 0x0101 && regs->r1 == 0x0202 && regs->r2 == 0x0303 && regs->r3 == 0x0404 &&
              regs->r4 == 0x0505 && regs->r5 == 0x0606 && regs->r6 == 0x0707 && regs->r7 == 0x0808 &&
              regs->fp == 0x0909 && regs->lr == 0x0a0a);
        check("an exception in the kernel has its frame below the stack pointer",
              kernel_stack_pointer(regs) > (unsigned long) init_thread_union &&
              kernel_stack_pointer(regs) <= (unsigned long) init_thread_union + THREAD_SIZE);
        check("the trap record is free in a handler", read_cr0() == KERNEL_CR0);
    } else if (user_exceptions == 0) {
        ++user_exceptions;
        check("a privileged instruction of a program has its vector",
              regs_vector(regs) == CPU_EXCPT_PRIVILEGED);
        check("a privileged instruction of a program has its address",
              regs->ip == user_addr(user_privileged));
    } else {
        ++user_exceptions;
        check("a misaligned access of a program has its vector",
              regs_vector(regs) == CPU_EXCPT_MISALIGNED);
        check("a misaligned access of a program has its address",
              regs->ip == user_addr(user_misaligned) && regs->addr == 0x1001);
    }

    /* The instruction is not run again */
    regs->ip += CPU_INST_SIZE;
}

void do_int(struct pt_regs *regs)
{
    if (regs_int_number(regs) == INT_EXIT) {
        exit_status = regs->r0;
        __switch_to(&program_task, &main_task);
    }

    ++syscalls;
    check("a system call comes from user mode", user_mode(regs));
    check("a system call has its vector and its number",
          regs_vector(regs) == CPU_EXCPT_INT && regs_int_number(regs) == INT_SYSCALL);
    check("a system call has the registers",
          regs->r0 == 0x0abc && regs->r1 == 0x1111 && regs->r2 == 0x2222 && regs->r3 == 0x3333 &&
          regs->r4 == 0x4444 && regs->r5 == 0x5555 && regs->r6 == 0x6666 && regs->r7 == 0x04d2 &&
          regs->fp == 0x7777 && regs->lr == 0x0888);
    check("a system call has the first argument twice", regs->orig_r0 == 0x0abc);
    check("a system call has the stack pointer of the program",
          regs->sp == user_addr(&user_stack[64 - 2]));
    check("a system call continues after its instruction",
          regs->ip == user_addr(user_after_syscall));
    check("a system call has its frame on the top of the kernel stack",
          regs == task_regs(&program_task));

    /* The task sleeps in the call, as one that waits for a device does */
    struct task_struct *last = __switch_to(&program_task, &main_task);
    check("a task that runs again learns which task ran before", last == &main_task);

    /* The result, and a stack pointer that the program must find changed */
    regs->r0 = 0x5a5a;
    regs->sp += sizeof(unsigned long);
}

/* The timer may have asked before its line was opened, and then it
   interrupts twice while the kernel waits once: the handler prints nothing,
   so that the output does not depend on it. */
void do_irq(struct pt_regs *regs)
{
    ++interrupts;
    if (regs_vector(regs) != CPU_EXCPTS + PIT_IRQ || user_mode(regs)) {
        ++bad_interrupts;
    }
}

static void check_start(void)
{
    unsigned long local;
    unsigned long *ivt = (unsigned long *) PAGE_OFFSET;
    int is_cleared = 1;
    int are_vectors_right = 1;

    for (unsigned i = 0; i < sizeof(cleared) / sizeof(cleared[0]); ++i) {
        if (cleared[i] != 0) {
            is_cleared = 0;
        }
    }
    check("the variables without a value are zeros", is_cleared);
    check("the stack is the one of the first task",
          &local > init_thread_union && &local < init_thread_union + THREAD_SIZE / sizeof(unsigned long));
    check("the amount of RAM of the loader is kept", loader_ram_size == 0x30000);
    check("the command line is copied before its place is cleared",
          are_equal(boot_command_line, "console=test an") && loader_line[0] == '\0');
    check("the command line stays in its room",
          are_equal(boot_command_line + _COMMAND_LINE_SIZE, "????"));
    check("the control register is the kernel's", read_cr0() == KERNEL_CR0);

    for (unsigned vec = 0; vec < IVT_VECTORS; ++vec) {
        unsigned long handler = (unsigned long) handle_irq;
        if (vec == CPU_EXCPT_INT) {
            handler = (unsigned long) handle_int;
        } else if (vec < CPU_EXCPTS) {
            handler = (unsigned long) handle_exception;
        }
        if (ivt[vec] != handler) {
            are_vectors_right = 0;
        }
    }
    check("every vector has its handler", are_vectors_right);
}

void start_kernel(void)
{
    struct task_struct *last;

    current_task = &main_task;
    check_start();

    /* An exception in the kernel and back */
    check("the kernel goes on after an exception with its registers", trap_in_kernel() == 0);
    check("the exception of the kernel was one", kernel_exceptions == 1);

    /* A program: into user mode through the frame of a new task, a system
       call, and a switch back while the call sleeps */
    make_task(&program_task, program_stack, NULL, NULL);
    task_regs(&program_task)->ip = user_addr(user_program);
    task_regs(&program_task)->sp = user_addr(&user_stack[64]);
    task_regs(&program_task)->flags = CPU_FLAG_U | CPU_FLAG_I;

    last = __switch_to(&main_task, &program_task);
    check("the task that slept in a system call ran last", last == &program_task);
    check("the current task is the one that runs", current_task == &main_task);
    check("the program made one system call", syscalls == 1 && forks == 1);

    /* A kernel thread, which runs its function and switches back */
    make_task(&thread_task, thread_stack, thread_fn, (void *) 0x7777);
    last = __switch_to(&main_task, &thread_task);
    check("the kernel thread ran last", last == &thread_task && thread_runs == 1 && forks == 2);

    /* The program again: out of the system call with its result, two
       exceptions, and its end */
    last = __switch_to(&main_task, &program_task);
    check("the program ran to its end", last == &program_task && exit_status == 0);
    check("the program made two exceptions", user_exceptions == 2);

    /* An interrupt of the timer, which has run from the reset on */
    write_port(PIC_CMD_IO_PORT, PIC_CMD_SET_MASK);
    write_port(PIC_DATA_IO_PORT, PIC_MASK_ALL & ~(1 << PIT_IRQ));
    wait_for_interrupt();
    write_port(PIC_CMD_IO_PORT, PIC_CMD_SET_MASK);
    write_port(PIC_DATA_IO_PORT, PIC_MASK_ALL);
    check("the timer has interrupted the kernel", interrupts >= 1);
    check("an interrupt has the vector of its line and the mode it came from", bad_interrupts == 0);

    print(failures == 0 ? "PASSED\n" : "FAILED\n");
    halt(failures == 0 ? PASS_CODE : 1);
}

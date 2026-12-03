/*
    The offsets that the kernel's build writes for head.S and entry.S, by
    hand: the test is built with no kernel tree. harness.c checks each of
    them against the structure it stands for.
*/

#define PT_R0 0
#define PT_R1 4
#define PT_R2 8
#define PT_R3 12
#define PT_R4 16
#define PT_R5 20
#define PT_R6 24
#define PT_R7 28
#define PT_FP 32
#define PT_SP 36
#define PT_LR 40
#define PT_IP 44
#define PT_FLAGS 48
#define PT_CAUSE 52
#define PT_ADDR 56
#define PT_ORIG_R0 60
#define PT_SIZE 64

/* The task of the test starts with its `thread.sp` and `thread.array_used`. */
#define TASK_THREAD_SP 0
#define TASK_THREAD_ARRAY_USED 4
#define _THREAD_SIZE 8192

#define IVT_INT 24

/* The room of the `boot_command_line` of the test, less than its command line. */
#define _COMMAND_LINE_SIZE 16

/* TinyCC's linker names the variables without a value from `_edata` to `_end`. */
#define __bss_start _edata
#define __bss_stop _end

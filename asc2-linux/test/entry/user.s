# The program of the test, which runs in user mode, the code of the kernel
# that traps on purpose, and the instructions that C has no words for.
#
# The program is read through the lower half of the addresses, where user
# mode may fetch it, so it names no address of its own: every jump of it is
# relative. It tells the kernel how it went with `int 0x81` and a number in
# `r0`: 0 if every register was as it had to be.

.global user_program
.global user_after_syscall
.global user_privileged
.global user_misaligned
.global trap_in_kernel
.global kernel_invalid
.global read_cr0
.global write_port
.global wait_for_interrupt
.global halt

.section .text

user_program:
    # The stack of user mode works
    li 0x0123 r1
    push r1
    pop r2
    cmp 0x0123 r2
    jne _user_failed

    # Two words on the stack. The kernel of the test moves the stack
    # pointer of the program up by one of them during the system call, as
    # the kernel moves it for a signal.
    push 0x0aaa
    push 0x0bbb

    # A system call: the number in `r7`, an argument in `r0`, and a value
    # in every other register that the kernel must keep
    li 0x0abc r0
    li 0x1111 r1
    li 0x2222 r2
    li 0x3333 r3
    li 0x4444 r4
    li 0x5555 r5
    li 0x6666 r6
    li 0x04d2 r7
    li 0x7777 fp
    li 0x0888 lr
    int 0x80
user_after_syscall:
    cmp 0x5a5a r0
    jne _user_failed
    cmp 0x1111 r1
    jne _user_failed
    cmp 0x2222 r2
    jne _user_failed
    cmp 0x3333 r3
    jne _user_failed
    cmp 0x4444 r4
    jne _user_failed
    cmp 0x5555 r5
    jne _user_failed
    cmp 0x6666 r6
    jne _user_failed
    cmp 0x04d2 r7
    jne _user_failed
    cmp 0x7777 fp
    jne _user_failed
    cmp 0x0888 lr
    jne _user_failed
    pop r1
    cmp 0x0aaa r1
    jne _user_failed

    # Two exceptions, which the kernel of the test steps over
user_privileged:
    cli
    li 0x1001 r1
user_misaligned:
    lr 0(r1) r2

    li 0x0 r0
    int 0x81
_user_failed:
    li 0x1 r0
    int 0x81

# int trap_in_kernel(void)
#
# Gives every register a value, runs a word that is no instruction, which
# `do_exception` steps over, and returns 0 if every register still has its
# value.
trap_in_kernel:
    push lr
    push fp
    push r7
    push r6
    push r5
    push r4

    li 0x0101 r0
    li 0x0202 r1
    li 0x0303 r2
    li 0x0404 r3
    li 0x0505 r4
    li 0x0606 r5
    li 0x0707 r6
    li 0x0808 r7
    li 0x0909 fp
    li 0x0a0a lr
kernel_invalid:
    .long 0xffffffff
    cmp 0x0101 r0
    jne _kernel_failed
    cmp 0x0202 r1
    jne _kernel_failed
    cmp 0x0303 r2
    jne _kernel_failed
    cmp 0x0404 r3
    jne _kernel_failed
    cmp 0x0505 r4
    jne _kernel_failed
    cmp 0x0606 r5
    jne _kernel_failed
    cmp 0x0707 r6
    jne _kernel_failed
    cmp 0x0808 r7
    jne _kernel_failed
    cmp 0x0909 fp
    jne _kernel_failed
    cmp 0x0a0a lr
    jne _kernel_failed
    li 0x0 r0
    jmp _kernel_done
_kernel_failed:
    li 0x1 r0
_kernel_done:
    pop r4
    pop r5
    pop r6
    pop r7
    pop fp
    pop lr
    ret

# unsigned read_cr0(void)
read_cr0:
    mov cr0 r0
    ret

# void write_port(unsigned port, unsigned value)
write_port:
    lr 0(sp) r1
    lr 4(sp) r0
    outb r0 r1
    ret

# void wait_for_interrupt(void)
#
# What `arch_cpu_idle` of the kernel does.
wait_for_interrupt:
    sti
    hlt
    cli
    ret

# void halt(unsigned code)
#
# Stops the machine with the code in `r0`, where the runner of the test
# reads it: 0x600d if the test has passed.
halt:
    lr 0(sp) r0
    cli
_halt_again:
    hlt
    jmp _halt_again

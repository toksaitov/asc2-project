/* SPDX-License-Identifier: LGPL-2.1 OR MIT */
/*
 * Alm specific definitions for NOLIBC: the system call, the start of a
 * program, and vfork(). Alm is the instruction set of the Almurut II SoC.
 */

#ifndef _NOLIBC_ARCH_ALM_H
#define _NOLIBC_ARCH_ALM_H

#include <linux/sched.h>
#include <linux/signal.h>
#include <linux/unistd.h>

#include "compiler.h"
#include "crt.h"
#include "std.h"

/*
 * Syscalls for Alm:
 *   - registers are 32-bit
 *   - syscall number is passed in r7
 *   - arguments are in r0, r1, r2, r3, r4, r5
 *   - the system call is performed by calling int 0x80
 *   - syscall return comes in r0
 *   - the kernel keeps every other register
 *
 * The vector is that of Linux on x86, and the registers are those of the
 * EABI of ARM. The assembly is that of `asa`: the source comes first, the
 * destination last, and no comma stands between them.
 */

#define my_syscall0(num)                                                      \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0");                                   \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall1(num, arg1)                                                \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1),                                                 \
		  "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall2(num, arg1, arg2)                                          \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
	register long _arg2 __asm__ ("r1") = (long)(arg2);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1), "r"(_arg2),                                     \
		  "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall3(num, arg1, arg2, arg3)                                    \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
	register long _arg2 __asm__ ("r1") = (long)(arg2);                    \
	register long _arg3 __asm__ ("r2") = (long)(arg3);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1), "r"(_arg2), "r"(_arg3),                         \
		  "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall4(num, arg1, arg2, arg3, arg4)                              \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
	register long _arg2 __asm__ ("r1") = (long)(arg2);                    \
	register long _arg3 __asm__ ("r2") = (long)(arg3);                    \
	register long _arg4 __asm__ ("r3") = (long)(arg4);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1), "r"(_arg2), "r"(_arg3), "r"(_arg4),             \
		  "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall5(num, arg1, arg2, arg3, arg4, arg5)                        \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
	register long _arg2 __asm__ ("r1") = (long)(arg2);                    \
	register long _arg3 __asm__ ("r2") = (long)(arg3);                    \
	register long _arg4 __asm__ ("r3") = (long)(arg4);                    \
	register long _arg5 __asm__ ("r4") = (long)(arg5);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1), "r"(_arg2), "r"(_arg3), "r"(_arg4), "r"(_arg5), \
		  "r"(_num)                                                   \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

#define my_syscall6(num, arg1, arg2, arg3, arg4, arg5, arg6)                  \
({                                                                            \
	register long _num  __asm__ ("r7") = (num);                           \
	register long _arg1 __asm__ ("r0") = (long)(arg1);                    \
	register long _arg2 __asm__ ("r1") = (long)(arg2);                    \
	register long _arg3 __asm__ ("r2") = (long)(arg3);                    \
	register long _arg4 __asm__ ("r3") = (long)(arg4);                    \
	register long _arg5 __asm__ ("r4") = (long)(arg5);                    \
	register long _arg6 __asm__ ("r5") = (long)(arg6);                    \
									      \
	__asm__ volatile (                                                    \
		"int 0x80\n"                                                  \
		: "=r"(_arg1)                                                 \
		: "r"(_arg1), "r"(_arg2), "r"(_arg3), "r"(_arg4), "r"(_arg5), \
		  "r"(_arg6), "r"(_num)                                       \
		: "memory", "cc"                                              \
	);                                                                    \
	_arg1;                                                                \
})

/*
 * startup code
 *
 * The kernel starts a program with `sp` at argc, and argv and envp after it.
 * C takes its arguments on the stack, so the address of argc is pushed for
 * _start_c(), which does not return. `fp` is 0 for whoever walks the frames:
 * no frame is before this one.
 */
void __attribute__((weak, noreturn)) __nolibc_entrypoint __no_stack_protector _start(void)
{
	__asm__ volatile (
		"li 0x0 fp\n"        /* the last frame of the chain                */
		"mov sp r0\n"        /* the address of argc, as arg1 of _start_c   */
		"push r0\n"
		"call _start_c\n"    /* transfer to c runtime                      */
		"hlt\n"              /* privileged: ends a program that came back  */
	);
	__nolibc_entrypoint_epilogue();
}

/*
 * vfork()
 *
 * The kernel has no vfork of its own for a new machine: it is clone() with
 * the memory shared and the parent asleep until the child has called
 * execve() or _exit(). The child gets no stack, so it runs on its parent's.
 *
 * A child that returned from a function would leave its parent to return
 * through a frame that the child has since written over. So the call is
 * expanded in the function that calls vfork(): sys_vfork() here, and vfork()
 * of sys.h by the declaration below, which comes before its definition.
 */
static __attribute__((unused, always_inline)) inline
pid_t sys_vfork(void)
{
	return my_syscall5(__NR_clone, CLONE_VM | CLONE_VFORK | SIGCHLD, 0, 0, 0, 0);
}
#define sys_vfork sys_vfork

static __attribute__((unused, always_inline)) inline pid_t vfork(void);

#endif /* _NOLIBC_ARCH_ALM_H */

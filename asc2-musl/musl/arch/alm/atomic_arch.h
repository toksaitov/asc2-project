/*
 * Atomics on Alm, which has no compare-and-swap: the kernel does it in the
 * system call `atomic_cmpxchg_32`, as on m68k without `cas`. Every other
 * atomic of atomic.h is built from `a_cas`.
 */

/* The number of the call; a file may include atomic.h without syscall.h. */
#include <bits/syscall.h>

/*
 * One CPU, which runs its loads and stores in order and takes interrupts
 * between instructions: a barrier only keeps the compiler from moving
 * memory accesses across it.
 */
#define a_barrier a_barrier
static inline void a_barrier()
{
	__asm__ __volatile__ ("" : : : "memory");
}

/*
 * Stores s at p if p holds t, and returns what p held. The kernel reads and
 * writes the word with interrupts off; a bad address raises SIGSEGV.
 */
#define a_cas a_cas
static inline int a_cas(volatile int *p, int t, int s)
{
	register long r7 __asm__("r7") = __NR_atomic_cmpxchg_32;
	register long r0 __asm__("r0") = (long)p;
	register long r1 __asm__("r1") = t;
	register long r2 __asm__("r2") = s;
	__asm__ __volatile__ ("int 0x80"
		: "=r"(r0) : "r"(r7), "0"(r0), "r"(r1), "r"(r2) : "memory");
	return r0;
}

/*
 * The thread pointer. Alm has no register for it, so the kernel keeps it in
 * the thread's `thread_info`, as on m68k: `set_thread_area` sets it, which
 * __set_thread_area.c does, and `get_thread_area` reads it.
 */
static inline uintptr_t __get_tp()
{
	return __syscall(SYS_get_thread_area);
}

/*
 * The thread pointer points just past the `struct pthread` of the thread,
 * and the thread's TLS follows it, as on riscv32. No compiler for Alm has a
 * TLS model yet; one that comes must place `__thread` data so.
 */
#define TLS_ABOVE_TP
#define GAP_ABOVE_TP 0

/* The program counter in the registers that a signal handler gets. */
#define MC_PC __gregs[11]

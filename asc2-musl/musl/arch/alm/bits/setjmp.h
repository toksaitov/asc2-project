/*
 * What setjmp keeps: the registers that a function must give back, r4 to r7,
 * fp and sp, and the return address in lr, in that order.
 */
typedef unsigned long __jmp_buf[7];

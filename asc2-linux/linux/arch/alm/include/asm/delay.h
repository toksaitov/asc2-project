/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Waiting. The bridge has a clock that counts microseconds, so a delay reads
 * the clock until the time has passed and needs no calibrated loop.
 */
#ifndef _ASM_ALM_DELAY_H
#define _ASM_ALM_DELAY_H

void __delay(unsigned long loops);
void __udelay(unsigned long usecs);

#define udelay(usecs)	__udelay(usecs)
#define ndelay(nsecs)	__udelay(DIV_ROUND_UP((nsecs), 1000))

#endif /* _ASM_ALM_DELAY_H */

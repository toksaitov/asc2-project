/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ASM_ALM_TIMEX_H
#define _ASM_ALM_TIMEX_H

/*
 * The driver of the timer. `time_init` calls it; it starts the tick. Without
 * the driver the function does nothing and the kernel has no tick.
 */
void alm_pit_init(void);

#include <asm-generic/timex.h>

#endif /* _ASM_ALM_TIMEX_H */

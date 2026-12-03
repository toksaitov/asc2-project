/*
 * A stand-in for `target/alm/cpu.h` in the host program of this folder:
 * the fields of the CPU's state that the helpers of the dot-product unit
 * use, with their types there. The Makefile takes ALM_DOT_ROWS from the
 * real file.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_CPU_H
#define ALM_CPU_H

typedef struct CPUArchState {
    uint32_t r[8];
    uint32_t dot_w[ALM_DOT_ROWS];
    uint32_t dot_x[ALM_DOT_ROWS];
    bool dot_used;
} CPUAlmState;

#endif

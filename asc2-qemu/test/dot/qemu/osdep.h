/*
 * A stand-in for QEMU's `qemu/osdep.h` in the host program of this folder:
 * the headers of the C library and the macro that `dot_helper.c` uses.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef QEMU_OSDEP_H
#define QEMU_OSDEP_H

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))

#endif

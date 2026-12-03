/*
 * What uname and mlockall answer for an Alm process.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_TARGET_SYSCALL_H
#define ALM_TARGET_SYSCALL_H

#define UNAME_MACHINE "alm"
#define UNAME_MINIMUM_RELEASE "2.6.32"

#define TARGET_MCL_CURRENT 1
#define TARGET_MCL_FUTURE  2
#define TARGET_MCL_ONFAULT 4

#define MMAP_SHIFT TARGET_PAGE_BITS

#endif /* ALM_TARGET_SYSCALL_H */

/*
 * A stand-in for QEMU's `exec/helper-proto.h` in the host program of this
 * folder: a prototype for each helper of `helper-dot.h.inc`, made from its
 * declaration as QEMU makes it, so that the helpers and the program that
 * calls them agree with the declarations the translation uses.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HELPER_PROTO_H
#define HELPER_PROTO_H

#define dh_ctype_i32  uint32_t
#define dh_ctype_void void
#define dh_ctype_env  CPUAlmState *
#define dh_ctype(t)   dh_ctype_##t

#define HELPER(name) helper_##name

#define DEF_HELPER_FLAGS_1(name, flags, ret, t1) \
    dh_ctype(ret) HELPER(name)(dh_ctype(t1));
#define DEF_HELPER_FLAGS_2(name, flags, ret, t1, t2) \
    dh_ctype(ret) HELPER(name)(dh_ctype(t1), dh_ctype(t2));
#define DEF_HELPER_FLAGS_3(name, flags, ret, t1, t2, t3) \
    dh_ctype(ret) HELPER(name)(dh_ctype(t1), dh_ctype(t2), dh_ctype(t3));

#define DEF_HELPER_1(name, ret, t1) DEF_HELPER_FLAGS_1(name, 0, ret, t1)
#define DEF_HELPER_2(name, ret, t1, t2) DEF_HELPER_FLAGS_2(name, 0, ret, t1, t2)
#define DEF_HELPER_3(name, ret, t1, t2, t3) DEF_HELPER_FLAGS_3(name, 0, ret, t1, t2, t3)

#include "../../../target/alm/helper-dot.h.inc"

#endif

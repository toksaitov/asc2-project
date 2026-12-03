//===-- AlmTargetInfo.h - Alm target registration ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The entry of Alm in LLVM's registry of targets. Every other part of the
// target registers itself on this object.

#ifndef LLVM_LIB_TARGET_ALM_TARGETINFO_ALMTARGETINFO_H
#define LLVM_LIB_TARGET_ALM_TARGETINFO_ALMTARGETINFO_H

namespace llvm {

class Target;

Target &getTheAlmTarget();

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_TARGETINFO_ALMTARGETINFO_H

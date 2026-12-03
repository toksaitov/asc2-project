//===-- AlmSelectionDAGInfo.h - Alm SelectionDAG information ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The names of Alm's own nodes of the selection DAG, `AlmISD::CMP` and the
// others. TableGen writes them from the definitions in AlmPatterns.td.
// `memcpy` and `memset` are lowered as LLVM lowers them for any target: a
// few loads and stores for a small constant size, a call otherwise.

#ifndef LLVM_LIB_TARGET_ALM_ALMSELECTIONDAGINFO_H
#define LLVM_LIB_TARGET_ALM_ALMSELECTIONDAGINFO_H

#include "llvm/CodeGen/SelectionDAGTargetInfo.h"

#define GET_SDNODE_ENUM
#include "AlmGenSDNodeInfo.inc"

namespace llvm {

class AlmSelectionDAGInfo : public SelectionDAGGenTargetInfo {
public:
  AlmSelectionDAGInfo();
  ~AlmSelectionDAGInfo() override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMSELECTIONDAGINFO_H

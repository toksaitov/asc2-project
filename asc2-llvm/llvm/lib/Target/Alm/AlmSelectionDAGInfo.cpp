//===-- AlmSelectionDAGInfo.cpp - Alm SelectionDAG information --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The table of Alm's own nodes of the selection DAG, which TableGen writes
// from the definitions in AlmPatterns.td.

#include "AlmSelectionDAGInfo.h"

#define GET_SDNODE_DESC
#include "AlmGenSDNodeInfo.inc"

using namespace llvm;

AlmSelectionDAGInfo::AlmSelectionDAGInfo()
    : SelectionDAGGenTargetInfo(AlmGenSDNodeInfo) {}

AlmSelectionDAGInfo::~AlmSelectionDAGInfo() = default;

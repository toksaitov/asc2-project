# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

add_llvm_component_library(LLVMAlmDisassembler
  AlmDisassembler.cpp

  LINK_COMPONENTS
  AlmDesc
  AlmInfo
  CodeGenTypes
  MC
  MCDisassembler
  Support

  ADD_TO_COMPONENT
  Alm
  )

# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The Alm target: the tables that TableGen writes from `Alm.td`, the code
# generator, and the directories of the assembler's parts.

add_llvm_component_group(Alm)

set(LLVM_TARGET_DEFINITIONS Alm.td)

tablegen(LLVM AlmGenAsmMatcher.inc -gen-asm-matcher)
tablegen(LLVM AlmGenAsmWriter.inc -gen-asm-writer)
tablegen(LLVM AlmGenCallingConv.inc -gen-callingconv)
tablegen(LLVM AlmGenDAGISel.inc -gen-dag-isel)
tablegen(LLVM AlmGenDisassemblerTables.inc -gen-disassembler)
tablegen(LLVM AlmGenInstrInfo.inc -gen-instr-info)
tablegen(LLVM AlmGenMCCodeEmitter.inc -gen-emitter)
tablegen(LLVM AlmGenRegisterInfo.inc -gen-register-info)
tablegen(LLVM AlmGenSDNodeInfo.inc -gen-sd-node-info)
tablegen(LLVM AlmGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(AlmCommonTableGen)

add_llvm_target(AlmCodeGen
  AlmAsmPrinter.cpp
  AlmFrameLowering.cpp
  AlmInstrInfo.cpp
  AlmISelDAGToDAG.cpp
  AlmISelLowering.cpp
  AlmLongCalls.cpp
  AlmMCInstLower.cpp
  AlmRegisterInfo.cpp
  AlmSelectionDAGInfo.cpp
  AlmSubtarget.cpp
  AlmTargetMachine.cpp

  LINK_COMPONENTS
  AlmDesc
  AlmInfo
  Analysis
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  Scalar
  SelectionDAG
  Support
  Target
  TargetParser
  TransformUtils

  ADD_TO_COMPONENT
  Alm
  )

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)

//===-- UnwindAssemblyAlm.h - Unwind plans from Alm code --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The assembly profiler of Alm: it reads a function's code and makes a plan
// that unwinds the frame at every instruction, the prologue and the
// epilogues included. LLDB unwinds the innermost frame by this plan, since
// call frame information may hold only the rows that are true at a call.

#ifndef LLDB_SOURCE_PLUGINS_UNWINDASSEMBLY_ALM_UNWINDASSEMBLYALM_H
#define LLDB_SOURCE_PLUGINS_UNWINDASSEMBLY_ALM_UNWINDASSEMBLYALM_H

#include "lldb/Target/UnwindAssembly.h"
#include "lldb/lldb-private.h"

class UnwindAssemblyAlm : public lldb_private::UnwindAssembly {
public:
  ~UnwindAssemblyAlm() override = default;

  bool GetNonCallSiteUnwindPlanFromAssembly(
      lldb_private::AddressRange &func, lldb_private::Thread &thread,
      lldb_private::UnwindPlan &unwind_plan) override;

  bool
  AugmentUnwindPlanFromCallSite(lldb_private::AddressRange &func,
                                lldb_private::Thread &thread,
                                lldb_private::UnwindPlan &unwind_plan) override;

  bool GetFastUnwindPlan(lldb_private::AddressRange &func,
                         lldb_private::Thread &thread,
                         lldb_private::UnwindPlan &unwind_plan) override;

  bool
  FirstNonPrologueInsn(lldb_private::AddressRange &func,
                       const lldb_private::ExecutionContext &exe_ctx,
                       lldb_private::Address &first_non_prologue_insn) override;

  static lldb_private::UnwindAssembly *
  CreateInstance(const lldb_private::ArchSpec &arch);

  static void Initialize();

  static void Terminate();

  static llvm::StringRef GetPluginNameStatic() { return "alm"; }

  static llvm::StringRef GetPluginDescriptionStatic();

  llvm::StringRef GetPluginName() override { return GetPluginNameStatic(); }

private:
  UnwindAssemblyAlm(const lldb_private::ArchSpec &arch)
      : lldb_private::UnwindAssembly(arch) {}
};

#endif // LLDB_SOURCE_PLUGINS_UNWINDASSEMBLY_ALM_UNWINDASSEMBLYALM_H

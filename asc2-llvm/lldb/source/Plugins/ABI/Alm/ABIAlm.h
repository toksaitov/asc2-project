//===-- ABIAlm.h - The Alm ABI for LLDB -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The ABI of Alm for LLDB. The DWARF numbers of the registers come from the
// target's MC layer (AlmRegisterInfo.td), which numbers r0-r7, fp, sp, lr,
// ip and flags 0 to 12, as the debug server does. LLDB unwinds the innermost
// frame by the plan that UnwindAssemblyAlm makes from the function's code,
// and the callers by the program's call frame information, then by that
// plan, and last by the ABI's plans: the one at a function's entry and the
// one of the frame chain. The ABI calls no function in the target, so an
// expression runs in LLDB's interpreter or not at all.

#ifndef LLDB_SOURCE_PLUGINS_ABI_ALM_ABIALM_H
#define LLDB_SOURCE_PLUGINS_ABI_ALM_ABIALM_H

#include "lldb/Target/ABI.h"
#include "lldb/lldb-private.h"

class ABIAlm : public lldb_private::MCBasedABI {
public:
  ~ABIAlm() override = default;

  size_t GetRedZoneSize() const override { return 0; }

  bool PrepareTrivialCall(lldb_private::Thread &thread, lldb::addr_t sp,
                          lldb::addr_t func_addr, lldb::addr_t return_addr,
                          llvm::ArrayRef<lldb::addr_t> args) const override;

  bool GetArgumentValues(lldb_private::Thread &thread,
                         lldb_private::ValueList &values) const override;

  lldb_private::Status
  SetReturnValueObject(lldb::StackFrameSP &frame_sp,
                       lldb::ValueObjectSP &new_value) override;

  lldb::ValueObjectSP
  GetReturnValueObjectImpl(lldb_private::Thread &thread,
                           lldb_private::CompilerType &type) const override;

  lldb::UnwindPlanSP CreateFunctionEntryUnwindPlan() override;
  lldb::UnwindPlanSP CreateDefaultUnwindPlan() override;

  bool RegisterIsVolatile(const lldb_private::RegisterInfo *reg_info) override;

  // The stack holds words, and an instruction is one word.
  bool CallFrameAddressIsValid(lldb::addr_t cfa) override {
    return (cfa & 3) == 0;
  }
  bool CodeAddressIsValid(lldb::addr_t pc) override { return (pc & 3) == 0; }

  static void Initialize();
  static void Terminate();
  static lldb::ABISP CreateInstance(lldb::ProcessSP process_sp,
                                    const lldb_private::ArchSpec &arch);
  static llvm::StringRef GetPluginNameStatic() { return "alm"; }

  llvm::StringRef GetPluginName() override { return GetPluginNameStatic(); }

protected:
  uint32_t GetGenericNum(llvm::StringRef name) override;

private:
  using lldb_private::MCBasedABI::MCBasedABI; // Call CreateInstance instead.
};

#endif // LLDB_SOURCE_PLUGINS_ABI_ALM_ABIALM_H

//===-- ABIAlm.cpp - The Alm ABI for LLDB ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Alm ABI for LLDB: the roles of the registers, the plans that unwind a
// frame where the program has no call frame information, and the result of
// a function. The calling convention is AlmCallingConv.td's: the arguments
// on the stack, the result in r0 and r1, r4-r7 and fp kept by the callee,
// and the return address in lr.

#include "ABIAlm.h"

#include "lldb/Core/PluginManager.h"
#include "lldb/Symbol/UnwindPlan.h"
#include "lldb/Target/Process.h"
#include "lldb/Target/RegisterContext.h"
#include "lldb/Target/Thread.h"
#include "lldb/Utility/ConstString.h"
#include "lldb/Utility/DataBufferHeap.h"
#include "lldb/Utility/DataExtractor.h"
#include "lldb/Utility/RegisterValue.h"
#include "lldb/Utility/Status.h"
#include "lldb/ValueObject/ValueObject.h"
#include "lldb/ValueObject/ValueObjectConstResult.h"

#include "llvm/ADT/StringSwitch.h"
#include "llvm/TargetParser/Triple.h"

#include <optional>

using namespace lldb;
using namespace lldb_private;

LLDB_PLUGIN_DEFINE(ABIAlm)

// The DWARF numbers of the registers that the plans and the results name,
// those of AlmRegisterInfo.td and of the debug interface.
enum {
  dwarf_r0 = 0,
  dwarf_r1 = 1,
  dwarf_fp = 8,
  dwarf_sp = 9,
  dwarf_lr = 10,
  dwarf_ip = 11,
};

ABISP ABIAlm::CreateInstance(ProcessSP process_sp, const ArchSpec &arch) {
  if (arch.GetTriple().getArch() != llvm::Triple::alm)
    return ABISP();
  return ABISP(new ABIAlm(std::move(process_sp), MakeMCRegisterInfo(arch)));
}

void ABIAlm::Initialize() {
  PluginManager::RegisterPlugin(GetPluginNameStatic(), "The Alm ABI",
                                CreateInstance);
}

void ABIAlm::Terminate() { PluginManager::UnregisterPlugin(CreateInstance); }

uint32_t ABIAlm::GetGenericNum(llvm::StringRef name) {
  return llvm::StringSwitch<uint32_t>(name)
      .Case("ip", LLDB_REGNUM_GENERIC_PC)
      .Case("sp", LLDB_REGNUM_GENERIC_SP)
      .Case("fp", LLDB_REGNUM_GENERIC_FP)
      .Case("lr", LLDB_REGNUM_GENERIC_RA)
      .Case("flags", LLDB_REGNUM_GENERIC_FLAGS)
      .Default(LLDB_INVALID_REGNUM);
}

// A call keeps sp, fp and r4-r7; it may change r0-r3, lr and the flags.
bool ABIAlm::RegisterIsVolatile(const RegisterInfo *reg_info) {
  if (!reg_info)
    return false;
  return llvm::StringSwitch<bool>(reg_info->name)
      .Cases({"r0", "r1", "r2", "r3"}, true)
      .Cases({"lr", "flags"}, true)
      .Default(false);
}

// The plan at the first instruction of a function, before `push lr`: the
// caller's `sp` is the CFA, and the return address is still in `lr`.
UnwindPlanSP ABIAlm::CreateFunctionEntryUnwindPlan() {
  UnwindPlan::Row row;
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 0);
  row.SetRegisterLocationToRegister(dwarf_ip, dwarf_lr, true);
  row.SetRegisterLocationToIsCFAPlusOffset(dwarf_sp, 0, true);

  auto plan_sp = std::make_shared<UnwindPlan>(eRegisterKindDWARF);
  plan_sp->AppendRow(std::move(row));
  plan_sp->SetSourceName("alm at-func-entry default");
  plan_sp->SetSourcedFromCompiler(eLazyBoolNo);
  plan_sp->SetUnwindPlanForSignalTrap(eLazyBoolNo);
  return plan_sp;
}

// The plan of the frame chain, for a function with no call frame
// information, after its prologue. `fp` points to the caller's `fp`, the
// return address lies above it, and the CFA, the caller's `sp`, above both:
//
//     fp + 8   the arguments, the CFA
//     fp + 4   lr, the return address
//     fp + 0   the caller's fp
//
// Where the prologue keeps r4-r7 depends on the size of the locals, so the
// plan does not know them in the caller's frame.
UnwindPlanSP ABIAlm::CreateDefaultUnwindPlan() {
  UnwindPlan::Row row;
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_fp, 8);
  row.SetRegisterLocationToAtCFAPlusOffset(dwarf_fp, -8, true);
  row.SetRegisterLocationToAtCFAPlusOffset(dwarf_ip, -4, true);
  row.SetRegisterLocationToIsCFAPlusOffset(dwarf_sp, 0, true);
  row.SetUnspecifiedRegistersAreUndefined(true);

  auto plan_sp = std::make_shared<UnwindPlan>(eRegisterKindDWARF);
  plan_sp->AppendRow(std::move(row));
  plan_sp->SetSourceName("alm frame chain");
  plan_sp->SetSourcedFromCompiler(eLazyBoolNo);
  plan_sp->SetUnwindPlanValidAtAllInstructions(eLazyBoolNo);
  plan_sp->SetUnwindPlanForSignalTrap(eLazyBoolNo);
  return plan_sp;
}

// LLDB calls no function in the target: expressions run in its own
// interpreter.
bool ABIAlm::PrepareTrivialCall(Thread &thread, addr_t sp, addr_t func_addr,
                                addr_t return_addr,
                                llvm::ArrayRef<addr_t> args) const {
  return false;
}

bool ABIAlm::GetArgumentValues(Thread &thread, ValueList &values) const {
  return false;
}

Status ABIAlm::SetReturnValueObject(StackFrameSP &frame_sp,
                                    ValueObjectSP &new_value) {
  return Status::FromErrorString("Alm does not set return values");
}

// The result of the function that has just returned, read at the
// instruction after its `call`, where `finish` stops. A number, a pointer
// or an enumeration of up to 4 bytes is in r0, and one of 8 bytes, a `long
// long` or a `double`, has its lower half in r0 and its upper half in r1; a
// `float` and a `double` are kept there as their bits, since the machine has
// no floating-point registers. A structure, a union or a complex number is
// in memory, at the address the caller passed as the hidden first argument.
// The caller has not yet removed the arguments, so that address is the word
// at `sp`. The value is copied, so that it stays as it was when the program
// goes on.
ValueObjectSP ABIAlm::GetReturnValueObjectImpl(Thread &thread,
                                               CompilerType &type) const {
  if (!type)
    return ValueObjectSP();
  ProcessSP process_sp = thread.GetProcess();
  RegisterContextSP reg_ctx = thread.GetRegisterContext();
  if (!process_sp || !reg_ctx)
    return ValueObjectSP();

  std::optional<uint64_t> byte_size =
      llvm::expectedToOptional(type.GetByteSize(&thread));
  if (!byte_size || *byte_size == 0)
    return ValueObjectSP();

  const uint32_t flags = type.GetTypeInfo();
  auto data_sp = std::make_shared<DataBufferHeap>(*byte_size, 0);
  if (type.IsAggregateType() || (flags & eTypeIsComplex)) {
    Status error;
    addr_t place = process_sp->ReadPointerFromMemory(reg_ctx->GetSP(), error);
    if (error.Fail() ||
        process_sp->ReadMemory(place, data_sp->GetBytes(), *byte_size,
                               error) != *byte_size)
      return ValueObjectSP();
  } else if (flags & (eTypeIsScalar | eTypeIsPointer | eTypeIsEnumeration)) {
    if (*byte_size > 8)
      return ValueObjectSP();
    const RegisterInfo *r0 =
        reg_ctx->GetRegisterInfo(eRegisterKindDWARF, dwarf_r0);
    const RegisterInfo *r1 =
        reg_ctx->GetRegisterInfo(eRegisterKindDWARF, dwarf_r1);
    if (!r0 || !r1)
      return ValueObjectSP();
    // A register that cannot be read gives no result, never a zero.
    RegisterValue low, high;
    if (!reg_ctx->ReadRegister(r0, low))
      return ValueObjectSP();
    uint64_t bits = low.GetAsUInt32();
    if (*byte_size > 4) {
      if (!reg_ctx->ReadRegister(r1, high))
        return ValueObjectSP();
      bits |= uint64_t(high.GetAsUInt32()) << 32;
    }
    // The machine is little-endian: the low bytes of the registers are the
    // value, whatever its size.
    for (uint64_t i = 0; i < *byte_size; i++)
      data_sp->GetBytes()[i] = (bits >> (8 * i)) & 0xff;
  } else {
    return ValueObjectSP();
  }

  DataExtractor data(data_sp, eByteOrderLittle, 4);
  return ValueObjectConstResult::Create(&thread, type, ConstString(""), data);
}

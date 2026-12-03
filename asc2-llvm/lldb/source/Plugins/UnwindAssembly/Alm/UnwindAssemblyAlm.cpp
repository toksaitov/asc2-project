//===-- UnwindAssemblyAlm.cpp - Unwind plans from Alm code ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The profiler knows the frame that AlmFrameLowering builds, and the one of
// GCC (asc2-gcc/gcc/config/alm/alm.cc), which pushes r4-r7 instead of
// storing them:
//
//     push lr              CFA = sp + 4, ip at CFA - 4
//     push fp              CFA = sp + 8, fp at CFA - 8
//     mov sp fp            CFA = fp + 8
//     push rN              GCC: r4-r7 at CFA - 12, each next one 4 below
//     sub N sp             or `li N r3`, `lih N r3`, `sub r3 sp`
//     and M sp             only when the frame is realigned
//     sr rN off(fp)        r4-r7 at CFA + off - 8
//     mov sp r7            only when the frame has a base pointer
//     ...
//     lr off(fp) rN        r4-r7 back from their slots
//     mov fp sp            CFA = sp + 8
//     pop fp               CFA = sp + 4, fp restored
//     pop lr               CFA = sp, the return address in lr
//     ret
//
// A function that does not begin with `push lr` keeps no frame: the CFA is
// sp throughout, and its return address stays in lr until it calls. A row
// with no rule for ip leaves it to the return address register of the plan,
// lr, which LLDB reads only in the innermost frame: in a caller's frame lr
// holds the address after the caller's own call, and the walk ends there. A
// word that breaks the prologue's pattern ends the prologue, and the plan
// then holds the rows made so far. GCC's room for the locals after the
// pushes, `add -N sp` or `li -N r0`, `lih -N r0` and `add r0 sp`, is such a
// word; it needs no row, since the CFA is reckoned from fp by then.

#include "UnwindAssemblyAlm.h"

#include "lldb/Core/Address.h"
#include "lldb/Core/PluginManager.h"
#include "lldb/Symbol/UnwindPlan.h"
#include "lldb/Target/Process.h"
#include "lldb/Target/Target.h"
#include "lldb/Target/Thread.h"
#include "lldb/Utility/ArchSpec.h"
#include "lldb/Utility/Status.h"

#include "llvm/Support/Endian.h"
#include "llvm/TargetParser/Triple.h"

#include <vector>

using namespace lldb;
using namespace lldb_private;

LLDB_PLUGIN_DEFINE(UnwindAssemblyAlm)

// The DWARF numbers of the registers, those of ABIAlm.cpp.
enum {
  dwarf_r3 = 3,
  dwarf_r4 = 4,
  dwarf_r7 = 7,
  dwarf_fp = 8,
  dwarf_sp = 9,
  dwarf_lr = 10,
  dwarf_ip = 11,
};

// A word holds the opcode in bits 7:0, B in 11:8, A in 15:12 and the
// immediate in 31:16. Bit 7 of the opcode selects the immediate form.
enum : uint32_t {
  op_push = 0x12, // push A
  op_sr = 0x14,   // sr A imm(B)
  op_lr = 0x18,   // lr imm(A) B
  op_sub = 0x22,  // sub A B
  op_and = 0x25,  // and A B
  op_li = 0x90,   // li imm B
  op_lih = 0x91,  // lih imm B
  op_subi = 0xa2, // sub imm B
  op_andi = 0xa5, // and imm B
};

// The whole words of the frame's fixed instructions.
enum : uint32_t {
  push_lr = 0x0000a012,
  push_fp = 0x00008012,
  mov_sp_fp = 0x00009810,
  mov_sp_r7 = 0x00009710,
  mov_fp_sp = 0x00008910,
  pop_fp = 0x00000813,
  pop_lr = 0x00000a13,
};

static uint32_t OpField(uint32_t word) { return word & 0xff; }
static uint32_t FieldB(uint32_t word) { return (word >> 8) & 0xf; }
static uint32_t FieldA(uint32_t word) { return (word >> 12) & 0xf; }
static int32_t Imm(uint32_t word) { return (int16_t)(word >> 16); }

static bool IsSaved(uint32_t reg) { return reg >= dwarf_r4 && reg <= dwarf_r7; }

// A word that the prologue may hold between `mov sp fp` and the stores:
// the change of sp and the loads of r3 that a large change needs.
static bool IsFrameSize(uint32_t word) {
  switch (OpField(word)) {
  case op_li:
  case op_lih:
    return FieldB(word) == dwarf_r3;
  case op_sub:
  case op_and:
  case op_subi:
  case op_andi:
    return FieldB(word) == dwarf_sp;
  default:
    return false;
  }
}

// The row where the return address is still in lr and the CFA is sp.
static UnwindPlan::Row EntryRow() {
  UnwindPlan::Row row;
  row.SetOffset(0);
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 0);
  row.SetRegisterLocationToIsCFAPlusOffset(dwarf_sp, 0, true);
  return row;
}

bool UnwindAssemblyAlm::GetNonCallSiteUnwindPlanFromAssembly(
    AddressRange &func, Thread &thread, UnwindPlan &unwind_plan) {
  const size_t size = func.GetByteSize();
  if (!func.GetBaseAddress().IsValid() || size == 0 || size % 4 != 0)
    return false;
  ProcessSP process_sp(thread.GetProcess());
  if (!process_sp)
    return false;
  std::vector<uint8_t> text(size);
  Status error;
  if (process_sp->GetTarget().ReadMemory(func.GetBaseAddress(), text.data(),
                                         size, error) != size)
    return false;

  const size_t count = size / 4;
  auto word = [&](size_t i) {
    return llvm::support::endian::read32le(text.data() + 4 * i);
  };

  unwind_plan.Clear();
  unwind_plan.SetRegisterKind(eRegisterKindDWARF);
  unwind_plan.SetReturnAddressRegister(dwarf_lr);
  unwind_plan.SetPlanValidAddressRanges({func});
  unwind_plan.SetSourceName("alm assembly insn profiling");
  unwind_plan.SetSourcedFromCompiler(eLazyBoolNo);
  unwind_plan.SetUnwindPlanValidAtAllInstructions(eLazyBoolYes);
  unwind_plan.SetUnwindPlanForSignalTrap(eLazyBoolNo);

  UnwindPlan::Row row = EntryRow();
  unwind_plan.AppendRow(row);

  // The three fixed instructions of the prologue, one row after each.
  if (count < 3 || word(0) != push_lr)
    return true;
  row.SetOffset(4);
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 4);
  row.SetRegisterLocationToAtCFAPlusOffset(dwarf_ip, -4, true);
  unwind_plan.AppendRow(row);
  if (word(1) != push_fp)
    return true;
  row.SetOffset(8);
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 8);
  row.SetRegisterLocationToAtCFAPlusOffset(dwarf_fp, -8, true);
  unwind_plan.AppendRow(row);
  if (word(2) != mov_sp_fp)
    return true;
  row.SetOffset(12);
  row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_fp, 8);
  unwind_plan.AppendRow(row);

  // The rest of the prologue. Only a save of r4-r7 changes the row; fp
  // holds the CFA - 8. The pushes right after `mov sp fp`, as GCC saves
  // the registers, put the first at fp - 4 and each next one 4 bytes
  // below; a store to the slot off(fp) puts its register at CFA + off - 8.
  size_t i = 3;
  int32_t pushed = 0; // the bytes that the pushes after `mov sp fp` took
  bool pushing = true;
  for (; i < count; i++) {
    const uint32_t w = word(i);
    UnwindPlan::Row::AbstractRegisterLocation loc;
    if (pushing && OpField(w) == op_push && FieldB(w) == 0 && Imm(w) == 0 &&
        IsSaved(FieldA(w)) && !row.GetRegisterInfo(FieldA(w), loc)) {
      pushed += 4;
      row.SetOffset(4 * (i + 1));
      row.SetRegisterLocationToAtCFAPlusOffset(FieldA(w), -8 - pushed, true);
      unwind_plan.AppendRow(row);
      continue;
    }
    pushing = false;
    if (IsFrameSize(w) || w == mov_sp_r7)
      continue;
    if (OpField(w) != op_sr || FieldB(w) != dwarf_fp || !IsSaved(FieldA(w)) ||
        row.GetRegisterInfo(FieldA(w), loc))
      break;
    row.SetOffset(4 * (i + 1));
    row.SetRegisterLocationToAtCFAPlusOffset(FieldA(w), Imm(w) - 8, true);
    unwind_plan.AppendRow(row);
  }
  const UnwindPlan::Row body = row;

  // The epilogues. A load of r4-r7 from its own slot belongs to one only
  // when a run of such loads ends at `mov fp sp`; elsewhere it is the
  // body's load of a local that shares nothing with a slot.
  auto is_restore = [&](uint32_t w) {
    UnwindPlan::Row::AbstractRegisterLocation loc;
    return OpField(w) == op_lr && FieldA(w) == dwarf_fp && IsSaved(FieldB(w)) &&
           body.GetRegisterInfo(FieldB(w), loc) && loc.IsAtCFAPlusOffset() &&
           loc.GetOffset() == Imm(w) - 8;
  };
  for (; i < count; i++) {
    size_t end = i;
    while (end < count && is_restore(word(end)))
      end++;
    if (end + 3 >= count || word(end) != mov_fp_sp ||
        word(end + 1) != pop_fp || word(end + 2) != pop_lr)
      continue;

    row = body;
    for (; i < end; i++) {
      row.SetOffset(4 * (i + 1));
      row.SetRegisterLocationToSame(FieldB(word(i)), true);
      unwind_plan.AppendRow(row);
    }
    row.SetOffset(4 * (end + 1));
    row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 8);
    unwind_plan.AppendRow(row);
    row.SetOffset(4 * (end + 2));
    row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 4);
    row.SetRegisterLocationToSame(dwarf_fp, true);
    unwind_plan.AppendRow(row);
    row.SetOffset(4 * (end + 3));
    row.GetCFAValue().SetIsRegisterPlusOffset(dwarf_sp, 0);
    row.RemoveRegisterInfo(dwarf_ip);
    unwind_plan.AppendRow(row);

    // The word after `pop lr` leaves the function; the code after it, if
    // any, is the body again.
    i = end + 3;
    if (i + 1 < count) {
      row = body;
      row.SetOffset(4 * (i + 1));
      unwind_plan.AppendRow(row);
    }
  }
  return true;
}

// The plans that LLDB augments come from x86's compilers only.
bool UnwindAssemblyAlm::AugmentUnwindPlanFromCallSite(
    AddressRange &func, Thread &thread, UnwindPlan &unwind_plan) {
  return false;
}

bool UnwindAssemblyAlm::GetFastUnwindPlan(AddressRange &func, Thread &thread,
                                          UnwindPlan &unwind_plan) {
  return false;
}

bool UnwindAssemblyAlm::FirstNonPrologueInsn(
    AddressRange &func, const ExecutionContext &exe_ctx,
    Address &first_non_prologue_insn) {
  return false;
}

UnwindAssembly *UnwindAssemblyAlm::CreateInstance(const ArchSpec &arch) {
  if (arch.GetMachine() == llvm::Triple::alm)
    return new UnwindAssemblyAlm(arch);
  return nullptr;
}

void UnwindAssemblyAlm::Initialize() {
  PluginManager::RegisterPlugin(GetPluginNameStatic(),
                                GetPluginDescriptionStatic(), CreateInstance);
}

void UnwindAssemblyAlm::Terminate() {
  PluginManager::UnregisterPlugin(CreateInstance);
}

llvm::StringRef UnwindAssemblyAlm::GetPluginDescriptionStatic() {
  return "Alm assembly language profiler plugin.";
}

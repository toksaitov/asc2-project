//===-- Alm.cpp - Alm relocations of lld ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The relocations of Alm in the linker `ld.lld`: the four kinds of
// asc2-emulated/asc.h, their range checks, and the thunks that carry a
// `call` or a `jmp` that does not reach its function.

#include "Symbols.h"
#include "SyntheticSections.h"
#include "Target.h"
#include "LinkerScript.h"
#include "OutputSections.h"
#include "Thunks.h"
#include "lld/Common/CommonLinkerContext.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::ELF;
using namespace llvm::support::endian;
using namespace lld;
using namespace lld::elf;

/*
    Every instruction is one 32-bit word stored with its low byte first: the
    opcode in bits 7:0, register B in bits 11:8, register A in bits 15:12 and
    a 16-bit immediate value in bits 31:16 (asc.h, Instruction Encoding). A
    relocation of Alm writes that immediate value, except R_ALM_32, which
    writes a word of data. S is the address of the symbol, A the addend of
    the record and P the address of the place:

        R_ALM_32     S + A                 a word of data
        R_ALM_LO16   the lower half of S + A, the immediate value of `li`
        R_ALM_HI16   the upper half of S + A, the immediate value of `lih`
        R_ALM_REL16  (S + A - P) / 4       the immediate value of a jump or
                                           `call` at P

    `li` extends the sign of its value and `lih` then replaces the upper
    half, so the pair loads any address with no correction of the upper half.

    A jump or `call` reaches -32768 to +32767 instructions from itself
    (128 KB). A `call` that does not reach goes to a thunk the linker places
    within its range, and the thunk jumps to the function through `r3`:

        li  S r3
        lih S r3
        jmp r3

    `lr` still holds the caller's return address. The thunk changes `r3`,
    which no argument and no result uses at a call (`asc2-tcc/Readme.md`),
    so the thunk is also right for a tail call: a `jmp` to the start of a
    symbol of type function. Any other jump that does not reach, to a global
    label too, is reported: it jumps inside a function, where `r3` may hold
    a value, and the compiler, not the linker, makes such a jump long. So is
    a `call` or a `jmp` to an address that is not a multiple of 4, which the
    thunk could not keep from the CPU.

    The linker writes the address into the thunk itself, and no input file
    has a relocation for it. With --emit-relocs, which keeps the relocations
    for a program that is moved after the link, such as a flat program of
    Linux, each thunk gets the pair R_ALM_LO16 and R_ALM_HI16 of its `li`
    and `lih` in a section of its own, `AlmThunkRelSection`, at the end of
    the output section of the relocations of the text that holds the thunk.
*/

// The opcodes of the thunk's instructions and of the instructions that a
// relocation R_ALM_REL16 may change (the `CPU_MNEM_` constants of asc.h,
// with `CPU_OPC_IMM` for the immediate form).
static constexpr uint8_t OPC_LI = 0x90;       // `li imm rB`
static constexpr uint8_t OPC_LIH = 0x91;      // `lih imm rB`
static constexpr uint8_t OPC_JMP_REG = 0x30;  // `jmp rA`
static constexpr uint8_t OPC_JMP_REL = 0xb0;  // `jmp label`
static constexpr uint8_t OPC_CALL_REL = 0xb1; // `call label`

static constexpr uint32_t THUNK_REG = 3; // `r3`

namespace {
class AlmThunk;

// The relocations of the thunks in one output section, with --emit-relocs:
// two records of Elf32_Rela for each thunk.
class AlmThunkRelSection final : public SyntheticSection {
public:
  AlmThunkRelSection(Ctx &ctx, StringRef name)
      : SyntheticSection(ctx, name, SHT_RELA, 0, 4) {
    entsize = RELA_SIZE;
  }
  size_t getSize() const override { return thunks.size() * 2 * RELA_SIZE; }
  void writeTo(uint8_t *buf) override;

  static constexpr size_t RELA_SIZE = 12;
  SmallVector<AlmThunk *, 0> thunks;
};

class Alm final : public TargetInfo {
public:
  Alm(Ctx &ctx);
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  bool needsThunk(RelExpr expr, RelType type, const InputFile *file,
                  uint64_t branchAddr, const Symbol &s,
                  int64_t a) const override;
  uint32_t getThunkSectionSpacing() const override;
  bool inBranchRange(RelType type, uint64_t src, uint64_t dst) const override;
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;

  // The sections of `AlmThunkRelSection`, by the output section of text
  DenseMap<OutputSection *, AlmThunkRelSection *> thunkRels;
};

class AlmThunk final : public Thunk {
public:
  AlmThunk(Ctx &ctx, Symbol &dest, int64_t addend)
      : Thunk(ctx, dest, addend) {}
  uint32_t size() override { return 12; }
  void writeTo(uint8_t *buf) override;
  void addSymbols(ThunkSection &isec) override;
};
} // namespace

Alm::Alm(Ctx &ctx) : TargetInfo(ctx) { needsThunks = true; }

RelExpr Alm::getRelExpr(RelType type, const Symbol &s,
                        const uint8_t *loc) const {
  switch (type) {
  case R_ALM_NONE:
    return R_NONE;
  case R_ALM_32:
  case R_ALM_LO16:
  case R_ALM_HI16:
    return R_ABS;
  case R_ALM_REL16:
    return R_PC;
  default:
    Err(ctx) << getErrorLoc(ctx, loc) << "unknown relocation (" << type.v
             << ") against symbol " << &s;
    return R_NONE;
  }
}

// A jump or a call needs a thunk when its target is out of its range. One to
// an undefined weak symbol goes to the next instruction (`relocate` below),
// which is always in range.
bool Alm::needsThunk(RelExpr expr, RelType type, const InputFile *file,
                     uint64_t branchAddr, const Symbol &s, int64_t a) const {
  if (type != R_ALM_REL16 || s.isUndefined())
    return false;
  return !inBranchRange(type, branchAddr, s.getVA(ctx, a));
}

// The linker places sections for thunks this far apart in a long text, which
// leaves 8 KB of the range of a jump for the thunks themselves.
uint32_t Alm::getThunkSectionSpacing() const { return 0x20000 - 0x2000; }

bool Alm::inBranchRange(RelType type, uint64_t src, uint64_t dst) const {
  int64_t offset = dst - src;
  return isInt<16>(offset >> 2);
}

void Alm::relocate(uint8_t *loc, const Relocation &rel, uint64_t val) const {
  switch (rel.type) {
  case R_ALM_32:
    write32le(loc, val);
    break;
  case R_ALM_LO16:
    write16le(loc + 2, val);
    break;
  case R_ALM_HI16:
    write16le(loc + 2, val >> 16);
    break;
  case R_ALM_REL16:
    // An undefined weak symbol is 0, which a jump or `call` far from 0 does
    // not reach. A program tests such a function's address before it calls
    // it, as in `if (f) f ();`, so the call is never made, and it goes to
    // the next instruction, as on ARM and AArch64. An undefined symbol that
    // is not weak has already been reported.
    if (rel.sym && rel.sym->isUndefined())
      val = 4;
    checkAlignment(ctx, loc, val, 4, rel);
    checkInt(ctx, loc, static_cast<int64_t>(val) >> 2, 16, rel);
    write16le(loc + 2, val >> 2);
    break;
  default:
    llvm_unreachable("unknown relocation");
  }
}

void AlmThunk::writeTo(uint8_t *buf) {
  uint64_t s = destination.getVA(ctx, addend);
  write32le(buf + 0, OPC_LI | THUNK_REG << 8);
  write32le(buf + 4, OPC_LIH | THUNK_REG << 8);
  write32le(buf + 8, OPC_JMP_REG | THUNK_REG << 12);
  ctx.target->relocateNoSym(buf + 0, R_ALM_LO16, s);
  ctx.target->relocateNoSym(buf + 4, R_ALM_HI16, s);
}

void AlmThunk::addSymbols(ThunkSection &isec) {
  addSymbol(ctx.saver.save("__AlmLongThunk_" + destination.getName()),
            STT_FUNC, 0, isec);
  if (!ctx.arg.emitRelocs)
    return;

  // The output section that holds the relocations of the thunk's text: the
  // one whose first input section relocates that text.
  OutputSection *text = isec.getParent();
  auto &thunkRels = static_cast<Alm &>(*ctx.target).thunkRels;
  AlmThunkRelSection *&rels = thunkRels[text];
  if (rels == nullptr) {
    for (OutputSection *os : ctx.outputSections) {
      if (os->type != SHT_RELA)
        continue;
      InputSection *first = getFirstInputSection(os);
      if (first == nullptr || isa<SyntheticSection>(first) ||
          first->getRelocatedSection()->getOutputSection() != text)
        continue;
      for (SectionCommand *cmd : llvm::reverse(os->commands)) {
        if (auto *isd = dyn_cast<InputSectionDescription>(cmd)) {
          rels = make<AlmThunkRelSection>(ctx, os->name);
          rels->parent = os;
          isd->sections.push_back(rels);
          break;
        }
      }
      break;
    }
    if (rels == nullptr) {
      Err(ctx) << "the thunk to " << destination.getName()
               << " has no section of relocations in " << text->name;
      return;
    }
  }
  rels->thunks.push_back(this);
}

// The records name the function as the relocations of the input files do:
// a symbol of a section gets the offset from its output section.
void AlmThunkRelSection::writeTo(uint8_t *buf) {
  for (AlmThunk *t : thunks) {
    uint64_t place = t->getThunkTargetSym()->getVA(ctx);
    int64_t a = t->addend;
    if (t->destination.type == STT_SECTION)
      a = t->destination.getVA(ctx, a) -
          cast<Defined>(t->destination).section->getOutputSection()->addr;
    uint32_t index = ctx.in.symTab->getSymbolIndex(t->destination);
    for (uint32_t type : {R_ALM_LO16, R_ALM_HI16}) {
      write32le(buf + 0, place);
      write32le(buf + 4, index << 8 | type);
      write32le(buf + 8, a);
      buf += RELA_SIZE;
      place += 4;
    }
  }
}

// The linker calls this function for each relocation that `needsThunk` above
// has asked a thunk for. A jump that is not a call or a tail call, and a
// target that is not a multiple of 4, are reported, and get a thunk only so
// that the linker goes on to report the rest.
std::unique_ptr<Thunk> elf::addThunkAlm(Ctx &ctx, const InputSection &isec,
                                        Relocation &rel) {
  uint8_t opcode = isec.content()[rel.offset];
  bool tailCall =
      opcode == OPC_JMP_REL && rel.addend == 0 && rel.sym->isFunc();
  uint64_t dst = rel.sym->getVA(ctx, rel.addend);

  if (opcode != OPC_CALL_REL && opcode != OPC_JMP_REL)
    Err(ctx) << isec.getLocation(rel.offset)
             << ": relocation R_ALM_REL16 out of range: the conditional jump "
                "to "
             << rel.sym
             << " is more than 32767 instructions away, and the linker adds "
                "no thunk for a conditional jump";
  else if (opcode == OPC_JMP_REL && !tailCall)
    Err(ctx) << isec.getLocation(rel.offset)
             << ": relocation R_ALM_REL16 out of range: the jump to "
             << rel.sym
             << " is more than 32767 instructions away, and the linker adds "
                "a thunk only for a call or a jump to the start of a function";
  else if (dst % 4 != 0)
    Err(ctx) << isec.getLocation(rel.offset)
             << ": improper alignment for relocation R_ALM_REL16 against "
             << rel.sym << ": 0x" << utohexstr(dst)
             << " is not aligned to 4 bytes";
  return std::make_unique<AlmThunk>(ctx, *rel.sym, rel.addend);
}

void elf::setAlmTargetInfo(Ctx &ctx) { ctx.target.reset(new Alm(ctx)); }

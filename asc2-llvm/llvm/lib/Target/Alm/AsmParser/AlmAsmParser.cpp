//===-- AlmAsmParser.cpp - Alm assembly parser ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parser of assembly in the syntax of `asa`: its instructions, whose
// operands are registers, numbers, memory and labels, and its directives. The
// rest of the syntax is LLVM's own: labels, `.global`, `.section`, `.align`,
// `.ascii`, `.asciz` and `.incbin`, which mean what they mean in `asa`, and
// the directives that the kernel's `.S` files use, as `.weak`, `.macro`,
// `.pushsection` and `.balign`.

#include "MCTargetDesc/AlmAsmBackend.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstBuilder.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectFileInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSection.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define DEBUG_TYPE "alm-asm-parser"

namespace {

// One operand of a line: the mnemonic, a register, a number, memory at a
// register plus a displacement, or a label, whose value the assembler or the
// linker fills in later.
class AlmOperand : public MCParsedAsmOperand {
  enum KindTy { Token, Register, Immediate, Memory, Expression } Kind;

  StringRef Tok;
  MCRegister Reg;               // the register, or the register of a memory operand
  int64_t Value;                // the number, or the displacement of a memory operand
  const MCExpr *Expr = nullptr; // the label
  SMLoc Start, End;

public:
  AlmOperand(KindTy Kind, StringRef Tok, MCRegister Reg, int64_t Value,
             SMLoc Start, SMLoc End)
      : Kind(Kind), Tok(Tok), Reg(Reg), Value(Value), Start(Start), End(End) {}

  static std::unique_ptr<AlmOperand> createToken(StringRef Tok, SMLoc Loc) {
    return std::make_unique<AlmOperand>(Token, Tok, MCRegister(), 0, Loc, Loc);
  }

  static std::unique_ptr<AlmOperand> createReg(MCRegister Reg, SMLoc Start,
                                               SMLoc End) {
    return std::make_unique<AlmOperand>(Register, "", Reg, 0, Start, End);
  }

  static std::unique_ptr<AlmOperand> createImm(int64_t Value, SMLoc Start,
                                               SMLoc End) {
    return std::make_unique<AlmOperand>(Immediate, "", MCRegister(), Value,
                                        Start, End);
  }

  static std::unique_ptr<AlmOperand> createMem(MCRegister Reg, int64_t Disp,
                                               SMLoc Start, SMLoc End) {
    return std::make_unique<AlmOperand>(Memory, "", Reg, Disp, Start, End);
  }

  static std::unique_ptr<AlmOperand> createExpr(const MCExpr *Expr,
                                                SMLoc Start, SMLoc End) {
    auto Op = std::make_unique<AlmOperand>(Expression, "", MCRegister(), 0,
                                           Start, End);
    Op->Expr = Expr;
    return Op;
  }

  bool isToken() const override { return Kind == Token; }
  bool isReg() const override { return Kind == Register; }
  bool isImm() const override {
    return Kind == Immediate || Kind == Expression;
  }
  bool isNumber() const { return Kind == Immediate; }
  bool isLabel() const { return Kind == Expression; }
  bool isDisplaced() const { return Kind == Memory; }

  StringRef getToken() const { return Tok; }
  MCRegister getReg() const override { return Reg; }
  int64_t getValue() const { return Value; }
  SMLoc getStartLoc() const override { return Start; }
  SMLoc getEndLoc() const override { return End; }

  // The kinds of operands that AlmInstrInfo.td names. The tables of TableGen
  // call these functions to find the instruction that takes the operands of
  // a line.

  // One of the thirteen registers of an instruction, and not a control
  // register or a register of the array.
  bool isAnyReg() const {
    return Kind == Register &&
           (getAlmMCRegisterClass(Alm::GPRRegClassID).contains(Reg) ||
            Reg == Alm::IP || Reg == Alm::FLAGS);
  }

  // A number is kept as 32 bits with a sign, so it is always an `Imm32`. A
  // label is an address of 32 bits, so `li` with a label is always the long
  // form, as in `asa`.
  bool isImm32() const { return Kind == Immediate || Kind == Expression; }
  bool isSImm16() const { return Kind == Immediate && isInt<16>(Value); }
  bool isUImm16() const { return Kind == Immediate && isUInt<16>(Value); }
  bool isUImm8() const { return Kind == Immediate && isUInt<8>(Value); }

  // A register alone is memory at the register, as `(fp)` and `0(fp)` are.
  bool isMem() const override {
    return (Kind == Memory && isInt<16>(Value)) || isAnyReg();
  }

  // The distance of a jump is a whole number of instructions that fits into
  // 16 bits with a sign. A label is checked when its distance is known.
  bool isTarget() const {
    return (Kind == Immediate && Value % 4 == 0 && isInt<16>(Value / 4)) ||
           Kind == Expression;
  }

  // The functions that put a matched operand into the instruction.

  void addRegOperands(MCInst &Inst, unsigned N) const {
    Inst.addOperand(MCOperand::createReg(Reg));
  }

  void addImmOperands(MCInst &Inst, unsigned N) const {
    if (Kind == Expression)
      Inst.addOperand(MCOperand::createExpr(Expr));
    else
      Inst.addOperand(MCOperand::createImm(Value));
  }

  void addMemOperands(MCInst &Inst, unsigned N) const {
    Inst.addOperand(MCOperand::createReg(Reg));
    Inst.addOperand(MCOperand::createImm(Value));
  }

  void print(raw_ostream &O, const MCAsmInfo &MAI) const override {
    switch (Kind) {
    case Token:
      O << "Token " << Tok;
      break;
    case Register:
      O << "Register " << Reg.id();
      break;
    case Immediate:
      O << "Immediate " << Value;
      break;
    case Memory:
      O << "Memory " << Value << '(' << Reg.id() << ')';
      break;
    case Expression:
      O << "Expression ";
      MAI.printExpr(O, *Expr);
      break;
    }
  }
};

class AlmAsmParser : public MCTargetAsmParser {
  // TableGen writes the functions that find an instruction by its mnemonic
  // and the kinds of its operands, and a register by its name.
#define GET_ASSEMBLER_HEADER
#include "AlmGenAsmMatcher.inc"

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;
  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;
  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;

  ParseStatus parseDirective(AsmToken DirectiveID) override;
  void doBeforeLabelEmit(MCSymbol *Symbol, SMLoc IDLoc) override;
  void onEndOfFile() override;

  bool isAsaNumber();
  bool parseNumber(int64_t &Value, SMLoc &EndLoc);
  bool parseBase(MCRegister &Reg);
  bool parseOperand(OperandVector &Operands);
  bool emitLongLoad(MCInst &Inst, SMLoc Loc, MCStreamer &Out);
  void emitInstruction(MCInst &Inst, SMLoc Loc, MCStreamer &Out);

  bool parseDataValue(const MCExpr *&Value);
  bool emitDataValue(const MCExpr *Value, unsigned Size, SMLoc Loc);
  ParseStatus parseDataDirective(unsigned Size);

public:
  // What the tables answer for an operand of the wrong kind: one name for
  // each kind of AlmInstrInfo.td that has a message of its own.
  enum AlmMatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "AlmGenAsmMatcher.inc"
#undef GET_OPERAND_DIAGNOSTIC_TYPES
  };

  AlmAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
               const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    MCAsmParserExtension::Initialize(Parser);
    setAvailableFeatures(ComputeAvailableFeatures(STI.getFeatureBits()));
  }
};

} // end anonymous namespace

static MCRegister MatchRegisterName(StringRef Name);

// The name of a register is written in lower case, as in `asa`.
ParseStatus AlmAsmParser::tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                           SMLoc &EndLoc) {
  const AsmToken &Tok = getTok();
  if (Tok.isNot(AsmToken::Identifier))
    return ParseStatus::NoMatch;

  Reg = MatchRegisterName(Tok.getIdentifier());
  if (!Reg)
    return ParseStatus::NoMatch;

  StartLoc = Tok.getLoc();
  EndLoc = Tok.getEndLoc();
  Lex();

  return ParseStatus::Success;
}

bool AlmAsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                 SMLoc &EndLoc) {
  if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(getTok().getLoc(), "a register is expected");

  return false;
}

// Reads a number as `asa` does: hexadecimal with the prefix `0x`, binary with
// `0b`, or decimal, also when it begins with a zero, with an optional minus
// sign. The number must fit in 32 bits, as an unsigned number or as a
// negative one; `0xffffffff` and `-1` are the same value.
bool AlmAsmParser::parseNumber(int64_t &Value, SMLoc &EndLoc) {
  SMLoc Loc = getTok().getLoc();
  bool IsNegative = parseOptionalToken(AsmToken::Minus);

  // LLVM takes a number that begins with a zero for an octal one, and `08`
  // for an error. It is decimal here, so the digits of both are read anew.
  const AsmToken &Tok = getTok();
  StringRef Digits = Tok.getString();
  bool IsDecimal = Tok.is(AsmToken::Error) && !Digits.empty() &&
                   all_of(Digits, [](char C) { return isDigit(C); });

  // The sign and the digits are one word.
  if ((Tok.isNot(AsmToken::Integer) && !IsDecimal) ||
      (IsNegative && Tok.getLoc().getPointer() != Loc.getPointer() + 1))
    return Error(Loc, "a number is expected");

  unsigned Radix = 10;
  if (Digits.consume_front_insensitive("0x"))
    Radix = 16;
  else if (Digits.consume_front_insensitive("0b"))
    Radix = 2;

  uint64_t Magnitude;
  if (Digits.getAsInteger(Radix, Magnitude) ||
      Magnitude > (IsNegative ? 0x80000000ull : 0xffffffffull))
    return Error(Loc, "the number does not fit in 32 bits");
  EndLoc = Tok.getEndLoc();

  // The parser reports the error of LLVM when it leaves such a number, so
  // the lexer leaves it.
  if (IsDecimal)
    getLexer().Lex();
  else
    Lex();

  Value = (int32_t)(uint32_t)(IsNegative ? 0 - Magnitude : Magnitude);
  return false;
}

// Whether the next number is one that LLVM reads otherwise than `asa`: a
// decimal number that begins with a zero, which LLVM takes for an octal one.
bool AlmAsmParser::isAsaNumber() {
  AsmToken Tok = getTok();
  if (Tok.is(AsmToken::Minus))
    Tok = getLexer().peekTok(/*ShouldSkipSpace=*/false);

  StringRef Digits = Tok.getString();
  if (Tok.is(AsmToken::Error))
    return !Digits.empty() && all_of(Digits, [](char C) { return isDigit(C); });
  return Tok.is(AsmToken::Integer) && Digits.size() > 1 && Digits[0] == '0' &&
         isDigit(Digits[1]);
}

// Reads the register of a memory operand, in its parentheses.
bool AlmAsmParser::parseBase(MCRegister &Reg) {
  SMLoc Start, End;

  Lex(); // the opening parenthesis
  if (parseRegister(Reg, Start, End))
    return true;
  if (!getAlmMCRegisterClass(Alm::GPRRegClassID).contains(Reg) &&
      Reg != Alm::IP && Reg != Alm::FLAGS)
    return Error(Start, "memory is at a register of the CPU");

  return parseToken(AsmToken::RParen, "a closing parenthesis is expected");
}

// Reads one operand: a register, a number, memory as `8(fp)` or `(fp)`, or a
// label. Operands are parted by spaces, so a displacement and its parenthesis
// have none between them. A number or a displacement may also be an
// expression in parentheses, as `(4 + 4)(fp)`.
//
// A name that is a register is the register, as in `asa`; a label with such
// a name, a global of C as `fp` among them, is written in quotes: `"fp"`.
// LLVM's local labels, as `1b` and `2f`, and `.` are labels too.
bool AlmAsmParser::parseOperand(OperandVector &Operands) {
  SMLoc Start = getTok().getLoc();
  SMLoc End;
  MCRegister Reg;
  int64_t Value = 0;

  if (tryParseRegister(Reg, Start, End).isSuccess()) {
    Operands.push_back(AlmOperand::createReg(Reg, Start, End));
    return false;
  }

  const AsmToken &Tok = getTok();
  bool IsLocalLabel = false;
  if (Tok.is(AsmToken::Integer)) {
    AsmToken Next = getLexer().peekTok(/*ShouldSkipSpace=*/false);
    IsLocalLabel = Next.is(AsmToken::Identifier) &&
                   (Next.getString() == "b" || Next.getString() == "f");
  }

  if (Tok.is(AsmToken::Identifier) || Tok.is(AsmToken::String) ||
      Tok.is(AsmToken::Dot) || IsLocalLabel) {
    const MCExpr *Expr;
    if (getParser().parseExpression(Expr, End))
      return true;

    if (const auto *Constant = dyn_cast<MCConstantExpr>(Expr))
      Operands.push_back(
          AlmOperand::createImm(Constant->getValue(), Start, End));
    else
      Operands.push_back(AlmOperand::createExpr(Expr, Start, End));
    return false;
  }

  // A number in parentheses is an expression, as the C preprocessor leaves
  // `(0x10 | 0x01)` in a kernel's `.S` file, and not the register of memory,
  // as in `(fp)`.
  bool IsBase = false;
  if (getTok().is(AsmToken::LParen)) {
    AsmToken Next = getLexer().peekTok();
    IsBase = Next.is(AsmToken::Identifier) &&
             MatchRegisterName(Next.getIdentifier());
  }

  if (getTok().is(AsmToken::LParen) && !IsBase) {
    const MCExpr *Expr;
    if (getParser().parseExpression(Expr, End))
      return true;

    int64_t Number;
    bool IsNumber = Expr->evaluateAsAbsolute(Number);
    bool IsDisplacement =
        getTok().is(AsmToken::LParen) && getTok().getLoc() == End;
    if (!IsNumber && IsDisplacement)
      return Error(Start, "a displacement is a number");
    if (!IsNumber) {
      Operands.push_back(AlmOperand::createExpr(Expr, Start, End));
      return false;
    }
    if (!isInt<32>(Number) && !isUInt<32>(Number))
      return Error(Start, "the number does not fit in 32 bits");
    Value = (int32_t)(uint32_t)Number;

    if (!IsDisplacement) {
      Operands.push_back(AlmOperand::createImm(Value, Start, End));
      return false;
    }
  } else if (getTok().isNot(AsmToken::LParen)) {
    if (parseNumber(Value, End))
      return true;

    if (getTok().isNot(AsmToken::LParen) || getTok().getLoc() != End) {
      Operands.push_back(AlmOperand::createImm(Value, Start, End));
      return false;
    }
  }

  if (parseBase(Reg))
    return true;

  End = getTok().getLoc();
  Operands.push_back(AlmOperand::createMem(Reg, Value, Start, End));
  return false;
}

// Reads the operands of an instruction to the end of its line. The tables
// then find the instruction: see matchAndEmitInstruction.
bool AlmAsmParser::parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                                    SMLoc NameLoc, OperandVector &Operands) {
  Operands.push_back(AlmOperand::createToken(Name, NameLoc));

  while (getTok().isNot(AsmToken::EndOfStatement)) {
    if (parseOperand(Operands))
      return true;
  }
  Lex();

  return false;
}

// Writes `li` with a number of 32 bits as `li` with the lower half, whose
// sign the CPU extends, and `lih` with the upper half. With a label, the two
// halves are the fixups of `R_ALM_LO16` and `R_ALM_HI16`.
bool AlmAsmParser::emitLongLoad(MCInst &Inst, SMLoc Loc, MCStreamer &Out) {
  MCRegister Reg = Inst.getOperand(0).getReg();
  const MCOperand &Op = Inst.getOperand(1);

  if (Reg == Alm::IP)
    return Error(Loc, "a 32-bit value takes two instructions to load, which "
                      "'ip' cannot hold between them");

  MCInst Low, High;
  if (Op.isExpr()) {
    Low = MCInstBuilder(Alm::LI).addReg(Reg).addExpr(Op.getExpr());
    High =
        MCInstBuilder(Alm::LIH).addReg(Reg).addReg(Reg).addExpr(Op.getExpr());
  } else {
    uint32_t Value = Op.getImm();
    Low = MCInstBuilder(Alm::LI).addReg(Reg).addImm((int16_t)Value);
    High = MCInstBuilder(Alm::LIH).addReg(Reg).addReg(Reg).addImm(Value >> 16);
  }
  emitInstruction(Low, Loc, Out);
  emitInstruction(High, Loc, Out);

  return false;
}

// Gives the instruction to the streamer. When the streamer writes an object
// file, the back end is told where the instruction is, to check after layout
// that it starts at a multiple of 4 bytes.
void AlmAsmParser::emitInstruction(MCInst &Inst, SMLoc Loc, MCStreamer &Out) {
  Inst.setLoc(Loc);
  Out.emitInstruction(Inst, getSTI());
  if (MCAssembler *Asm = Out.getAssemblerPtr())
    static_cast<AlmAsmBackend &>(Asm->getBackend())
        .addInstruction(Out.getCurrentFragment(), Out.getCurFragSize() - 4,
                        Loc);
}

// Finds the instruction that has the mnemonic and the operands of the line
// and gives it to the streamer, which prints it or writes its bytes.
bool AlmAsmParser::matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                                           OperandVector &Operands,
                                           MCStreamer &Out,
                                           uint64_t &ErrorInfo,
                                           bool MatchingInlineAsm) {
  MCInst Inst;

  unsigned Result =
      MatchInstructionImpl(Operands, Inst, ErrorInfo, MatchingInlineAsm);

  if (Result == Match_Success) {
    // A section of code is aligned to its instructions, as `.text` is.
    Out.getCurrentSectionOnly()->ensureMinAlignment(Align(4));

    if (Inst.getOpcode() == Alm::LI32)
      return emitLongLoad(Inst, IDLoc, Out);
    emitInstruction(Inst, IDLoc, Out);
    return false;
  }

  if (Result == Match_MnemonicFail)
    return Error(IDLoc, "unknown instruction");

  // The tables name the operand that no form of the instruction takes. An
  // operand of the right kind with a number out of range has its own message.
  if (ErrorInfo == ~0ULL)
    return Error(IDLoc, "invalid operands for the instruction");
  if (ErrorInfo >= Operands.size())
    return Error(IDLoc, "too few operands for the instruction");

  const AlmOperand &Wrong =
      static_cast<const AlmOperand &>(*Operands[ErrorInfo]);
  SMLoc Loc = Wrong.getStartLoc();

  if (Wrong.isLabel())
    return Error(Loc, "a label is the value of 'li', a jump or a call, and "
                      "of no other instruction");

  switch (Result) {
  case Match_InvalidSImm16:
  case Match_InvalidUImm16:
  case Match_InvalidUImm8:
    if (Wrong.isNumber())
      return Error(Loc, "the value does not fit into the instruction");
    break;
  case Match_InvalidMem:
    if (Wrong.isDisplaced())
      return Error(Loc, "the displacement does not fit into the instruction");
    break;
  case Match_InvalidTarget:
    if (Wrong.isNumber())
      return Error(Loc, "the target is too far for the jump, or not at a "
                        "multiple of 4 bytes");
    break;
  }

  return Error(Loc, "invalid operands for the instruction");
}

// Reads a value of `.byte`, `.short` or `.long`: a number as `asa` reads it,
// or a label or an expression as LLVM reads it.
bool AlmAsmParser::parseDataValue(const MCExpr *&Value) {
  if (isAsaNumber()) {
    int64_t Number;
    SMLoc End;
    if (parseNumber(Number, End))
      return true;
    Value = MCConstantExpr::create(Number, getContext());
    return false;
  }

  return getParser().parseExpression(Value);
}

// A narrower number is an unsigned number or a negative one of its width, as
// in `asa`, and a label takes a relocation.
bool AlmAsmParser::emitDataValue(const MCExpr *Value, unsigned Size,
                                 SMLoc Loc) {
  if (const auto *Constant = dyn_cast<MCConstantExpr>(Value)) {
    int64_t Number = Constant->getValue();
    if (!isUIntN(8 * Size, Number) && !isIntN(8 * Size, Number))
      return Error(Loc, "the value does not fit into " + Twine(Size) +
                            (Size == 1 ? " byte" : " bytes"));
    getStreamer().emitIntValue(Number, Size);
    return false;
  }

  getStreamer().emitValue(Value, Size, Loc);
  return false;
}

// `.byte`, `.short` and `.long` take a value and how many times to repeat
// it, as in `asa`: `.long 0x0 16` is 16 zero words. A list of values parted
// by commas, as LLVM writes them, is read as well.
ParseStatus AlmAsmParser::parseDataDirective(unsigned Size) {
  SMLoc Loc = getTok().getLoc();
  const MCExpr *Value;
  if (parseDataValue(Value))
    return ParseStatus::Failure;

  if (getTok().is(AsmToken::Comma) || getTok().is(AsmToken::EndOfStatement)) {
    if (emitDataValue(Value, Size, Loc))
      return ParseStatus::Failure;
    while (parseOptionalToken(AsmToken::Comma)) {
      Loc = getTok().getLoc();
      if (parseDataValue(Value) || emitDataValue(Value, Size, Loc))
        return ParseStatus::Failure;
    }
    return getParser().parseEOL() ? ParseStatus::Failure : ParseStatus::Success;
  }

  // At most the 1 MB of a section of `asa`.
  SMLoc CountLoc = getTok().getLoc();
  SMLoc End;
  int64_t Count;
  if (parseNumber(Count, End))
    return ParseStatus::Failure;
  if (Count < 0 || Count > 0x100000)
    return Error(CountLoc, "the count is from 0 to 0x100000");
  if (getParser().parseEOL())
    return ParseStatus::Failure;

  for (int64_t I = 0; I < Count; ++I) {
    if (emitDataValue(Value, Size, Loc))
      return ParseStatus::Failure;
  }
  return ParseStatus::Success;
}

// The directives of `asa` that LLVM reads otherwise. The rest are LLVM's.
ParseStatus AlmAsmParser::parseDirective(AsmToken DirectiveID) {
  unsigned Size = StringSwitch<unsigned>(DirectiveID.getIdentifier())
                      .Case(".byte", 1)
                      .Case(".short", 2)
                      .Case(".long", 4)
                      .Default(0);
  if (!Size)
    return ParseStatus::NoMatch;

  return parseDataDirective(Size);
}

// A label with the name of a register is written in quotes, `"fp":`, since
// the name alone is the register; `asa` refuses `fp:`.
void AlmAsmParser::doBeforeLabelEmit(MCSymbol *Symbol, SMLoc IDLoc) {
  if (*IDLoc.getPointer() != '"' && MatchRegisterName(Symbol->getName()))
    Error(IDLoc, "a label with the name of a register is written in quotes: "
                 "\"" + Symbol->getName() + "\"");
}

// `asa` aligns `.data` to 4 bytes, as `.text`, also when it holds only
// bytes.
void AlmAsmParser::onEndOfFile() {
  getContext().getObjectFileInfo()->getDataSection()->ensureMinAlignment(
      Align(4));
}

// The tools call this function at their start.
extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmAsmParser() {
  RegisterMCAsmParser<AlmAsmParser> X(getTheAlmTarget());
}

#define GET_REGISTER_MATCHER
#define GET_MATCHER_IMPLEMENTATION
#include "AlmGenAsmMatcher.inc"

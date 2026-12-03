/* The instructions of Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of opcodes.  It is free software
   under the GNU General Public License, version 3 or later, as opcodes
   is; see COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   tools/gen-opc.py writes this file from asc2-emulated/asc.h; change
   asc.h and run the script instead of editing it.  */

#ifndef OPCODE_ALM_H
#define OPCODE_ALM_H

/* Every instruction is one little-endian 32-bit word: the opcode in
   bits 7:0, register B in bits 11:8, register A in bits 15:12 and an
   immediate value in bits 31:16.  ALM_OPC_IMM in the opcode selects
   the immediate form.  */
#define ALM_INSN_SIZE 4
#define ALM_OPC_IMM 0x80

/* The registers that an instruction can name: the core registers, the
   control registers and the registers of the array of the dot-product
   unit, of which ALM_DOT_ROWS rows of four exist.  */
#define ALM_REGS 13
#define ALM_CTRL_REGS 9
#define ALM_DOT_ROWS 3
#define ALM_DOT_REGS 8

/* The opcodes without ALM_OPC_IMM.  A jump or `set` on a condition adds
   the number of the condition to ALM_MNEM_JCC or ALM_MNEM_SETCC.  */
#define ALM_MNEM_HLT 0x00
#define ALM_MNEM_NOP 0x01
#define ALM_MNEM_CLI 0x02
#define ALM_MNEM_STI 0x03
#define ALM_MNEM_IRET 0x04
#define ALM_MNEM_INT 0x05
#define ALM_MNEM_INB 0x06
#define ALM_MNEM_OUTB 0x07
#define ALM_MNEM_MFC 0x08
#define ALM_MNEM_MTC 0x09
#define ALM_MNEM_MOV 0x10
#define ALM_MNEM_LIH 0x11
#define ALM_MNEM_PUSH 0x12
#define ALM_MNEM_POP 0x13
#define ALM_MNEM_SR 0x14
#define ALM_MNEM_SRH 0x15
#define ALM_MNEM_SRB 0x16
#define ALM_MNEM_LR 0x18
#define ALM_MNEM_LRH 0x19
#define ALM_MNEM_LRB 0x1a
#define ALM_MNEM_LRHU 0x1d
#define ALM_MNEM_LRBU 0x1e
#define ALM_MNEM_ADD 0x20
#define ALM_MNEM_ADC 0x21
#define ALM_MNEM_SUB 0x22
#define ALM_MNEM_SBB 0x23
#define ALM_MNEM_CMP 0x24
#define ALM_MNEM_AND 0x25
#define ALM_MNEM_TEST 0x26
#define ALM_MNEM_OR 0x27
#define ALM_MNEM_XOR 0x28
#define ALM_MNEM_NOT 0x29
#define ALM_MNEM_SHL 0x2a
#define ALM_MNEM_SHR 0x2b
#define ALM_MNEM_SAR 0x2c
#define ALM_MNEM_MUL 0x2d
#define ALM_MNEM_DOT4 0x2e
#define ALM_MNEM_POPCNT 0x2f
#define ALM_MNEM_JMP 0x30
#define ALM_MNEM_CALL 0x31
#define ALM_MNEM_RET 0x32
#define ALM_MNEM_JCC 0x40
#define ALM_MNEM_SETCC 0x50
#define ALM_MNEM_MFA 0x60
#define ALM_MNEM_MTA 0x61
#define ALM_MNEM_DOTV 0x62
#define ALM_MNEM_DOTM 0x63
#define ALM_MNEM_LEARN 0x64
#define ALM_MNEM_XSH 0x65
#define ALM_MNEM_SSAT 0x66
#define ALM_MNEM_USAT 0x67

enum alm_cond
{
  ALM_COND_E,
  ALM_COND_NE,
  ALM_COND_L,
  ALM_COND_GE,
  ALM_COND_LE,
  ALM_COND_G,
  ALM_COND_B,
  ALM_COND_AE,
  ALM_COND_BE,
  ALM_COND_A
};

/* The operands of an instruction, in the order that they are written:
   A, B and C are registers, I the immediate value, REL a target in
   words from the instruction, LOAD `disp(rA) rB` and STORE `rA
   disp(rB)`.  C in CB and AC is a control register, D in DB and AD a
   register of the array; C in ABC is in the low bits of the immediate
   value.  */
enum alm_fmt
{
  ALM_FMT_NONE,
  ALM_FMT_A,
  ALM_FMT_B,
  ALM_FMT_AB,
  ALM_FMT_I,
  ALM_FMT_IB,
  ALM_FMT_REL,
  ALM_FMT_LOAD,
  ALM_FMT_STORE,
  ALM_FMT_ABC,
  ALM_FMT_CB,
  ALM_FMT_AC,
  ALM_FMT_DB,
  ALM_FMT_AD
};

struct alm_opcode
{
  const char *name;
  unsigned char code;
  enum alm_fmt fmt;
};

extern const struct alm_opcode alm_opcodes[];
extern const int alm_num_opcodes;

extern const char *const alm_reg_names[ALM_REGS];
extern const char *const alm_ctrl_reg_names[ALM_CTRL_REGS];
extern const char *const alm_dot_reg_names[ALM_DOT_REGS];

#endif /* OPCODE_ALM_H */

/* The disassembler of Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of opcodes.  It is free software
   under the GNU General Public License, version 3 or later, as opcodes
   is; see COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "sysdep.h"
#include "disassemble.h"
#include "opcode/alm.h"

/* An instruction prints as llvm-objdump prints it: the name, a tab and
   the operands with a space between them, immediate values in hex and a
   target as its address.  A word that the CPU refuses, as cpu_decode in
   asc.h does, prints as `.word` and its value.  */

/* Returns the row of an instruction word, or NULL when the word is no
   instruction: its opcode is not in the table, it names a register that
   does not exist, or a field that the instruction does not use is not
   zero.  */

static const struct alm_opcode *
alm_decode (unsigned long insn)
{
  unsigned int opcode = insn & 0xff;
  unsigned int b = (insn >> 8) & 0xf;
  unsigned int a = (insn >> 12) & 0xf;
  unsigned int imm = (insn >> 16) & 0xffff;
  const struct alm_opcode *op = NULL;
  bool valid = false;
  int i;

  for (i = 0; i < alm_num_opcodes; i++)
    if (alm_opcodes[i].code == opcode)
      {
	op = &alm_opcodes[i];
	break;
      }
  if (op == NULL)
    return NULL;

  /* A register of the array names one of its rows, of which there are
     ALM_DOT_ROWS of four.  */
#define DOT_REG(r) ((r) < ALM_DOT_REGS && ((r) & 3) < ALM_DOT_ROWS)

  switch (op->fmt)
    {
    case ALM_FMT_NONE:  valid = a == 0 && b == 0 && imm == 0; break;
    case ALM_FMT_A:     valid = a < ALM_REGS && b == 0 && imm == 0; break;
    case ALM_FMT_B:     valid = a == 0 && b < ALM_REGS && imm == 0; break;
    case ALM_FMT_AB:    valid = a < ALM_REGS && b < ALM_REGS && imm == 0; break;
    case ALM_FMT_I:     valid = a == 0 && b == 0; break;
    case ALM_FMT_IB:    valid = a == 0 && b < ALM_REGS; break;
    case ALM_FMT_REL:   valid = a == 0 && b == 0; break;
    case ALM_FMT_LOAD:  valid = a < ALM_REGS && b < ALM_REGS; break;
    case ALM_FMT_STORE: valid = a < ALM_REGS && b < ALM_REGS; break;
    case ALM_FMT_ABC:   valid = a < ALM_REGS && b < ALM_REGS && imm < ALM_REGS; break;
    case ALM_FMT_CB:    valid = a < ALM_CTRL_REGS && b < ALM_REGS && imm == 0; break;
    case ALM_FMT_AC:    valid = a < ALM_REGS && b < ALM_CTRL_REGS && imm == 0; break;
    case ALM_FMT_DB:    valid = DOT_REG (a) && b < ALM_REGS && imm == 0; break;
    case ALM_FMT_AD:    valid = a < ALM_REGS && DOT_REG (b) && imm == 0; break;
    }

#undef DOT_REG

  /* The number of `int` has 8 bits, and every row of `dotm` adds to a
     register from r0 to r7.  */
  if (opcode == (ALM_MNEM_INT | ALM_OPC_IMM) && imm > 0xff)
    valid = false;
  if (opcode == ALM_MNEM_DOTM && b + ALM_DOT_ROWS - 1 > 7)
    valid = false;

  return valid ? op : NULL;
}

static void
print_reg (struct disassemble_info *info, const char *name)
{
  info->fprintf_styled_func (info->stream, dis_style_register, "%s", name);
}

static void
print_space (struct disassemble_info *info)
{
  info->fprintf_styled_func (info->stream, dis_style_text, " ");
}

/* Prints an immediate value in hex, with a minus sign when it is
   negative.  */

static void
print_imm (struct disassemble_info *info, enum disassembler_style style,
	   long value)
{
  if (value < 0)
    info->fprintf_styled_func (info->stream, style, "-0x%lx", -value);
  else
    info->fprintf_styled_func (info->stream, style, "0x%lx", value);
}

/* Prints a memory operand, `disp(reg)`.  */

static void
print_mem (struct disassemble_info *info, long disp, unsigned int reg)
{
  print_imm (info, dis_style_address_offset, disp);
  info->fprintf_styled_func (info->stream, dis_style_text, "(");
  print_reg (info, alm_reg_names[reg]);
  info->fprintf_styled_func (info->stream, dis_style_text, ")");
}

int
print_insn_alm (bfd_vma addr, struct disassemble_info *info)
{
  bfd_byte buffer[ALM_INSN_SIZE];
  const struct alm_opcode *op;
  unsigned long insn;
  unsigned int a, b, imm;
  long simm;
  bfd_vma target;
  int status;

  status = info->read_memory_func (addr, buffer, ALM_INSN_SIZE, info);
  if (status != 0)
    {
      info->memory_error_func (status, addr, info);
      return -1;
    }

  insn = bfd_getl32 (buffer);
  op = alm_decode (insn);
  if (op == NULL)
    {
      info->fprintf_styled_func (info->stream, dis_style_assembler_directive,
				 ".word");
      info->fprintf_styled_func (info->stream, dis_style_text, "\t");
      info->fprintf_styled_func (info->stream, dis_style_immediate,
				 "0x%08lx", insn);
      return ALM_INSN_SIZE;
    }

  b = (insn >> 8) & 0xf;
  a = (insn >> 12) & 0xf;
  imm = (insn >> 16) & 0xffff;
  simm = (long) (imm ^ 0x8000) - 0x8000;

  info->fprintf_styled_func (info->stream, dis_style_mnemonic, "%s",
			     op->name);
  if (op->fmt != ALM_FMT_NONE)
    info->fprintf_styled_func (info->stream, dis_style_text, "\t");

  switch (op->fmt)
    {
    case ALM_FMT_NONE:
      break;

    case ALM_FMT_A:
      print_reg (info, alm_reg_names[a]);
      break;

    case ALM_FMT_B:
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_AB:
      print_reg (info, alm_reg_names[a]);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_I:
      /* The number of `int` has no sign; a pushed value has one.  */
      print_imm (info, dis_style_immediate,
		 op->code == (ALM_MNEM_INT | ALM_OPC_IMM) ? (long) imm : simm);
      break;

    case ALM_FMT_IB:
      /* `lih` writes the upper half of a register, with no sign.  */
      print_imm (info, dis_style_immediate,
		 op->code == (ALM_MNEM_LIH | ALM_OPC_IMM) ? (long) imm : simm);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_REL:
      /* The target is counted in words from the instruction itself.  */
      target = (addr + simm * ALM_INSN_SIZE) & 0xffffffff;
      info->target = target;
      info->insn_info_valid = 1;
      if (op->code == (ALM_MNEM_CALL | ALM_OPC_IMM))
	info->insn_type = dis_jsr;
      else if (op->code == (ALM_MNEM_JMP | ALM_OPC_IMM))
	info->insn_type = dis_branch;
      else
	info->insn_type = dis_condbranch;
      info->print_address_func (target, info);
      break;

    case ALM_FMT_LOAD:
      print_mem (info, simm, a);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_STORE:
      print_reg (info, alm_reg_names[a]);
      print_space (info);
      print_mem (info, simm, b);
      break;

    case ALM_FMT_ABC:
      print_reg (info, alm_reg_names[a]);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      print_space (info);
      print_reg (info, alm_reg_names[imm]);
      break;

    case ALM_FMT_CB:
      print_reg (info, alm_ctrl_reg_names[a]);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_AC:
      print_reg (info, alm_reg_names[a]);
      print_space (info);
      print_reg (info, alm_ctrl_reg_names[b]);
      break;

    case ALM_FMT_DB:
      print_reg (info, alm_dot_reg_names[a]);
      print_space (info);
      print_reg (info, alm_reg_names[b]);
      break;

    case ALM_FMT_AD:
      print_reg (info, alm_reg_names[a]);
      print_space (info);
      print_reg (info, alm_dot_reg_names[b]);
      break;
    }

  return ALM_INSN_SIZE;
}

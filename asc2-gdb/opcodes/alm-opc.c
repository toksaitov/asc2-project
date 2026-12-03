/* The instruction table of Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of opcodes.  It is free software
   under the GNU General Public License, version 3 or later, as opcodes
   is; see COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   tools/gen-opc.py writes this file from asc2-emulated/asc.h; change
   asc.h and run the script instead of editing it.  */

#include "sysdep.h"
#include "opcode/alm.h"

/* The rows of INST_ENC_TABLE in asc.h, in its order, one for each
   opcode.  */
const struct alm_opcode alm_opcodes[] =
{
  { "hlt",    0x00, ALM_FMT_NONE },
  { "nop",    0x01, ALM_FMT_NONE },
  { "cli",    0x02, ALM_FMT_NONE },
  { "sti",    0x03, ALM_FMT_NONE },
  { "iret",   0x04, ALM_FMT_NONE },
  { "int",    0x85, ALM_FMT_I },
  { "inb",    0x06, ALM_FMT_AB },
  { "outb",   0x07, ALM_FMT_AB },
  { "mov",    0x08, ALM_FMT_CB },
  { "mov",    0x09, ALM_FMT_AC },
  { "mov",    0x10, ALM_FMT_AB },
  { "li",     0x90, ALM_FMT_IB },
  { "lih",    0x91, ALM_FMT_IB },
  { "push",   0x12, ALM_FMT_A },
  { "push",   0x92, ALM_FMT_I },
  { "pop",    0x13, ALM_FMT_B },
  { "sr",     0x14, ALM_FMT_STORE },
  { "srh",    0x15, ALM_FMT_STORE },
  { "srb",    0x16, ALM_FMT_STORE },
  { "lr",     0x18, ALM_FMT_LOAD },
  { "lrh",    0x19, ALM_FMT_LOAD },
  { "lrb",    0x1a, ALM_FMT_LOAD },
  { "lrhu",   0x1d, ALM_FMT_LOAD },
  { "lrbu",   0x1e, ALM_FMT_LOAD },
  { "add",    0x20, ALM_FMT_AB },
  { "add",    0xa0, ALM_FMT_IB },
  { "adc",    0x21, ALM_FMT_AB },
  { "adc",    0xa1, ALM_FMT_IB },
  { "sub",    0x22, ALM_FMT_AB },
  { "sub",    0xa2, ALM_FMT_IB },
  { "sbb",    0x23, ALM_FMT_AB },
  { "sbb",    0xa3, ALM_FMT_IB },
  { "cmp",    0x24, ALM_FMT_AB },
  { "cmp",    0xa4, ALM_FMT_IB },
  { "and",    0x25, ALM_FMT_AB },
  { "and",    0xa5, ALM_FMT_IB },
  { "test",   0x26, ALM_FMT_AB },
  { "test",   0xa6, ALM_FMT_IB },
  { "or",     0x27, ALM_FMT_AB },
  { "or",     0xa7, ALM_FMT_IB },
  { "xor",    0x28, ALM_FMT_AB },
  { "xor",    0xa8, ALM_FMT_IB },
  { "not",    0x29, ALM_FMT_B },
  { "shl",    0x2a, ALM_FMT_AB },
  { "shl",    0xaa, ALM_FMT_IB },
  { "shr",    0x2b, ALM_FMT_AB },
  { "shr",    0xab, ALM_FMT_IB },
  { "sar",    0x2c, ALM_FMT_AB },
  { "sar",    0xac, ALM_FMT_IB },
  { "mul",    0x2d, ALM_FMT_AB },
  { "mul",    0xad, ALM_FMT_IB },
  { "dot4",   0x2e, ALM_FMT_ABC },
  { "popcnt", 0x2f, ALM_FMT_AB },
  { "jmp",    0x30, ALM_FMT_A },
  { "jmp",    0xb0, ALM_FMT_REL },
  { "call",   0x31, ALM_FMT_A },
  { "call",   0xb1, ALM_FMT_REL },
  { "ret",    0x32, ALM_FMT_NONE },
  { "je",     0x40, ALM_FMT_A },
  { "je",     0xc0, ALM_FMT_REL },
  { "jne",    0x41, ALM_FMT_A },
  { "jne",    0xc1, ALM_FMT_REL },
  { "jl",     0x42, ALM_FMT_A },
  { "jl",     0xc2, ALM_FMT_REL },
  { "jge",    0x43, ALM_FMT_A },
  { "jge",    0xc3, ALM_FMT_REL },
  { "jle",    0x44, ALM_FMT_A },
  { "jle",    0xc4, ALM_FMT_REL },
  { "jg",     0x45, ALM_FMT_A },
  { "jg",     0xc5, ALM_FMT_REL },
  { "jb",     0x46, ALM_FMT_A },
  { "jb",     0xc6, ALM_FMT_REL },
  { "jae",    0x47, ALM_FMT_A },
  { "jae",    0xc7, ALM_FMT_REL },
  { "jbe",    0x48, ALM_FMT_A },
  { "jbe",    0xc8, ALM_FMT_REL },
  { "ja",     0x49, ALM_FMT_A },
  { "ja",     0xc9, ALM_FMT_REL },
  { "sete",   0x50, ALM_FMT_B },
  { "setne",  0x51, ALM_FMT_B },
  { "setl",   0x52, ALM_FMT_B },
  { "setge",  0x53, ALM_FMT_B },
  { "setle",  0x54, ALM_FMT_B },
  { "setg",   0x55, ALM_FMT_B },
  { "setb",   0x56, ALM_FMT_B },
  { "setae",  0x57, ALM_FMT_B },
  { "setbe",  0x58, ALM_FMT_B },
  { "seta",   0x59, ALM_FMT_B },
  { "mov",    0x60, ALM_FMT_DB },
  { "mov",    0x61, ALM_FMT_AD },
  { "dotv",   0x62, ALM_FMT_B },
  { "dotm",   0x63, ALM_FMT_B },
  { "learn",  0x64, ALM_FMT_A },
  { "xsh",    0x65, ALM_FMT_A },
  { "ssat",   0x66, ALM_FMT_B },
  { "usat",   0x67, ALM_FMT_B }
};

const int alm_num_opcodes = sizeof alm_opcodes / sizeof alm_opcodes[0];

/* The names of the registers, by their numbers.  */
const char *const alm_reg_names[] =
{
  "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "fp", "sp", "lr",
  "ip", "flags"
};

const char *const alm_ctrl_reg_names[] =
{
  "cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7", "cr8"
};

const char *const alm_dot_reg_names[] =
{
  "w0", "w1", "w2", "w3", "x0", "x1", "x2", "x3"
};

/* Target macros of Alm, the instruction set of the Almurut II SoC.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   The types, the registers and the frame match the Alm target of clang
   in asc2-llvm, so that objects of the two compilers link together.  */

#ifndef GCC_ALM_H
#define GCC_ALM_H

/* Run-time target specification.  */

#define TARGET_CPU_CPP_BUILTINS()		\
  do						\
    {						\
      builtin_define ("__alm__");		\
      builtin_define ("__asc2__");		\
      builtin_assert ("cpu=alm");		\
      builtin_assert ("machine=alm");		\
      /* As in clang; see ATTRIBUTE_ALIGNED_VALUE.  */	\
      cpp_undef (pfile, "__BIGGEST_ALIGNMENT__");	\
      builtin_define ("__BIGGEST_ALIGNMENT__=4");	\
    }						\
  while (0)

/* Layout of source language data types.  The 64-bit types are aligned
   to 8 bytes in memory, as clang's data layout says.  */

#define INT_TYPE_SIZE 32
#define SHORT_TYPE_SIZE 16
#define LONG_TYPE_SIZE 32
#define LONG_LONG_TYPE_SIZE 64

#define DEFAULT_SIGNED_CHAR 1

#undef  SIZE_TYPE
#define SIZE_TYPE "unsigned int"

#undef  PTRDIFF_TYPE
#define PTRDIFF_TYPE "int"

#undef  WCHAR_TYPE
#define WCHAR_TYPE "int"

#undef  WCHAR_TYPE_SIZE
#define WCHAR_TYPE_SIZE BITS_PER_WORD

/* int32_t is int, as in clang.  */
#undef  STDINT_LONG32
#define STDINT_LONG32 0

/* Storage layout.  */

#define BITS_BIG_ENDIAN 0
#define BYTES_BIG_ENDIAN 0
#define WORDS_BIG_ENDIAN 0

#define UNITS_PER_WORD 4
#define MAX_FIXED_MODE_SIZE 64

#define PARM_BOUNDARY 32
#define STACK_BOUNDARY 32

/* sp is aligned to 4 bytes at a call, as clang and TinyCC keep it, and
   no function aligns it further, so a variable of the frame is aligned to
   4 at most, as MAX_STACK_ALIGNMENT says.  A local that asks for more, by
   _Alignas or an attribute, lies in a block of the frame whose address
   the function rounds up at run time with `add' and `and', as clang
   rounds down sp in such a function.  A local of a 64-bit type takes 4,
   since the machine reads it a word at a time
   (TARGET_LOWER_LOCAL_DECL_ALIGNMENT).  PREFERRED_STACK_BOUNDARY promises
   nothing at a call: it rounds the locals and each block of alloca to 8
   bytes, the alignment that GCC gives such a block by rounding its address
   at run time, so that sp keeps its place modulo 8 and successive blocks
   lie at equal distances.  */
#define MAX_STACK_ALIGNMENT 32
#define PREFERRED_STACK_BOUNDARY 64
#define FUNCTION_BOUNDARY 32
#define BIGGEST_ALIGNMENT 64
/* __attribute__((aligned)) with no number aligns to 4, the alignment of
   the stack, as in clang and TinyCC, and __BIGGEST_ALIGNMENT__ is 4 as in
   clang, so that a structure with such a member has one layout in the
   three compilers.  BIGGEST_ALIGNMENT stays 64, since GCC caps the
   alignment of every mode and of every object with it, and the 64-bit
   types are aligned to 8.  */
#define ATTRIBUTE_ALIGNED_VALUE 32
#define EMPTY_FIELD_BOUNDARY 32
#define STRUCTURE_SIZE_BOUNDARY 8
#define STRICT_ALIGNMENT 1
#define SLOW_BYTE_ACCESS 1
#define PCC_BITFIELD_TYPE_MATTERS 1

/* Registers.  r0 to r7 are general, fp, sp and lr have their own uses,
   ip is the program counter and flags the condition codes.  ?fp and ?ap
   are the soft frame and argument pointers, always eliminated to fp.  */

#define R0_REGNUM 0
#define R1_REGNUM 1
#define R3_REGNUM 3
#define R4_REGNUM 4
#define R7_REGNUM 7
#define FP_REGNUM 8
#define SP_REGNUM 9
#define LR_REGNUM 10
#define IP_REGNUM 11
#define FLAGS_REGNUM 12
#define SOFT_FP_REGNUM 13
#define SOFT_AP_REGNUM 14

#define FIRST_PSEUDO_REGISTER 15

#define REGISTER_NAMES							\
  {									\
    "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",			\
    "fp", "sp", "lr", "ip", "flags", "?fp", "?ap"			\
  }

/* "cc" in the clobbers of an asm statement is the flags, as in the inline
   assembly of clang and of the kernels.  */
#define ADDITIONAL_REGISTER_NAMES					\
  {									\
    { "cc", FLAGS_REGNUM }						\
  }

#define FIXED_REGISTERS							\
  {									\
    0, 0, 0, 0, 0, 0, 0, 0,						\
    1, 1, 1, 1, 1, 1, 1							\
  }

/* r0 to r3 and the flags are free in a call; r4 to r7 and fp are kept.  */
#define CALL_USED_REGISTERS						\
  {									\
    1, 1, 1, 1, 0, 0, 0, 0,						\
    1, 1, 1, 1, 1, 1, 1							\
  }

enum reg_class
{
  NO_REGS,
  GENERAL_REGS,
  CC_REGS,
  ALL_REGS,
  LIM_REG_CLASSES
};

#define N_REG_CLASSES LIM_REG_CLASSES

#define REG_CLASS_NAMES							\
  {									\
    "NO_REGS",								\
    "GENERAL_REGS",							\
    "CC_REGS",								\
    "ALL_REGS"								\
  }

#define REG_CLASS_CONTENTS						\
  {									\
    { 0x00000000 },	/* none */					\
    { 0x000067ff },	/* r0 to r7, fp, sp, lr, ?fp, ?ap */		\
    { 0x00001000 },	/* flags */					\
    { 0x00007fff }	/* all */					\
  }

#define REGNO_REG_CLASS(R)						\
  ((R) == FLAGS_REGNUM ? CC_REGS					\
   : (R) == IP_REGNUM ? ALL_REGS					\
   : GENERAL_REGS)

#define GENERAL_REGNO_P(R) ((R) <= LR_REGNUM || (R) == SOFT_FP_REGNUM \
			    || (R) == SOFT_AP_REGNUM)

#define BASE_REG_CLASS GENERAL_REGS
#define INDEX_REG_CLASS NO_REGS

#define REGNO_OK_FOR_BASE_P(R)						\
  (GENERAL_REGNO_P (R)							\
   || (reg_renumber && reg_renumber[R] >= 0				\
       && GENERAL_REGNO_P ((unsigned) reg_renumber[R])))

#define REGNO_OK_FOR_INDEX_P(R) 0

#define AVOID_CCMODE_COPIES

/* The DWARF numbers of the registers are those of clang and of the
   register numbers of asc2-tools/gdbstub: r0 to r7 are 0 to 7, then fp,
   sp, lr, ip and the flags.  ?fp and ?ap never reach the output.  */
#define DEBUGGER_REGNO(R) ((R) <= FLAGS_REGNUM ? (R) : INVALID_REGNUM)
#define DWARF_FRAME_REGNUM(R) DEBUGGER_REGNO (R)

/* The frame.  fp points at the saved fp, with the return address above
   it and the arguments above that; the saved registers and the locals
   are below it, and the outgoing arguments at sp.  */

#define STACK_POINTER_REGNUM SP_REGNUM
#define HARD_FRAME_POINTER_REGNUM FP_REGNUM
#define FRAME_POINTER_REGNUM SOFT_FP_REGNUM
#define ARG_POINTER_REGNUM SOFT_AP_REGNUM
#define STATIC_CHAIN_REGNUM R3_REGNUM

#define STACK_GROWS_DOWNWARD 1
#define FRAME_GROWS_DOWNWARD 1
#define FIRST_PARM_OFFSET(F) 0

#define ELIMINABLE_REGS							\
  {									\
    { FRAME_POINTER_REGNUM, HARD_FRAME_POINTER_REGNUM },		\
    { ARG_POINTER_REGNUM, HARD_FRAME_POINTER_REGNUM }			\
  }

#define INITIAL_ELIMINATION_OFFSET(FROM, TO, OFFSET)			\
  (OFFSET) = alm_initial_elimination_offset ((FROM), (TO))

/* Every argument is passed on the stack, in slots of 4 bytes, the first
   at the lowest address.  */

#define CUMULATIVE_ARGS unsigned int
#define INIT_CUMULATIVE_ARGS(CUM, FNTYPE, LIBNAME, FNDECL, N_NAMED_ARGS) \
  ((CUM) = 0)

#define ACCUMULATE_OUTGOING_ARGS 1
#define FUNCTION_ARG_REGNO_P(R) 0

#define INCOMING_RETURN_ADDR_RTX gen_rtx_REG (Pmode, LR_REGNUM)
#define DWARF_FRAME_RETURN_COLUMN DWARF_FRAME_REGNUM (LR_REGNUM)

/* The return address of the frame COUNT levels up lies 4 bytes above its
   saved fp.  */
#define RETURN_ADDR_RTX(COUNT, FRAME) alm_return_addr ((COUNT), (FRAME))

#define EPILOGUE_USES(R) ((R) == LR_REGNUM)

/* The port has no profiler, and alm_option_override refuses -p and -pg
   before any function is compiled.  */
#define FUNCTION_PROFILER(FILE, LABELNO) gcc_unreachable ()

#define TRAMPOLINE_SIZE 0
#define TRAMPOLINE_ALIGNMENT 32

/* Addressing.  An address is a register, or a register and a signed
   16-bit offset.  */

#define MAX_REGS_PER_ADDRESS 1
#define Pmode SImode
#define FUNCTION_MODE QImode
#define CASE_VECTOR_MODE SImode
#define MOVE_MAX 4
#define LOAD_EXTEND_OP(MEM) UNKNOWN

/* A jump reaches 128 KB; a farther one is written in its long form, which
   jumps through lr, as the length attribute of alm.md decides.  */
#define HAS_LONG_COND_BRANCH true
#define HAS_LONG_UNCOND_BRANCH true

/* A call names its function directly, and the flags survive a move.  */
#define NO_FUNCTION_CSE 1
#define REVERSIBLE_CC_MODE(MODE) 1

/* Assembler output, in the syntax of asa and of LLVM's assembler.  */

#define ASM_COMMENT_START "#"
#define ASM_APP_ON ""
#define ASM_APP_OFF ""

#define TEXT_SECTION_ASM_OP "\t.text"
#define DATA_SECTION_ASM_OP "\t.data"
#undef  BSS_SECTION_ASM_OP
#define BSS_SECTION_ASM_OP "\t.bss"
#define GLOBAL_ASM_OP "\t.globl\t"

/* A symbol named like a register is quoted.  */
#undef  ASM_OUTPUT_LABELREF
#define ASM_OUTPUT_LABELREF(FILE, NAME) alm_output_labelref ((FILE), (NAME))

/* An entry of a switch's jump table is the absolute address of a case.  */
#define ASM_OUTPUT_ADDR_VEC_ELT(FILE, VALUE)				\
  fprintf ((FILE), "\t.long\t.L%d\n", (VALUE))

#undef  ASM_OUTPUT_ALIGN
#define ASM_OUTPUT_ALIGN(STREAM, LOG)					\
  do									\
    {									\
      if ((LOG) != 0)							\
	fprintf (STREAM, "\t.p2align\t%d\n", (LOG));			\
    }									\
  while (0)

#endif /* GCC_ALM_H */

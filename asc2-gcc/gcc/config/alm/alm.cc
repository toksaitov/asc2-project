/* Target hooks of Alm, the instruction set of the Almurut II SoC.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   The frame, the calls and the assembly follow the Alm target of clang
   in asc2-llvm, so that objects of the two compilers link together.  */

#define IN_TARGET_CODE 1

#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "backend.h"
#include "target.h"
#include "rtl.h"
#include "tree.h"
#include "stringpool.h"
#include "attribs.h"
#include "df.h"
#include "regs.h"
#include "memmodel.h"
#include "emit-rtl.h"
#include "diagnostic-core.h"
#include "output.h"
#include "stor-layout.h"
#include "varasm.h"
#include "calls.h"
#include "explow.h"
#include "expr.h"
#include "builtins.h"
#include "opts.h"

/* This file should be included last.  */
#include "target-def.h"

/* The Frame

   A function's frame, from the high addresses down:

	arguments		the caller's, first at fp + 8
	return address		fp + 4, pushed from lr
	saved fp		fp + 0
	saved r4 to r7		those the function uses, r4 highest
	locals			below the soft frame pointer ?fp
	outgoing arguments	at sp, written in place before a call

   The prologue is `push lr; push fp; mov sp fp', the pushes of the
   saved registers and `add -N sp', or `li -N r0; add r0 sp' when N
   does not fit in 16 bits.  A local aligned to more than 4 bytes lies
   in a block among the locals whose address the body rounds up at run
   time, since sp is aligned to 4 only.  The epilogue loads the saved
   registers from fp, then does `mov fp sp; pop fp; pop lr; ret'.  The
   call frame information follows the epilogue insn by insn, as clang's
   does, so a debugger unwinds at every instruction of the function.  */

struct GTY(()) machine_function
{
  /* Bytes of r4 to r7 saved below fp.  */
  HOST_WIDE_INT saved_size;

  /* Bytes of the locals, rounded to a word.  */
  HOST_WIDE_INT locals_size;

  /* Bytes the prologue subtracts from sp after the saves: the locals
     and the outgoing arguments.  */
  HOST_WIDE_INT adjust_size;
};

static struct machine_function *
alm_init_machine_status (void)
{
  return ggc_cleared_alloc<machine_function> ();
}

/* Worker function for TARGET_OPTION_OVERRIDE.  */

static void
alm_option_override (void)
{
  init_machine_status = alm_init_machine_status;

  /* Each function is a section of its own, as with clang's driver, unless
     -fno-function-sections says otherwise.  `call' reaches 128 KB, and
     ld.lld places the thunk that reaches further only between input
     sections: a call more than 128 KB from both ends of one long .text
     reaches none, and the link fails.  The linker scripts take .text.*
     with .text.  */
  if (!OPTION_SET_P (flag_function_sections))
    flag_function_sections = 1;

  /* -p and -pg call a counter at the entry of each function, and the
     platform has none; the error stops the compiler before it makes
     code.  */
  if (profile_flag)
    error ("profiling is not supported on Alm");
}

/* True if the prologue must save the callee-saved register REGNO.  */

static bool
alm_save_reg_p (unsigned int regno)
{
  return df_regs_ever_live_p (regno) && !call_used_or_fixed_reg_p (regno);
}

/* Compute the sizes of the current function's frame.  */

static void
alm_compute_frame (void)
{
  HOST_WIDE_INT outgoing;
  unsigned int regno;

  cfun->machine->saved_size = 0;
  for (regno = R4_REGNUM; regno <= R7_REGNUM; regno++)
    if (alm_save_reg_p (regno))
      cfun->machine->saved_size += UNITS_PER_WORD;

  cfun->machine->locals_size = ROUND_UP (get_frame_size (), UNITS_PER_WORD);
  outgoing = ROUND_UP (crtl->outgoing_args_size, UNITS_PER_WORD);
  cfun->machine->adjust_size = cfun->machine->locals_size + outgoing;
}

/* The value of INITIAL_ELIMINATION_OFFSET: FROM is TO plus the result.  */

HOST_WIDE_INT
alm_initial_elimination_offset (int from, int to)
{
  gcc_assert (to == HARD_FRAME_POINTER_REGNUM);

  alm_compute_frame ();
  if (from == FRAME_POINTER_REGNUM)
    return -cfun->machine->saved_size;
  if (from == ARG_POINTER_REGNUM)
    return 2 * UNITS_PER_WORD;
  gcc_unreachable ();
}

/* Emit `push REGNO' as an insn of the prologue.  */

static void
alm_emit_push (unsigned int regno)
{
  rtx addr, insn;

  addr = gen_rtx_PRE_DEC (Pmode, stack_pointer_rtx);
  insn = emit_insn (gen_rtx_SET (gen_frame_mem (SImode, addr),
				 gen_rtx_REG (SImode, regno)));
  RTX_FRAME_RELATED_P (insn) = 1;
}

/* Emit `pop REGNO' as an insn of the epilogue.  The notes tell the CFI
   that the CFA is sp + CFA_OFFSET after the pop and that REGNO holds its
   own value again, as clang says after each pop.  */

static void
alm_emit_pop (unsigned int regno, HOST_WIDE_INT cfa_offset)
{
  rtx addr, insn, reg;

  reg = gen_rtx_REG (SImode, regno);
  addr = gen_rtx_POST_INC (Pmode, stack_pointer_rtx);
  insn = emit_insn (gen_rtx_SET (reg, gen_frame_mem (SImode, addr)));
  add_reg_note (insn, REG_CFA_DEF_CFA,
		plus_constant (Pmode, stack_pointer_rtx, cfa_offset));
  add_reg_note (insn, REG_CFA_RESTORE, reg);
  RTX_FRAME_RELATED_P (insn) = 1;
}

void
alm_expand_prologue (void)
{
  HOST_WIDE_INT adjust;
  unsigned int regno;
  rtx insn;

  alm_compute_frame ();
  adjust = cfun->machine->adjust_size;

  if (flag_stack_usage_info)
    current_function_static_stack_size
      = 2 * UNITS_PER_WORD + cfun->machine->saved_size + adjust;

  alm_emit_push (LR_REGNUM);
  alm_emit_push (FP_REGNUM);
  insn = emit_move_insn (hard_frame_pointer_rtx, stack_pointer_rtx);
  RTX_FRAME_RELATED_P (insn) = 1;

  for (regno = R4_REGNUM; regno <= R7_REGNUM; regno++)
    if (alm_save_reg_p (regno))
      alm_emit_push (regno);

  if (adjust == 0)
    return;

  /* r0 holds no argument on entry, so a large frame takes its size
     there; the note gives the size to the CFI.  */
  if (adjust > 32768)
    {
      rtx r0 = gen_rtx_REG (SImode, R0_REGNUM);

      emit_move_insn (r0, GEN_INT (-adjust));
      insn = emit_insn (gen_addsi3 (stack_pointer_rtx, stack_pointer_rtx, r0));
      add_reg_note (insn, REG_FRAME_RELATED_EXPR,
		    gen_rtx_SET (stack_pointer_rtx,
				 plus_constant (Pmode, stack_pointer_rtx,
						-adjust)));
    }
  else
    insn = emit_insn (gen_addsi3 (stack_pointer_rtx, stack_pointer_rtx,
				  GEN_INT (-adjust)));
  RTX_FRAME_RELATED_P (insn) = 1;
}

void
alm_expand_epilogue (void)
{
  HOST_WIDE_INT offset;
  unsigned int regno;
  rtx addr, insn, reg;

  /* The saved registers lie below fp in the order of their pushes.  Each
     load ends the rule that finds the register in its slot, so that the
     CFI is right at every instruction of the epilogue.  */
  offset = 0;
  for (regno = R4_REGNUM; regno <= R7_REGNUM; regno++)
    if (alm_save_reg_p (regno))
      {
	offset -= UNITS_PER_WORD;
	reg = gen_rtx_REG (SImode, regno);
	addr = plus_constant (Pmode, hard_frame_pointer_rtx, offset);
	insn = emit_move_insn (reg, gen_frame_mem (SImode, addr));
	add_reg_note (insn, REG_CFA_RESTORE, reg);
	RTX_FRAME_RELATED_P (insn) = 1;
      }

  /* No load of the frame may move below the release of the frame.  Once
     sp equals fp, the CFA is reckoned from sp, since the pop that
     follows changes fp.  */
  emit_insn (gen_blockage ());
  insn = emit_move_insn (stack_pointer_rtx, hard_frame_pointer_rtx);
  add_reg_note (insn, REG_CFA_DEF_CFA,
		plus_constant (Pmode, stack_pointer_rtx, 2 * UNITS_PER_WORD));
  RTX_FRAME_RELATED_P (insn) = 1;
  alm_emit_pop (FP_REGNUM, UNITS_PER_WORD);
  alm_emit_pop (LR_REGNUM, 0);
  emit_jump_insn (gen_ret ());
}

/* The value of RETURN_ADDR_RTX.  FRAME is the soft frame pointer for
   COUNT 0, so the return address of the current function is read from
   fp; for a frame further up, FRAME is the fp that its callee saved.  */

rtx
alm_return_addr (int count, rtx frame)
{
  if (count == 0)
    frame = hard_frame_pointer_rtx;
  return gen_frame_mem (Pmode, plus_constant (Pmode, frame, UNITS_PER_WORD));
}

/* Worker function for TARGET_LOWER_LOCAL_DECL_ALIGNMENT.  sp is aligned
   to 4 bytes, and a local that asks for more lies in a block that the
   function aligns at run time, which costs a register and instructions.
   The machine reads a 64-bit type a word at a time, so a local of one, or
   of a structure that holds one, takes 4 unless its declaration asks for
   more.  */

static void
alm_lower_local_decl_alignment (tree decl)
{
  tree type = TREE_TYPE (decl);

  if (DECL_ALIGN (decl) > STACK_BOUNDARY
      && !DECL_USER_ALIGN (decl)
      && !TYPE_USER_ALIGN (type)
      && !TYPE_ATOMIC (strip_array_types (type)))
    SET_DECL_ALIGN (decl, STACK_BOUNDARY);
}

/* Calls

   Every argument is passed on the stack, in slots of 4 bytes, the first
   at sp on entry to the callee.  A parameter whose type asks for more
   alignment and whose address is taken is copied on entry to a block
   whose address the function rounds up at run time, as a local that
   asks for it lies in one; the change of alm-gcc.patch to function.cc
   makes the copy, which no hook decides.  The result is in r0, its
   upper half in r1; a char or a short comes back extended to 32 bits by
   its sign or with zeros, as clang returns it and as a caller of either
   compiler expects it.  An aggregate, a complex number and a value of
   more than 8 bytes are returned in memory that the caller passes by a
   hidden pointer, as clang returns them and as GDB and LLDB look for
   them.  */

/* Worker function for TARGET_FUNCTION_ARG.  */

static rtx
alm_function_arg (cumulative_args_t, const function_arg_info &)
{
  return NULL_RTX;
}

/* Worker function for TARGET_FUNCTION_ARG_ADVANCE.  */

static void
alm_function_arg_advance (cumulative_args_t cum_v,
			  const function_arg_info &arg)
{
  CUMULATIVE_ARGS *cum = get_cumulative_args (cum_v);

  *cum += ROUND_UP (arg.promoted_size_in_bytes (), UNITS_PER_WORD);
}

/* Worker function for TARGET_RETURN_IN_MEMORY.  */

static bool
alm_return_in_memory (const_tree type, const_tree)
{
  HOST_WIDE_INT size;

  if (TYPE_MODE (type) == BLKmode || AGGREGATE_TYPE_P (type)
      || TREE_CODE (type) == COMPLEX_TYPE)
    return true;
  size = int_size_in_bytes (type);
  return size < 0 || size > 2 * UNITS_PER_WORD;
}

/* Worker function for TARGET_PROMOTE_FUNCTION_MODE.  A result narrower
   than a word is returned as a word; an argument keeps its mode, since
   TARGET_PROMOTE_PROTOTYPES has made a char or a short an int.  */

static machine_mode
alm_promote_function_mode (const_tree, machine_mode mode, int *,
			   const_tree, int for_return)
{
  if (for_return
      && GET_MODE_CLASS (mode) == MODE_INT
      && GET_MODE_SIZE (mode) < UNITS_PER_WORD)
    return SImode;
  return mode;
}

/* Worker function for TARGET_FUNCTION_VALUE.  */

static rtx
alm_function_value (const_tree valtype, const_tree func, bool)
{
  machine_mode mode = TYPE_MODE (valtype);
  int unsignedp = TYPE_UNSIGNED (valtype);

  mode = promote_function_mode (valtype, mode, &unsignedp, func, 1);
  return gen_rtx_REG (mode, R0_REGNUM);
}

/* Worker function for TARGET_LIBCALL_VALUE.  */

static rtx
alm_libcall_value (machine_mode mode, const_rtx)
{
  return gen_rtx_REG (mode, R0_REGNUM);
}

/* Worker function for TARGET_FUNCTION_VALUE_REGNO_P.  */

static bool
alm_function_value_regno_p (const unsigned int regno)
{
  return regno == R0_REGNUM;
}

/* Registers */

/* Worker function for TARGET_HARD_REGNO_MODE_OK.  The flags take only
   the CC modes; a value of two words takes two of r0 to r7.  */

static bool
alm_hard_regno_mode_ok (unsigned int regno, machine_mode mode)
{
  if (GET_MODE_CLASS (mode) == MODE_CC)
    return regno == FLAGS_REGNUM;
  if (regno == FLAGS_REGNUM)
    return false;
  if (GET_MODE_SIZE (mode) > UNITS_PER_WORD)
    return regno + hard_regno_nregs (regno, mode) <= R7_REGNUM + 1;
  return true;
}

/* Worker function for TARGET_MODES_TIEABLE_P.  */

static bool
alm_modes_tieable_p (machine_mode mode1, machine_mode mode2)
{
  return ((GET_MODE_CLASS (mode1) == MODE_CC)
	  == (GET_MODE_CLASS (mode2) == MODE_CC));
}

/* Worker function for TARGET_FIXED_CONDITION_CODE_REGS.  */

static bool
alm_fixed_condition_code_regs (unsigned int *p1, unsigned int *p2)
{
  *p1 = FLAGS_REGNUM;
  *p2 = INVALID_REGNUM;
  return true;
}

/* Addressing */

/* True if X is a register that may be the base of an address.  */

static bool
alm_base_reg_p (rtx x, bool strict)
{
  unsigned int regno;

  if (!REG_P (x))
    return false;
  regno = REGNO (x);
  if (strict)
    return REGNO_OK_FOR_BASE_P (regno);
  return regno >= FIRST_PSEUDO_REGISTER || GENERAL_REGNO_P (regno);
}

/* Worker function for TARGET_LEGITIMATE_ADDRESS_P.  An address is a
   register, or a register plus a signed 16-bit offset that reaches
   every byte of the access.  */

static bool
alm_legitimate_address_p (machine_mode mode, rtx x, bool strict,
			  code_helper = ERROR_MARK)
{
  HOST_WIDE_INT offset, size;

  if (alm_base_reg_p (x, strict))
    return true;
  if (GET_CODE (x) != PLUS || !alm_base_reg_p (XEXP (x, 0), strict)
      || !CONST_INT_P (XEXP (x, 1)))
    return false;

  offset = INTVAL (XEXP (x, 1));
  size = GET_MODE_SIZE (mode);
  if (size > UNITS_PER_WORD)
    return IN_RANGE (offset, -32768, 32767 - (size - UNITS_PER_WORD));
  return IN_RANGE (offset, -32768, 32767);
}

/* Worker function for TARGET_RTX_COSTS.  A number of 16 bits is an
   immediate of add, sub and cmp; a larger one, or a symbol, takes an
   `li' first.  mul takes 32 clocks and a shift one clock a bit, less than
   the fetch of one instruction over the bus, so in 32 bits each costs
   one instruction.  A divide, and a multiply or shift of 64 bits, is a
   call to the runtime.  */

static bool
alm_rtx_costs (rtx x, machine_mode mode, int, int, int *total, bool)
{
  switch (GET_CODE (x))
    {
    case CONST_INT:
      if (IN_RANGE (INTVAL (x), -32768, 32767))
	*total = 0;
      else
	*total = COSTS_N_INSNS (1);
      return true;

    case CONST:
    case LABEL_REF:
    case SYMBOL_REF:
      *total = COSTS_N_INSNS (1);
      return true;

    case MULT:
    case ASHIFT:
    case ASHIFTRT:
    case LSHIFTRT:
      if (GET_MODE_SIZE (mode) <= UNITS_PER_WORD)
	{
	  *total = COSTS_N_INSNS (1);
	  return false;
	}
      *total = COSTS_N_INSNS (40);
      return true;

    case DIV:
    case UDIV:
    case MOD:
    case UMOD:
      *total = COSTS_N_INSNS (GET_MODE_SIZE (mode) > UNITS_PER_WORD
			      ? 40 : 20);
      return true;

    default:
      return false;
    }
}

/* Worker function for TARGET_ADDRESS_COST.  Every address the port
   takes, a register with or without an offset, costs the same.  */

static int
alm_address_cost (rtx, machine_mode, addr_space_t, bool)
{
  return 0;
}

/* Assembly Output */

/* The names the assembler takes for registers: those of the CPU, the
   control registers and the registers of the dot-product unit.  A symbol
   of the same name is written in quotes.  */

static const char *const alm_reserved_names[] =
{
  "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
  "fp", "sp", "lr", "ip", "flags",
  "cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7", "cr8",
  "w0", "w1", "w2", "x0", "x1", "x2"
};

/* The value of ASM_OUTPUT_LABELREF.  */

void
alm_output_labelref (FILE *file, const char *name)
{
  size_t i;

  name = targetm.strip_name_encoding (name);
  for (i = 0; i < ARRAY_SIZE (alm_reserved_names); i++)
    if (strcmp (name, alm_reserved_names[i]) == 0)
      {
	fprintf (file, "\"%s%s\"", user_label_prefix, name);
	return;
      }
  fprintf (file, "%s%s", user_label_prefix, name);
}

/* The suffix of `j' for the condition CODE.  */

static const char *
alm_condition_suffix (enum rtx_code code)
{
  switch (code)
    {
    case EQ:  return "e";
    case NE:  return "ne";
    case LT:  return "l";
    case GE:  return "ge";
    case LE:  return "le";
    case GT:  return "g";
    case LTU: return "b";
    case GEU: return "ae";
    case LEU: return "be";
    case GTU: return "a";
    default:  gcc_unreachable ();
    }
}

/* Worker function for TARGET_PRINT_OPERAND_ADDRESS.  */

static void
alm_print_operand_address (FILE *file, machine_mode, rtx x)
{
  switch (GET_CODE (x))
    {
    case REG:
      fprintf (file, "0(%s)", reg_names[REGNO (x)]);
      break;

    case PLUS:
      gcc_assert (REG_P (XEXP (x, 0)) && CONST_INT_P (XEXP (x, 1)));
      fprintf (file, HOST_WIDE_INT_PRINT_DEC "(%s)", INTVAL (XEXP (x, 1)),
	       reg_names[REGNO (XEXP (x, 0))]);
      break;

    default:
      output_addr_const (file, x);
      break;
    }
}

/* Worker function for TARGET_PRINT_OPERAND.  The code `C' prints the
   condition of a comparison as the suffix of `j', and `N' the opposite
   condition, for the jump over a long jump.  */

static void
alm_print_operand (FILE *file, rtx x, int code)
{
  if (code == 'C')
    {
      fputs (alm_condition_suffix (GET_CODE (x)), file);
      return;
    }
  if (code == 'N')
    {
      fputs (alm_condition_suffix (reverse_condition (GET_CODE (x))), file);
      return;
    }
  if (code != 0)
    output_operand_lossage ("invalid operand code '%c'", code);

  switch (GET_CODE (x))
    {
    case REG:
      fputs (reg_names[REGNO (x)], file);
      break;

    case MEM:
      output_address (GET_MODE (x), XEXP (x, 0));
      break;

    default:
      output_addr_const (file, x);
      break;
    }
}

/* The Global `targetm' Variable.  */

#undef  TARGET_OPTION_OVERRIDE
#define TARGET_OPTION_OVERRIDE alm_option_override

#undef  TARGET_FRAME_POINTER_REQUIRED
#define TARGET_FRAME_POINTER_REQUIRED hook_bool_void_true

#undef  TARGET_LOWER_LOCAL_DECL_ALIGNMENT
#define TARGET_LOWER_LOCAL_DECL_ALIGNMENT alm_lower_local_decl_alignment

#undef  TARGET_PROMOTE_PROTOTYPES
#define TARGET_PROMOTE_PROTOTYPES hook_bool_const_tree_true
#undef  TARGET_PROMOTE_FUNCTION_MODE
#define TARGET_PROMOTE_FUNCTION_MODE alm_promote_function_mode
#undef  TARGET_MUST_PASS_IN_STACK
#define TARGET_MUST_PASS_IN_STACK must_pass_in_stack_var_size
#undef  TARGET_FUNCTION_ARG
#define TARGET_FUNCTION_ARG alm_function_arg
#undef  TARGET_FUNCTION_ARG_ADVANCE
#define TARGET_FUNCTION_ARG_ADVANCE alm_function_arg_advance
#undef  TARGET_RETURN_IN_MEMORY
#define TARGET_RETURN_IN_MEMORY alm_return_in_memory
#undef  TARGET_FUNCTION_VALUE
#define TARGET_FUNCTION_VALUE alm_function_value
#undef  TARGET_LIBCALL_VALUE
#define TARGET_LIBCALL_VALUE alm_libcall_value
#undef  TARGET_FUNCTION_VALUE_REGNO_P
#define TARGET_FUNCTION_VALUE_REGNO_P alm_function_value_regno_p

#undef  TARGET_HARD_REGNO_MODE_OK
#define TARGET_HARD_REGNO_MODE_OK alm_hard_regno_mode_ok
#undef  TARGET_MODES_TIEABLE_P
#define TARGET_MODES_TIEABLE_P alm_modes_tieable_p
#undef  TARGET_FIXED_CONDITION_CODE_REGS
#define TARGET_FIXED_CONDITION_CODE_REGS alm_fixed_condition_code_regs

#undef  TARGET_LEGITIMATE_ADDRESS_P
#define TARGET_LEGITIMATE_ADDRESS_P alm_legitimate_address_p
#undef  TARGET_RTX_COSTS
#define TARGET_RTX_COSTS alm_rtx_costs
#undef  TARGET_ADDRESS_COST
#define TARGET_ADDRESS_COST alm_address_cost

#undef  TARGET_PRINT_OPERAND
#define TARGET_PRINT_OPERAND alm_print_operand
#undef  TARGET_PRINT_OPERAND_ADDRESS
#define TARGET_PRINT_OPERAND_ADDRESS alm_print_operand_address

#undef  TARGET_CONSTANT_ALIGNMENT
#define TARGET_CONSTANT_ALIGNMENT constant_alignment_word_strings

struct gcc_target targetm = TARGET_INITIALIZER;

#include "gt-alm.h"

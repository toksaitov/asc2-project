/* Target-dependent code of Alm, the instruction set of the Almurut II
   SoC, for GDB.

   This file is part of the Alm port of GDB.  It is free software under
   the GNU General Public License, version 3 or later, as GDB is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

/* The architecture alm: its registers, taken from the target description
   of the debug interface; its breakpoint; the frames of its functions and
   of the kernels' traps; the values that functions return; and the calls
   that GDB makes in the program.  */

#include "arch-utils.h"
#include "dwarf2/frame.h"
#include "extract-store-integer.h"
#include "frame-base.h"
#include "frame-unwind.h"
#include "gdbarch.h"
#include "gdbcore.h"
#include "gdbtypes.h"
#include "minsyms.h"
#include "regcache.h"
#include "reggroups.h"
#include "symtab.h"
#include "target-descriptions.h"
#include "trad-frame.h"
#include "value.h"
#include "alm-tdep.h"

#include "features/alm-core.c"
#include "features/alm-sys.c"
#include "features/alm-dot.c"

/* Registers */

/* The names that each feature of the description must give its
   registers, in the order of their numbers.  */

static const char *const alm_core_names[ALM_NUM_CORE_REGS] = {
  "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7",
  "fp", "sp", "lr", "ip", "flags"
};

static const char *const alm_sys_names[] = {
  "cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7", "cr8", "ksp"
};

static const char *const alm_dot_names[2][ALM_DOT_ROWS] = {
  { "w0", "w1", "w2" },
  { "x0", "x1", "x2" }
};

/* The description of a server that sends none: the three features of
   target.xml, from the C files that GDB makes of their copies in
   features/.  */

static const struct target_desc *
alm_default_tdesc (void)
{
  static const struct target_desc *tdesc;

  if (tdesc == NULL)
    {
      target_desc_up result = allocate_target_description ();

      set_tdesc_architecture (result.get (), bfd_scan_arch ("alm"));
      create_feature_alm_core (result.get (), ALM_R0_REGNUM);
      create_feature_alm_sys (result.get (), ALM_CR0_REGNUM);
      create_feature_alm_dot (result.get (), ALM_W0_REGNUM);
      tdesc = result.release ();
    }
  return tdesc;
}

/* Gives each register of the description the number of the debug
   interface.  The core feature is required.  The other two are taken
   when they are there, and only whole.  Returns false for a description
   that GDB cannot use.  */

static bool
alm_validate_tdesc (const struct target_desc *tdesc,
		    struct tdesc_arch_data *data, alm_gdbarch_tdep *tdep)
{
  const struct tdesc_feature *feature;
  bool valid = true;
  int i, row;

  feature = tdesc_find_feature (tdesc, "org.asc2.alm.core");
  if (feature == NULL)
    return false;
  for (i = 0; i < ALM_NUM_CORE_REGS; i++)
    valid &= tdesc_numbered_register (feature, data, ALM_R0_REGNUM + i,
				      alm_core_names[i]);

  feature = tdesc_find_feature (tdesc, "org.asc2.alm.sys");
  if (feature != NULL)
    {
      for (i = 0; i < ARRAY_SIZE (alm_sys_names); i++)
	valid &= tdesc_numbered_register (feature, data, ALM_CR0_REGNUM + i,
					  alm_sys_names[i]);
      tdep->has_sys = true;
    }

  feature = tdesc_find_feature (tdesc, "org.asc2.alm.dot");
  if (feature != NULL)
    {
      for (row = 0; row < ALM_DOT_ROWS; row++)
	{
	  valid &= tdesc_numbered_register (feature, data,
					    ALM_W0_REGNUM + row,
					    alm_dot_names[0][row]);
	  valid &= tdesc_numbered_register (feature, data,
					    ALM_X0_REGNUM + row,
					    alm_dot_names[1][row]);
	}
      tdep->has_dot = true;
    }

  return valid;
}

/* `info registers' shows the core registers, and the groups `system'
   and `vector' of the description the others.  */

static bool
alm_register_reggroup_p (struct gdbarch *gdbarch, int regnum,
			 const struct reggroup *group)
{
  int ret;

  if (group == general_reggroup)
    return regnum < ALM_NUM_CORE_REGS;
  ret = tdesc_register_in_reggroup_p (gdbarch, regnum, group);
  if (ret != -1)
    return ret != 0;
  return default_register_reggroup_p (gdbarch, regnum, group);
}

/* The DWARF numbers of clang are the numbers of the debug interface.  */

static int
alm_dwarf2_reg_to_regnum (struct gdbarch *gdbarch, int reg)
{
  if (reg < 0 || reg >= ALM_NUM_REGS)
    return -1;
  return reg;
}

/* Instructions */

/* An instruction is one 32-bit word, its low byte first: the opcode in
   bits 7:0, register B in bits 11:8, register A in bits 15:12 and a
   signed 16-bit immediate value in bits 31:16 (asc.h, "Instruction
   Encoding").  Bit 7 of the opcode selects the immediate form.  The
   analysers below decode only the instructions of the prologues, the
   epilogues and the kernels' trap entries.  */

#define ALM_INSN_SIZE 4

#define ALM_OPC_IRET 0x04	/* iret */
#define ALM_OPC_MFC  0x08	/* mov crA B */
#define ALM_OPC_MOV  0x10	/* mov A B */
#define ALM_OPC_LI   0x90	/* li imm B */
#define ALM_OPC_LIH  0x91	/* lih imm B */
#define ALM_OPC_PUSH 0x12	/* push A */
#define ALM_OPC_POP  0x13	/* pop B */
#define ALM_OPC_SR   0x14	/* sr A imm(B) */
#define ALM_OPC_ADD  0x20	/* add A B */
#define ALM_OPC_ADDI 0xa0	/* add imm B */
#define ALM_OPC_SUB  0x22	/* sub A B */
#define ALM_OPC_SUBI 0xa2	/* sub imm B */
#define ALM_OPC_AND  0x25	/* and A B */
#define ALM_OPC_ANDI 0xa5	/* and imm B */
#define ALM_OPC_RET  0x32	/* ret */

struct alm_insn
{
  int opc;			/* the opcode, or -1 for a word not read */
  int a;
  int b;
  int imm;
};

static struct alm_insn
alm_decode (struct gdbarch *gdbarch, CORE_ADDR pc)
{
  struct alm_insn insn = { -1, 0, 0, 0 };
  ULONGEST word;

  if (!safe_read_memory_unsigned_integer (pc, ALM_INSN_SIZE,
					  gdbarch_byte_order_for_code (gdbarch),
					  &word))
    return insn;
  insn.opc = word & 0xff;
  insn.b = (word >> 8) & 0xf;
  insn.a = (word >> 12) & 0xf;
  insn.imm = (int16_t) (word >> 16);
  return insn;
}

static bool
alm_insn_is (const struct alm_insn &insn, int opc, int a, int b)
{
  return insn.opc == opc && insn.a == a && insn.b == b && insn.imm == 0;
}

/* Prologues */

/* Every function that clang or TinyCC compiles starts with the same
   prologue (asc2-llvm/Readme.md, "Code Generation"):

       push lr          the return address, at 4(fp)
       push fp          the caller's fp, at 0(fp)
       mov sp fp
       sub N sp         or li N r3, lih N r3, sub r3 sp
       [and -A sp]      or li -A r3, lih -A r3, and r3 sp
       sr r4 -K(fp)     each of r4-r7 that the function keeps
       [mov sp r7]

   and ends with `mov fp sp', `pop fp', `pop lr' and `ret'.  GCC pushes
   the registers that it keeps right after `mov sp fp', the first at
   -4(fp) and each next one 4 bytes below, and then makes room with
   `add -N sp', or with `li -N r0', `lih -N r0', `add r0 sp'
   (asc2-gcc/gcc/config/alm/alm.cc).  Code of assembly may push registers
   after `push fp' with no `mov sp fp' at all, as Rach2's
   `keep_registers' does; such a frame is known only as far as its
   prologue goes.

   The analyser follows sp down from the CFA, the sp that the function
   was called with, through each push and each change of sp by a known
   amount, and keeps each saved register's place as an offset from the
   CFA.  */

static bool
alm_keeps (int regnum)
{
  return regnum >= ALM_R4_REGNUM && regnum <= ALM_R7_REGNUM;
}

struct alm_prologue
{
  CORE_ADDR end;		/* the address after the prologue */
  bool frame;			/* `mov sp fp' has run: fp is CFA - 8 */
  int depth;			/* CFA - sp, until the frame is aligned */
  bool saved[ALM_NUM_CORE_REGS];	/* the registers saved */
  int offset[ALM_NUM_CORE_REGS];	/* and their places from the CFA */
};

static void
alm_prologue_push (struct alm_prologue *s, int regnum)
{
  s->depth += 4;
  s->saved[regnum] = true;
  s->offset[regnum] = -s->depth;
}

/* Reads the prologue of the function at START.  The instructions before
   LIMIT, the address where the frame is now, have run, and P is the
   state after them.  */

static void
alm_analyze_prologue (struct gdbarch *gdbarch, CORE_ADDR start,
		      CORE_ADDR limit, struct alm_prologue *p)
{
  struct alm_prologue s;	/* the state after each instruction read */
  int32_t value[ALM_R3_REGNUM + 1] = { 0 };	/* r0 and r3 after li, lih */
  CORE_ADDR pc;
  int i;

  memset (&s, 0, sizeof (s));
  *p = s;
  for (pc = start, i = 0; i < 24; pc += ALM_INSN_SIZE, i++)
    {
      struct alm_insn insn = alm_decode (gdbarch, pc);
      bool to_sp = insn.b == ALM_SP_REGNUM;
      bool size_reg = insn.a == ALM_R0_REGNUM || insn.a == ALM_R3_REGNUM;

      /* A function that does not start with `push lr' keeps no frame of
	 its own.  */
      if (i == 0 && !alm_insn_is (insn, ALM_OPC_PUSH, ALM_LR_REGNUM, 0))
	break;
      else if (i == 0)
	alm_prologue_push (&s, ALM_LR_REGNUM);
      else if (i == 1 && alm_insn_is (insn, ALM_OPC_PUSH, ALM_FP_REGNUM, 0))
	alm_prologue_push (&s, ALM_FP_REGNUM);
      else if (insn.opc == ALM_OPC_PUSH && alm_keeps (insn.a)
	       && insn.b == 0 && insn.imm == 0 && !s.saved[insn.a])
	alm_prologue_push (&s, insn.a);
      else if (alm_insn_is (insn, ALM_OPC_MOV, ALM_SP_REGNUM, ALM_FP_REGNUM)
	       && s.saved[ALM_FP_REGNUM] && s.depth == 8 && !s.frame)
	s.frame = true;
      else if (insn.opc == ALM_OPC_SUBI && insn.a == 0 && to_sp)
	s.depth += insn.imm;
      else if (insn.opc == ALM_OPC_ADDI && insn.a == 0 && to_sp)
	s.depth -= insn.imm;
      else if (insn.opc == ALM_OPC_LI && insn.a == 0
	       && (insn.b == ALM_R0_REGNUM || insn.b == ALM_R3_REGNUM))
	value[insn.b] = insn.imm;
      else if (insn.opc == ALM_OPC_LIH && insn.a == 0
	       && (insn.b == ALM_R0_REGNUM || insn.b == ALM_R3_REGNUM))
	value[insn.b] = (int32_t) (((uint32_t) insn.imm << 16)
				   | (value[insn.b] & 0xffff));
      else if (insn.opc == ALM_OPC_SUB && size_reg && to_sp && insn.imm == 0)
	s.depth += value[insn.a];
      else if (insn.opc == ALM_OPC_ADD && size_reg && to_sp && insn.imm == 0)
	s.depth -= value[insn.a];
      else if (((insn.opc == ALM_OPC_ANDI && insn.a == 0)
		|| (insn.opc == ALM_OPC_AND && insn.a == ALM_R3_REGNUM
		    && insn.imm == 0))
	       && to_sp && s.frame)
	;			/* the alignment: from here on only fp knows */
      else if (alm_insn_is (insn, ALM_OPC_MOV, ALM_SP_REGNUM, ALM_R7_REGNUM)
	       && s.frame)
	;
      else if (insn.opc == ALM_OPC_SR && alm_keeps (insn.a)
	       && insn.b == ALM_FP_REGNUM && insn.imm < 0 && s.frame
	       && !s.saved[insn.a])
	{
	  s.saved[insn.a] = true;
	  s.offset[insn.a] = insn.imm - 8;
	}
      else
	break;

      if (pc < limit)
	*p = s;
    }
  p->end = pc;
}

/* Reads the epilogue that the frame at PC, with sp at SP, may stand in:
   the pops of the registers that the function keeps and the release of
   room by `add N sp', in any order, then `pop fp', `pop lr' and `ret',
   or the end of it.  Sets the CFA and the places of the registers that
   are still to be popped, and returns false for code that is no
   epilogue.  */

static bool
alm_analyze_epilogue (struct gdbarch *gdbarch, CORE_ADDR pc, CORE_ADDR sp,
		      CORE_ADDR *cfa, trad_frame_saved_reg *saved_regs)
{
  int place[ALM_NUM_CORE_REGS];	/* each popped register, above sp */
  int last = -1;		/* the register of the last pop */
  int depth = 0;
  int i, regnum;

  for (regnum = 0; regnum < ALM_NUM_CORE_REGS; regnum++)
    place[regnum] = -1;
  for (i = 0; i < 12; pc += ALM_INSN_SIZE, i++)
    {
      struct alm_insn insn = alm_decode (gdbarch, pc);
      bool is_ret = alm_insn_is (insn, ALM_OPC_RET, 0, 0);
      bool is_pop = insn.opc == ALM_OPC_POP && insn.a == 0 && insn.imm == 0;

      if (last == ALM_FP_REGNUM && !(is_pop && insn.b == ALM_LR_REGNUM))
	return false;
      if (last == ALM_LR_REGNUM && !is_ret)
	return false;

      if (is_ret)
	{
	  *cfa = sp + depth;
	  for (regnum = 0; regnum < ALM_NUM_CORE_REGS; regnum++)
	    if (place[regnum] >= 0)
	      saved_regs[regnum].set_addr (sp + place[regnum]);
	  if (last != ALM_LR_REGNUM)
	    saved_regs[ALM_IP_REGNUM].set_realreg (ALM_LR_REGNUM);
	  return true;
	}
      else if (is_pop
	       && (alm_keeps (insn.b) || insn.b == ALM_FP_REGNUM
		   || insn.b == ALM_LR_REGNUM)
	       && place[insn.b] < 0)
	{
	  place[insn.b] = depth;
	  depth += 4;
	  last = insn.b;
	}
      else if (insn.opc == ALM_OPC_ADDI && insn.a == 0
	       && insn.b == ALM_SP_REGNUM && insn.imm > 0)
	depth += insn.imm;
      else
	return false;
    }
  return false;
}

/* The end of a prologue is the second line of the function, as the line
   table gives it, or else the end that the analyser finds.  */

static CORE_ADDR
alm_skip_prologue (struct gdbarch *gdbarch, CORE_ADDR pc)
{
  CORE_ADDR func_addr;
  struct alm_prologue p;

  if (find_pc_partial_function (pc, NULL, &func_addr, NULL))
    {
      CORE_ADDR post_prologue_pc
	= skip_prologue_using_sal (gdbarch, func_addr);
      if (post_prologue_pc != 0)
	return std::max (pc, post_prologue_pc);
    }

  alm_analyze_prologue (gdbarch, pc, (CORE_ADDR) -1, &p);
  return p.end;
}

/* Frames of Functions */

/* The unwinder of a function with no call frame information: the
   prologue analyser says how far the frame is built, and in the body the
   frame chain gives the caller's frame, with the saved fp at 0(fp) and
   the return address at 4(fp).  The canonical frame address (CFA) is the
   sp that the function was called with, fp + 8 in the body.  In the body
   of a function that pushes lr but never sets fp, sp may have moved in
   ways that the analyser does not follow, so the frame has no caller
   that GDB can find.

   A frame's lr still holds its return address when nothing has called
   out of the frame since: in the innermost frame, and in the frame that
   a trap or a call of GDB has interrupted.  There a frame may stand at
   any instruction of its prologue or its epilogue, or be a function that
   keeps no frame.  */

struct alm_frame_cache
{
  CORE_ADDR func;		/* the function's start, or 0 if unknown */
  CORE_ADDR cfa;		/* the canonical frame address */
  bool outermost;		/* the frame has no caller GDB can find */
  trad_frame_saved_reg *saved_regs;
};

static bool
alm_lr_is_live (const frame_info_ptr &this_frame)
{
  frame_info_ptr next = get_next_frame (this_frame);

  while (next != nullptr && get_frame_type (next) == INLINE_FRAME)
    next = get_next_frame (next);
  return (next == nullptr
	  || get_frame_type (next) == SIGTRAMP_FRAME
	  || get_frame_type (next) == DUMMY_FRAME);
}

static struct alm_frame_cache *
alm_frame_cache (const frame_info_ptr &this_frame, void **this_cache)
{
  struct gdbarch *gdbarch = get_frame_arch (this_frame);
  struct alm_frame_cache *cache;
  struct alm_prologue p;
  CORE_ADDR pc, sp, fp;
  bool live;
  int regnum;

  if (*this_cache != NULL)
    return (struct alm_frame_cache *) *this_cache;

  cache = frame_obstack_zalloc<struct alm_frame_cache> ();
  *this_cache = cache;
  cache->saved_regs = trad_frame_alloc_saved_regs (this_frame);

  /* A frame that a trap has interrupted has no sp that GDB knows while
     the mode of the trap is not known.  */
  if (get_frame_register_value (this_frame, ALM_SP_REGNUM)->optimized_out ())
    {
      cache->outermost = true;
      return cache;
    }

  pc = get_frame_pc (this_frame);
  sp = get_frame_register_unsigned (this_frame, ALM_SP_REGNUM);
  fp = get_frame_register_unsigned (this_frame, ALM_FP_REGNUM);
  live = alm_lr_is_live (this_frame);
  cache->func = get_frame_func (this_frame);

  if (cache->func != 0)
    alm_analyze_prologue (gdbarch, cache->func, pc, &p);
  else
    {
      /* No symbol: the frame chain is all there is.  */
      memset (&p, 0, sizeof (p));
      p.frame = true;
      p.saved[ALM_LR_REGNUM] = p.saved[ALM_FP_REGNUM] = true;
      p.offset[ALM_LR_REGNUM] = -4;
      p.offset[ALM_FP_REGNUM] = -8;
    }

  if (live && alm_analyze_epilogue (gdbarch, pc, sp, &cache->cfa,
				    cache->saved_regs))
    ;
  else if (!p.saved[ALM_LR_REGNUM])
    {
      /* Nothing pushed yet: the return address is in lr, unless a
	 function that keeps no frame has called out and lost it.  */
      if (!live)
	{
	  cache->outermost = true;
	  return cache;
	}
      cache->cfa = sp;
      cache->saved_regs[ALM_IP_REGNUM].set_realreg (ALM_LR_REGNUM);
    }
  else if (p.frame || pc <= p.end)
    {
      if (p.frame && fp == 0)
	{
	  cache->outermost = true;
	  return cache;
	}
      cache->cfa = p.frame ? fp + 8 : sp + p.depth;
      for (regnum = 0; regnum < ALM_NUM_CORE_REGS; regnum++)
	if (p.saved[regnum])
	  cache->saved_regs[regnum].set_addr (cache->cfa + p.offset[regnum]);
    }
  else
    {
      /* The body of a function that pushed lr and never set fp.  */
      cache->outermost = true;
      return cache;
    }

  /* The caller continues at the return address, with sp at the CFA.  A
     call may change r0-r3 and the flags, so their values in the caller
     are lost.  */
  if (cache->saved_regs[ALM_LR_REGNUM].is_addr ())
    cache->saved_regs[ALM_IP_REGNUM] = cache->saved_regs[ALM_LR_REGNUM];
  cache->saved_regs[ALM_SP_REGNUM].set_value (cache->cfa);
  for (regnum = ALM_R0_REGNUM; regnum <= ALM_R3_REGNUM; regnum++)
    cache->saved_regs[regnum].set_unknown ();
  cache->saved_regs[ALM_FLAGS_REGNUM].set_unknown ();
  return cache;
}

class alm_frame_unwind : public frame_unwind
{
public:
  alm_frame_unwind ()
    : frame_unwind ("alm prologue", NORMAL_FRAME, FRAME_UNWIND_ARCH, nullptr)
  { }

  enum unwind_stop_reason stop_reason (const frame_info_ptr &this_frame,
				       void **this_cache) const override
  {
    struct alm_frame_cache *cache = alm_frame_cache (this_frame, this_cache);

    return cache->outermost ? UNWIND_OUTERMOST : UNWIND_NO_REASON;
  }

  void this_id (const frame_info_ptr &this_frame, void **this_cache,
		struct frame_id *this_id) const override
  {
    struct alm_frame_cache *cache = alm_frame_cache (this_frame, this_cache);

    if (cache->outermost)
      *this_id = outer_frame_id;
    else
      *this_id = frame_id_build (cache->cfa,
				 cache->func != 0
				 ? cache->func : get_frame_pc (this_frame));
  }

  struct value *prev_register (const frame_info_ptr &this_frame,
			       void **this_cache, int regnum) const override
  {
    struct alm_frame_cache *cache = alm_frame_cache (this_frame, this_cache);

    return trad_frame_get_prev_register (this_frame, cache->saved_regs,
					 regnum);
  }
};

static const alm_frame_unwind alm_frame_unwinder;

static CORE_ADDR
alm_frame_base_address (const frame_info_ptr &this_frame, void **this_cache)
{
  struct alm_frame_cache *cache = alm_frame_cache (this_frame, this_cache);

  return cache->cfa;
}

static const struct frame_base alm_frame_base = {
  &alm_frame_unwinder,
  alm_frame_base_address,
  alm_frame_base_address,
  alm_frame_base_address
};

/* The rules of the call frame information before a function's own:
   the caller continues at the return address in lr and has sp at the
   CFA, r0-r3 and the flags are lost in a call, and the other registers
   are kept.  */

static void
alm_dwarf2_init_reg (struct gdbarch *gdbarch, int regnum,
		     struct dwarf2_frame_state_reg *reg,
		     const frame_info_ptr &this_frame)
{
  if (regnum == ALM_IP_REGNUM)
    reg->how = DWARF2_FRAME_REG_RA;
  else if (regnum == ALM_SP_REGNUM)
    reg->how = DWARF2_FRAME_REG_CFA;
  else if (regnum <= ALM_R3_REGNUM || regnum == ALM_FLAGS_REGNUM)
    reg->how = DWARF2_FRAME_REG_UNDEFINED;
  else
    reg->how = DWARF2_FRAME_REG_SAME_VALUE;
}

/* Frames of Traps */

/* A trap leaves the resume address in `cr1' and the flags in `cr4' and
   writes nothing to memory.  The kernel's entry code saves the registers
   on its stack, right below the kernel's sp at the trap, the top T of
   the frame.  A frame of each kernel is laid out as the kernel saves it,
   with the offset of each register from the lowest word; `sp' is the
   slot of the user's stack pointer, `ip' the one of `cr1' and `flags'
   the one of `cr4'.

   The interrupted code continues at the saved ip with the saved
   registers.  Its sp is the user's stack pointer if the saved flags have
   U, and T if the trap came in kernel mode; while the flags can be read
   neither from their slot nor from `cr4', the sp is not known.  */

struct alm_trap_layout
{
  int size;				/* the bytes of the frame */
  int offset[ALM_NUM_CORE_REGS];	/* each register's slot */
};

/* Rach2, `isr_handler.s': `isr_params_t' of `sys/isr.h'.  */

static const struct alm_trap_layout alm_rach2_layout = {
  60,
  { 20, 24, 28, 32, 36, 40, 44, 48,	/* r0-r7 */
    52, 0, 56, 16, 12 }			/* fp, sp, lr, ip, flags */
};

/* Linux, `arch/alm/kernel/entry.S': `struct pt_regs' of
   `arch/alm/include/asm/ptrace.h'.  */

static const struct alm_trap_layout alm_linux_layout = {
  64,
  { 0, 4, 8, 12, 16, 20, 24, 28,	/* r0-r7 */
    32, 36, 40, 44, 48 }		/* fp, sp, lr, ip, flags */
};

/* The symbols of the code between a trap and its `iret'.  The frame is
   whole at the start of the code after the entry, which the kernels
   reach with sp at the frame's lowest word.  `_restore_registers' is a
   label of Linux's RESTORE_ALL that the symbol table keeps.  A function
   with call frame information is never taken for one of them, since
   that unwinder comes first, and a function without it only if its code
   is what the symbol names (alm_trap_verify).  */

static const struct
{
  const char *name;
  const struct alm_trap_layout *layout;
  bool saved;				/* the frame is whole at the symbol */
} alm_trap_symbols[] = {
  { "isr_entry", &alm_rach2_layout, false },
  { "isr_exit", &alm_rach2_layout, true },
  { "handle_exception", &alm_linux_layout, false },
  { "handle_int", &alm_linux_layout, false },
  { "handle_irq", &alm_linux_layout, false },
  { "ret_from_fork_asm", &alm_linux_layout, true },
  { "ret_from_trap", &alm_linux_layout, true },
  { "_restore_registers", &alm_linux_layout, true }
};

/* The registers whose values the interrupted code still has until the
   entry saves them.  */

static const int alm_trap_live[ALM_NUM_CORE_REGS] = {
  ALM_R0_REGNUM, 1, 2, ALM_R3_REGNUM, ALM_R4_REGNUM, 5, 6, ALM_R7_REGNUM,
  ALM_FP_REGNUM, ALM_CR6_REGNUM, ALM_LR_REGNUM, ALM_CR1_REGNUM,
  ALM_CR4_REGNUM
};

struct alm_trap_cache
{
  CORE_ADDR top;		/* T, the kernel's sp at the trap */
  CORE_ADDR func;		/* the symbol of the entry code */
  trad_frame_saved_reg *saved_regs;
};

/* The state of the code of a trap, run in its effect on sp: how far
   below T sp is, which words of the frame have been written, bit K for
   the word at T - 4 * (K + 1), and whether the slots of ip and the flags
   hold copies of `cr1' and `cr4'.  */

struct alm_trap_state
{
  int depth;
  uint64_t written;
  bool ip_copied;
  bool flags_copied;
  struct alm_insn prev;		/* the instruction before */
};

/* The bit of REGNUM's slot in a frame of LAYOUT.  */

static int
alm_trap_slot (const struct alm_trap_layout *layout, int regnum)
{
  return (layout->size - layout->offset[regnum]) / 4 - 1;
}

static uint64_t
alm_trap_whole (const struct alm_trap_layout *layout)
{
  return ((uint64_t) 1 << (layout->size / 4)) - 1;
}

static void
alm_trap_start (const struct alm_trap_layout *layout, bool saved,
		struct alm_trap_state *s)
{
  memset (s, 0, sizeof (*s));
  s->depth = saved ? layout->size : 0;
  s->written = saved ? alm_trap_whole (layout) : 0;
  s->ip_copied = s->flags_copied = saved;
  s->prev.opc = -1;
}

/* Runs INSN.  Returns false for code that does not keep to the
   frame.  */

static bool
alm_trap_step (const struct alm_trap_layout *layout,
	       const struct alm_insn &insn, struct alm_trap_state *s)
{
  int slot = -1;

  if (insn.opc == -1)
    return false;
  else if (insn.opc == ALM_OPC_PUSH)
    {
      s->depth += 4;
      slot = s->depth / 4 - 1;
    }
  else if (insn.opc == ALM_OPC_POP)
    s->depth -= 4;
  else if (insn.opc == ALM_OPC_SUBI && insn.b == ALM_SP_REGNUM)
    s->depth += insn.imm;
  else if (insn.opc == ALM_OPC_ADDI && insn.b == ALM_SP_REGNUM)
    s->depth -= insn.imm;
  else if (insn.opc == ALM_OPC_SR && insn.b == ALM_SP_REGNUM)
    slot = (s->depth - insn.imm) / 4 - 1;

  if (s->depth < 0 || s->depth > 2 * layout->size)
    return false;
  if (slot >= 0 && slot < layout->size / 4)
    {
      /* `mov crN r0' and then the push or the store of r0 */
      int copied = (s->prev.opc == ALM_OPC_MFC && s->prev.b == insn.a
		    ? ALM_CR0_REGNUM + s->prev.a : -1);

      s->written |= (uint64_t) 1 << slot;
      if (slot == alm_trap_slot (layout, ALM_IP_REGNUM))
	s->ip_copied = copied == ALM_CR1_REGNUM;
      if (slot == alm_trap_slot (layout, ALM_FLAGS_REGNUM))
	s->flags_copied = copied == ALM_CR4_REGNUM;
    }
  s->prev = insn;
  return true;
}

/* Runs the code of a trap from START to PC.  */

static bool
alm_trap_walk (struct gdbarch *gdbarch, CORE_ADDR start, CORE_ADDR pc,
	       const struct alm_trap_layout *layout, bool saved,
	       struct alm_trap_state *s)
{
  CORE_ADDR addr;

  alm_trap_start (layout, saved, s);
  if (pc - start > 64 * ALM_INSN_SIZE)
    return false;
  for (addr = start; addr < pc; addr += ALM_INSN_SIZE)
    if (!alm_trap_step (layout, alm_decode (gdbarch, addr), s))
      return false;
  return true;
}

/* Whether the code at START is the code of a trap that its symbol
   names: from an entry, code that saves the whole frame with `cr1' in
   the slot of ip and `cr4' in the one of the flags; from a symbol where
   the frame is whole, code that takes it off the stack and reaches
   `iret' with sp at T.  An ordinary function that has the name does
   neither in its first 64 instructions.  */

static bool
alm_trap_verify (struct gdbarch *gdbarch, CORE_ADDR start,
		 const struct alm_trap_layout *layout, bool saved)
{
  struct alm_trap_state s;
  CORE_ADDR addr = start;
  int i;

  alm_trap_start (layout, saved, &s);
  for (i = 0; i < 64; i++, addr += ALM_INSN_SIZE)
    {
      struct alm_insn insn = alm_decode (gdbarch, addr);

      if (!saved && s.written == alm_trap_whole (layout)
	  && s.ip_copied && s.flags_copied)
	return true;
      if (saved && insn.opc == ALM_OPC_IRET)
	return s.depth == 0;
      if (!alm_trap_step (layout, insn, &s))
	return false;
    }
  return false;
}

static int
alm_trap_find (const frame_info_ptr &this_frame, void **this_cache)
{
  struct gdbarch *gdbarch = get_frame_arch (this_frame);
  alm_gdbarch_tdep *tdep = gdbarch_tdep<alm_gdbarch_tdep> (gdbarch);
  const struct alm_trap_layout *layout = NULL;
  CORE_ADDR pc = get_frame_pc (this_frame);
  CORE_ADDR start, sp, base, flags;
  struct alm_trap_cache *cache;
  struct alm_trap_state s;
  bool saved = false;
  bool mode_known = true;
  int i;

  bound_minimal_symbol msym
    = lookup_minimal_symbol_by_pc (get_frame_address_in_block (this_frame));
  if (msym.minsym == NULL)
    return 0;
  for (i = 0; i < ARRAY_SIZE (alm_trap_symbols); i++)
    if (strcmp (msym.minsym->linkage_name (), alm_trap_symbols[i].name) == 0)
      {
	layout = alm_trap_symbols[i].layout;
	saved = alm_trap_symbols[i].saved;
      }
  if (layout == NULL)
    return 0;

  start = msym.value_address ();
  if (!alm_trap_verify (gdbarch, start, layout, saved)
      || !alm_trap_walk (gdbarch, start, pc, layout, saved, &s))
    return 0;

  cache = frame_obstack_zalloc<struct alm_trap_cache> ();
  cache->saved_regs = trad_frame_alloc_saved_regs (this_frame);
  sp = get_frame_register_unsigned (this_frame, ALM_SP_REGNUM);
  cache->top = sp + s.depth;
  cache->func = start;
  base = cache->top - layout->size;

  for (i = 0; i < ALM_NUM_CORE_REGS; i++)
    {
      if (s.written & ((uint64_t) 1 << alm_trap_slot (layout, i)))
	cache->saved_regs[i].set_addr (base + layout->offset[i]);
      else if (alm_trap_live[i] < ALM_NUM_CORE_REGS || tdep->has_sys)
	cache->saved_regs[i].set_realreg (alm_trap_live[i]);
      else
	cache->saved_regs[i].set_unknown ();
    }

  /* The interrupted sp, once the mode of the trap is known.  */
  if (cache->saved_regs[ALM_FLAGS_REGNUM].is_addr ())
    flags = get_frame_memory_unsigned (this_frame,
				       base + layout->offset[ALM_FLAGS_REGNUM],
				       4);
  else if (tdep->has_sys)
    flags = get_frame_register_unsigned (this_frame, ALM_CR4_REGNUM);
  else
    {
      flags = 0;
      mode_known = false;
    }
  if (!mode_known)
    cache->saved_regs[ALM_SP_REGNUM].set_unknown ();
  else if ((flags & ALM_FLAG_U) == 0)
    cache->saved_regs[ALM_SP_REGNUM].set_value (cache->top);

  *this_cache = cache;
  return 1;
}

class alm_trap_unwind : public frame_unwind
{
public:
  alm_trap_unwind ()
    : frame_unwind ("alm trap", SIGTRAMP_FRAME, FRAME_UNWIND_ARCH, nullptr)
  { }

  int sniff (const frame_info_ptr &this_frame,
	     void **this_cache) const override
  {
    return alm_trap_find (this_frame, this_cache);
  }

  void this_id (const frame_info_ptr &this_frame, void **this_cache,
		struct frame_id *this_id) const override
  {
    struct alm_trap_cache *cache = (struct alm_trap_cache *) *this_cache;

    *this_id = frame_id_build (cache->top, cache->func);
  }

  struct value *prev_register (const frame_info_ptr &this_frame,
			       void **this_cache, int regnum) const override
  {
    struct alm_trap_cache *cache = (struct alm_trap_cache *) *this_cache;

    return trad_frame_get_prev_register (this_frame, cache->saved_regs,
					 regnum);
  }
};

static const alm_trap_unwind alm_trap_unwinder;

/* Breakpoints */

/* The word 0x000000ff is no instruction: the CPU refuses it with
   exception 0.  A server that keeps its own breakpoints never writes
   it.  */

constexpr gdb_byte alm_break_insn[4] = { 0xff, 0x00, 0x00, 0x00 };

using alm_breakpoint = BP_MANIPULATION (alm_break_insn);

/* Return Values */

/* A scalar of up to 8 bytes comes back in r0, and its high word in r1;
   one narrower than 4 bytes is extended to 32 bits by its type.  A
   structure, a union, an array or a complex number goes to a place
   whose address the caller passes as a hidden first argument
   (asc2-llvm, clang/lib/CodeGen/Targets/Alm.cpp): the word at the CFA,
   the lowest word of the arguments.

   A word of the result that the regcache cannot read, such as r1 from a
   server that reports it unavailable, is marked unavailable in the
   value, so that GDB prints `<unavailable>' and not a word of zeros.  */

static enum return_value_convention
alm_return_value (struct gdbarch *gdbarch, struct value *function,
		  struct type *valtype, struct regcache *regcache,
		  struct value **read_value, const gdb_byte *writebuf)
{
  enum bfd_endian byte_order = gdbarch_byte_order (gdbarch);
  enum type_code code = valtype->code ();
  int len = valtype->length ();
  gdb_byte *readbuf = NULL;
  int i;

  if (code == TYPE_CODE_STRUCT || code == TYPE_CODE_UNION
      || code == TYPE_CODE_ARRAY || code == TYPE_CODE_COMPLEX || len > 8)
    return RETURN_VALUE_STRUCT_CONVENTION;

  if (writebuf != NULL && len < 4)
    {
      ULONGEST word;

      if (valtype->is_unsigned ())
	word = extract_unsigned_integer (writebuf, len, byte_order);
      else
	word = extract_signed_integer (writebuf, len, byte_order);
      regcache_cooked_write_unsigned (regcache, ALM_R0_REGNUM,
				      word & 0xffffffff);
      writebuf = NULL;
    }

  if (read_value != NULL)
    {
      *read_value = value::allocate (valtype);
      readbuf = (*read_value)->contents_raw ().data ();
    }

  for (i = 0; i * 4 < len; i++)
    {
      int part = std::min (len - i * 4, 4);

      if (readbuf != NULL
	  && regcache->cooked_read_part (ALM_R0_REGNUM + i, 0, part,
					 readbuf + i * 4) != REG_VALID)
	(*read_value)->mark_bytes_unavailable (i * 4, part);
      if (writebuf != NULL)
	regcache->cooked_write_part (ALM_R0_REGNUM + i, 0, part,
				     writebuf + i * 4);
    }
  return RETURN_VALUE_REGISTER_CONVENTION;
}

/* The place of a structure that the function of CUR_FRAME returns, for
   `finish': the hidden argument, which the caller still has at its sp
   after the return.  */

static CORE_ADDR
alm_get_return_buf_addr (struct type *val_type,
			 const frame_info_ptr &cur_frame)
{
  struct gdbarch *gdbarch = get_frame_arch (cur_frame);

  return read_memory_unsigned_integer (get_frame_base (cur_frame), 4,
				       gdbarch_byte_order (gdbarch));
}

/* Calls in the Program */

/* Every argument goes on the stack in whole 4-byte words, the first at
   the lowest address, as if the caller had pushed them from the last to
   the first: a 64-bit value as two words, its low word first, with no
   alignment of 8; a structure copied in place; a `char' or a `short'
   extended to 32 bits.  A function that returns a structure gets the
   address of its place before the arguments.  The function returns to
   the address in lr, which is GDB's breakpoint, with sp where it was at
   the call.  */

static CORE_ADDR
alm_push_dummy_call (struct gdbarch *gdbarch, struct value *function,
		     struct regcache *regcache, CORE_ADDR bp_addr,
		     int nargs, struct value **args, CORE_ADDR sp,
		     function_call_return_method return_method,
		     CORE_ADDR struct_addr)
{
  enum bfd_endian byte_order = gdbarch_byte_order (gdbarch);
  CORE_ADDR addr;
  int size = 0;
  int i;

  if (return_method == return_method_struct)
    size += 4;
  for (i = 0; i < nargs; i++)
    size += align_up (check_typedef (args[i]->type ())->length (), 4);

  sp = align_down (sp - size, 4);
  addr = sp;

  if (return_method == return_method_struct)
    {
      write_memory_unsigned_integer (addr, 4, byte_order, struct_addr);
      addr += 4;
    }

  for (i = 0; i < nargs; i++)
    {
      struct type *type = check_typedef (args[i]->type ());
      int len = type->length ();
      gdb_byte word[4];

      if (len < 4 && is_integral_type (type))
	{
	  LONGEST value = unpack_long (type, args[i]->contents ().data ());

	  store_signed_integer (word, 4, byte_order, value);
	  write_memory (addr, word, 4);
	}
      else if (len > 0)
	{
	  gdb_byte zeros[4] = { 0 };

	  write_memory (addr, args[i]->contents ().data (), len);
	  if (len % 4 != 0)
	    write_memory (addr + len, zeros, 4 - len % 4);
	}
      addr += align_up (len, 4);
    }

  regcache_cooked_write_unsigned (regcache, ALM_LR_REGNUM, bp_addr);
  regcache_cooked_write_unsigned (regcache, ALM_SP_REGNUM, sp);
  return sp;
}

/* The stack is kept in 4-byte words.  */

static CORE_ADDR
alm_frame_align (struct gdbarch *gdbarch, CORE_ADDR sp)
{
  return align_down (sp, 4);
}

/* The Architecture */

static struct gdbarch *
alm_gdbarch_init (struct gdbarch_info info, struct gdbarch_list *arches)
{
  const struct target_desc *tdesc = info.target_desc;

  arches = gdbarch_list_lookup_by_info (arches, &info);
  if (arches != NULL)
    return arches->gdbarch;

  /* The registers of a server that sends no description, and of a
     program with no server, are those of the built-in one.  The
     architecture keeps the description it was given, none in that
     case.  */
  if (!tdesc_has_registers (tdesc))
    tdesc = alm_default_tdesc ();

  tdesc_arch_data_up tdesc_data = tdesc_data_alloc ();
  gdbarch_tdep_up tdep_holder (new alm_gdbarch_tdep);
  alm_gdbarch_tdep *tdep = (alm_gdbarch_tdep *) tdep_holder.get ();
  if (!alm_validate_tdesc (tdesc, tdesc_data.get (), tdep))
    return NULL;

  gdbarch *gdbarch = gdbarch_alloc (&info, std::move (tdep_holder));

  /* The C types of clang for Alm: ILP32, with a 64-bit long long and
     double.  */
  set_gdbarch_short_bit (gdbarch, 16);
  set_gdbarch_int_bit (gdbarch, 32);
  set_gdbarch_long_bit (gdbarch, 32);
  set_gdbarch_long_long_bit (gdbarch, 64);
  set_gdbarch_float_bit (gdbarch, 32);
  set_gdbarch_double_bit (gdbarch, 64);
  set_gdbarch_long_double_bit (gdbarch, 64);
  set_gdbarch_ptr_bit (gdbarch, 32);

  /* The registers, with their names and types from the description.  */
  set_gdbarch_num_regs (gdbarch, ALM_NUM_REGS);
  set_gdbarch_sp_regnum (gdbarch, ALM_SP_REGNUM);
  set_gdbarch_pc_regnum (gdbarch, ALM_IP_REGNUM);
  set_gdbarch_dwarf2_reg_to_regnum (gdbarch, alm_dwarf2_reg_to_regnum);
  tdesc_use_registers (gdbarch, tdesc, std::move (tdesc_data));
  set_gdbarch_register_reggroup_p (gdbarch, alm_register_reggroup_p);

  set_gdbarch_skip_prologue (gdbarch, alm_skip_prologue);
  set_gdbarch_inner_than (gdbarch, core_addr_lessthan);
  set_gdbarch_breakpoint_kind_from_pc (gdbarch, alm_breakpoint::kind_from_pc);
  set_gdbarch_sw_breakpoint_from_kind (gdbarch, alm_breakpoint::bp_from_kind);
  set_gdbarch_return_value_as_value (gdbarch, alm_return_value);
  set_gdbarch_get_return_buf_addr (gdbarch, alm_get_return_buf_addr);
  set_gdbarch_push_dummy_call (gdbarch, alm_push_dummy_call);
  set_gdbarch_frame_align (gdbarch, alm_frame_align);

  /* The unwinders, the first that knows a frame taking it: the call
     frame information of the compilers, the kernels' trap entries by
     their symbols and their code, and the prologue analyser with the
     frame chain for the rest.  */
  dwarf2_frame_set_init_reg (gdbarch, alm_dwarf2_init_reg);
  dwarf2_append_unwinders (gdbarch);
  frame_unwind_append_unwinder (gdbarch, &alm_trap_unwinder);
  frame_unwind_append_unwinder (gdbarch, &alm_frame_unwinder);
  frame_base_append_sniffer (gdbarch, dwarf2_frame_base_sniffer);
  frame_base_set_default (gdbarch, &alm_frame_base);

  return gdbarch;
}

INIT_GDB_FILE (alm_tdep)
{
  gdbarch_register (bfd_arch_alm, alm_gdbarch_init);
}

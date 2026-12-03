;; Machine description of Alm, the instruction set of the Almurut II SoC.
;; Under the GNU General Public License v3 or later, as GCC is; see
;; COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
;;
;; The assembly puts the source first and the destination last: "add r1
;; r0" is r0 += r1, and "cmp a b" sets the flags from b - a.  Arithmetic
;; clobbers the flags, and so does a call; moves, loads and stores leave
;; them alone.  A compare and its branch, or its set, are one insn until
;; the registers are allocated, so that no reload lands between the two.
;; There is no divide: GCC calls the runtime's __divsi3 and its kin.

(include "predicates.md")
(include "constraints.md")

;; alm.h defines the same names with the same numbers.
(define_constants
  [(SP_REGNUM 9)
   (LR_REGNUM 10)
   (FLAGS_REGNUM 12)])

;; The carry of an add and the borrow of a sub, which C holds, and the adc
;; and sbb that take it in.
(define_c_enum "unspec"
  [UNSPEC_CARRY
   UNSPEC_BORROW
   UNSPEC_ADC
   UNSPEC_SBB])

(define_c_enum "unspecv"
  [UNSPECV_BLOCKAGE])

;; The bytes of an insn's output, at most: one instruction is 4, and li of
;; a number beyond 16 bits or of a symbol is li and lih.  GCC counts them
;; to choose the short or the long form of a jump.
(define_attr "length" "" (const_int 4))

;; -------------------------------------------------------------------------
;; Moves
;; -------------------------------------------------------------------------

;; push and pop of the prologue and the epilogue.
(define_insn "*push"
  [(set (mem:SI (pre_dec:SI (reg:SI SP_REGNUM)))
	(match_operand:SI 0 "register_operand" "r"))]
  ""
  "push %0")

(define_insn "*pop"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(mem:SI (post_inc:SI (reg:SI SP_REGNUM))))]
  ""
  "pop %0")

;; A store takes its value from a register, so a number or another memory
;; operand goes into one first.
(define_expand "movsi"
  [(set (match_operand:SI 0 "general_operand" "")
	(match_operand:SI 1 "general_operand" ""))]
  ""
{
  if (MEM_P (operands[0]) && !REG_P (operands[1]) && can_create_pseudo_p ())
    operands[1] = force_reg (SImode, operands[1]);
})

;; li takes any 32-bit number or a symbol; the assembler splits a large
;; one into li and lih.
(define_insn "*movsi"
  [(set (match_operand:SI 0 "nonimmediate_operand" "=r,r,r,m")
	(match_operand:SI 1 "general_operand"       "r,i,m,r"))]
  "register_operand (operands[0], SImode)
   || register_operand (operands[1], SImode)"
  "@
   mov %1 %0
   li %1 %0
   lr %1 %0
   sr %1 %0"
  [(set_attr "length" "4,8,4,4")])

(define_expand "movhi"
  [(set (match_operand:HI 0 "general_operand" "")
	(match_operand:HI 1 "general_operand" ""))]
  ""
{
  if (MEM_P (operands[0]) && !REG_P (operands[1]) && can_create_pseudo_p ())
    operands[1] = force_reg (HImode, operands[1]);
})

(define_insn "*movhi"
  [(set (match_operand:HI 0 "nonimmediate_operand" "=r,r,r,m")
	(match_operand:HI 1 "general_operand"       "r,i,m,r"))]
  "register_operand (operands[0], HImode)
   || register_operand (operands[1], HImode)"
  "@
   mov %1 %0
   li %1 %0
   lrhu %1 %0
   srh %1 %0")

(define_expand "movqi"
  [(set (match_operand:QI 0 "general_operand" "")
	(match_operand:QI 1 "general_operand" ""))]
  ""
{
  if (MEM_P (operands[0]) && !REG_P (operands[1]) && can_create_pseudo_p ())
    operands[1] = force_reg (QImode, operands[1]);
})

(define_insn "*movqi"
  [(set (match_operand:QI 0 "nonimmediate_operand" "=r,r,r,m")
	(match_operand:QI 1 "general_operand"       "r,i,m,r"))]
  "register_operand (operands[0], QImode)
   || register_operand (operands[1], QImode)"
  "@
   mov %1 %0
   li %1 %0
   lrbu %1 %0
   srb %1 %0")

;; lrb and lrh extend the sign of what they load, lrbu and lrhu fill with
;; zeros, and the four leave the flags alone.  In a register, a pair of
;; shifts does the same, or an and, and changes the flags; the immediate of
;; and is extended from 16 bits, so 0xffff takes the shifts.  An extension
;; of memory is therefore an insn of its own, with no clobber.
(define_mode_iterator SHORT [QI HI])
(define_code_iterator any_extend [sign_extend zero_extend])
(define_code_attr extend [(sign_extend "extend") (zero_extend "zero_extend")])
(define_code_attr u [(sign_extend "") (zero_extend "u")])
(define_mode_attr bh [(QI "b") (HI "h")])

(define_expand "<extend><mode>si2"
  [(parallel [(set (match_operand:SI 0 "register_operand")
		   (any_extend:SI
		     (match_operand:SHORT 1 "nonimmediate_operand")))
	      (clobber (reg:CC FLAGS_REGNUM))])]
  ""
{
  if (MEM_P (operands[1]))
    {
      emit_insn (gen_rtx_SET (operands[0],
			      gen_rtx_fmt_e (<CODE>, SImode, operands[1])));
      DONE;
    }
})

(define_insn "*<extend><mode>si2_load"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(any_extend:SI (match_operand:SHORT 1 "memory_operand" "m")))]
  ""
  "lr<bh><u> %1 %0")

(define_insn "*extendqisi2_reg"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(sign_extend:SI (match_operand:QI 1 "register_operand" "0")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "shl 24 %0\;sar 24 %0"
  [(set_attr "length" "8")])

(define_insn "*extendhisi2_reg"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(sign_extend:SI (match_operand:HI 1 "register_operand" "0")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "shl 16 %0\;sar 16 %0"
  [(set_attr "length" "8")])

(define_insn "*zero_extendqisi2_reg"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(zero_extend:SI (match_operand:QI 1 "register_operand" "0")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "and 0xff %0")

(define_insn "*zero_extendhisi2_reg"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(zero_extend:SI (match_operand:HI 1 "register_operand" "0")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "shl 16 %0\;shr 16 %0"
  [(set_attr "length" "8")])

;; -------------------------------------------------------------------------
;; Arithmetic
;; -------------------------------------------------------------------------

(define_insn "addsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(plus:SI (match_operand:SI 1 "register_operand" "%0")
		 (match_operand:SI 2 "alm_arith_operand" "rI")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "add %2 %0")

(define_insn "subsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(minus:SI (match_operand:SI 1 "register_operand" "0")
		  (match_operand:SI 2 "alm_arith_operand" "rI")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "sub %2 %0")

;; There is no neg: the complement plus one.
(define_insn "negsi2"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(neg:SI (match_operand:SI 1 "register_operand" "0")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "not %0\;add 1 %0"
  [(set_attr "length" "8")])

;; mul keeps the low 32 bits of the product and leaves the flags alone.
(define_insn "mulsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(mult:SI (match_operand:SI 1 "register_operand" "%0")
		 (match_operand:SI 2 "alm_arith_operand" "rI")))]
  ""
  "mul %2 %0")

;; A 64-bit value lives in two registers, the low word first.  add and
;; sub of the low words leave their carry or borrow in C, and adc and sbb
;; of the high words take it in.  The carry and the borrow of the same two
;; words differ, 0 and 1 for 1 and 2, so each has an unspec of its own.
;; The pair is one insn until the registers are allocated; the output must
;; not overlap operand 2, whose high word is read after the low word of
;; the output is written.
(define_insn_and_split "adddi3"
  [(set (match_operand:DI 0 "register_operand" "=&r")
	(plus:DI (match_operand:DI 1 "register_operand" "%0")
		 (match_operand:DI 2 "register_operand" "r")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "#"
  "reload_completed"
  [(parallel [(set (match_dup 3) (plus:SI (match_dup 3) (match_dup 4)))
	      (set (reg:CC FLAGS_REGNUM)
		   (unspec:CC [(match_dup 3) (match_dup 4)] UNSPEC_CARRY))])
   (parallel [(set (match_dup 5)
		   (unspec:SI [(match_dup 5) (match_dup 6)
			       (reg:CC FLAGS_REGNUM)] UNSPEC_ADC))
	      (clobber (reg:CC FLAGS_REGNUM))])]
{
  operands[3] = gen_lowpart (SImode, operands[0]);
  operands[4] = gen_lowpart (SImode, operands[2]);
  operands[5] = gen_highpart (SImode, operands[0]);
  operands[6] = gen_highpart (SImode, operands[2]);
})

(define_insn_and_split "subdi3"
  [(set (match_operand:DI 0 "register_operand" "=&r")
	(minus:DI (match_operand:DI 1 "register_operand" "0")
		  (match_operand:DI 2 "register_operand" "r")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "#"
  "reload_completed"
  [(parallel [(set (match_dup 3) (minus:SI (match_dup 3) (match_dup 4)))
	      (set (reg:CC FLAGS_REGNUM)
		   (unspec:CC [(match_dup 3) (match_dup 4)] UNSPEC_BORROW))])
   (parallel [(set (match_dup 5)
		   (unspec:SI [(match_dup 5) (match_dup 6)
			       (reg:CC FLAGS_REGNUM)] UNSPEC_SBB))
	      (clobber (reg:CC FLAGS_REGNUM))])]
{
  operands[3] = gen_lowpart (SImode, operands[0]);
  operands[4] = gen_lowpart (SImode, operands[2]);
  operands[5] = gen_highpart (SImode, operands[0]);
  operands[6] = gen_highpart (SImode, operands[2]);
})

(define_insn "*addsi3_carry"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(plus:SI (match_dup 0)
		 (match_operand:SI 1 "register_operand" "r")))
   (set (reg:CC FLAGS_REGNUM)
	(unspec:CC [(match_dup 0) (match_dup 1)] UNSPEC_CARRY))]
  "reload_completed"
  "add %1 %0")

(define_insn "*subsi3_borrow"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(minus:SI (match_dup 0)
		  (match_operand:SI 1 "register_operand" "r")))
   (set (reg:CC FLAGS_REGNUM)
	(unspec:CC [(match_dup 0) (match_dup 1)] UNSPEC_BORROW))]
  "reload_completed"
  "sub %1 %0")

(define_insn "*adc"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(unspec:SI [(match_dup 0)
		    (match_operand:SI 1 "register_operand" "r")
		    (reg:CC FLAGS_REGNUM)] UNSPEC_ADC))
   (clobber (reg:CC FLAGS_REGNUM))]
  "reload_completed"
  "adc %1 %0")

(define_insn "*sbb"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(unspec:SI [(match_dup 0)
		    (match_operand:SI 1 "register_operand" "r")
		    (reg:CC FLAGS_REGNUM)] UNSPEC_SBB))
   (clobber (reg:CC FLAGS_REGNUM))]
  "reload_completed"
  "sbb %1 %0")

;; -------------------------------------------------------------------------
;; Logic, shifts and counts
;; -------------------------------------------------------------------------

(define_insn "andsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(and:SI (match_operand:SI 1 "register_operand" "%0")
		(match_operand:SI 2 "alm_arith_operand" "rI")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "and %2 %0")

(define_insn "iorsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(ior:SI (match_operand:SI 1 "register_operand" "%0")
		(match_operand:SI 2 "alm_arith_operand" "rI")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "or %2 %0")

(define_insn "xorsi3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(xor:SI (match_operand:SI 1 "register_operand" "%0")
		(match_operand:SI 2 "alm_arith_operand" "rI")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "xor %2 %0")

;; not leaves the flags alone.
(define_insn "one_cmplsi2"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(not:SI (match_operand:SI 1 "register_operand" "0")))]
  ""
  "not %0")

;; A shift counts by the low 5 bits of its count and changes the flags,
;; unless the count is 0.  A count in a register may be anything, so the
;; insn clobbers them; a count of 0 known as a number is a move, which
;; leaves them alone, and the insn takes only the numbers 1 to 31.
(define_code_iterator any_shift [ashift ashiftrt lshiftrt])
(define_code_attr shift [(ashift "ashl") (ashiftrt "ashr") (lshiftrt "lshr")])
(define_code_attr shift_insn [(ashift "shl") (ashiftrt "sar")
			      (lshiftrt "shr")])

(define_expand "<shift>si3"
  [(parallel [(set (match_operand:SI 0 "register_operand")
		   (any_shift:SI (match_operand:SI 1 "register_operand")
				 (match_operand:SI 2 "alm_shift_operand")))
	      (clobber (reg:CC FLAGS_REGNUM))])]
  ""
{
  if (operands[2] == const0_rtx)
    {
      emit_move_insn (operands[0], operands[1]);
      DONE;
    }
})

(define_insn "*<shift>si3"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(any_shift:SI (match_operand:SI 1 "register_operand" "0")
		      (match_operand:SI 2 "alm_shift_count" "rK")))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "<shift_insn> %2 %0")

;; popcnt leaves the flags alone.
(define_insn "popcountsi2"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(popcount:SI (match_operand:SI 1 "register_operand" "r")))]
  ""
  "popcnt %1 %0")

;; -------------------------------------------------------------------------
;; Compares and branches
;; -------------------------------------------------------------------------

;; One insn until reload is over, then the compare and the jump.
(define_insn_and_split "cbranchsi4"
  [(set (pc)
	(if_then_else (match_operator 0 "ordered_comparison_operator"
			[(match_operand:SI 1 "register_operand" "r")
			 (match_operand:SI 2 "alm_arith_operand" "rI")])
		      (label_ref (match_operand 3 "" ""))
		      (pc)))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "#"
  "reload_completed"
  [(set (reg:CC FLAGS_REGNUM)
	(compare:CC (match_dup 1) (match_dup 2)))
   (set (pc)
	(if_then_else (match_op_dup 0
			[(reg:CC FLAGS_REGNUM) (const_int 0)])
		      (label_ref (match_dup 3))
		      (pc)))])

(define_insn "*cmpsi"
  [(set (reg:CC FLAGS_REGNUM)
	(compare:CC (match_operand:SI 0 "register_operand" "r")
		    (match_operand:SI 1 "alm_arith_operand" "rI")))]
  "reload_completed"
  "cmp %1 %0")

;; A jump reaches -32768 to 32767 instructions from itself.  A farther
;; one loads the address of its label into lr and jumps through it, and a
;; conditional one jumps over that on the opposite condition.  lr is free
;; for it: the prologue has saved the return address, the epilogue loads
;; it back, and every call between them changes lr.
;;
;; In the length, (pc) is the start of a jump that goes back and the end
;; of one that goes forward, which is up to 16 bytes past its start, the
;; length of the long form; the limit forward is less by that.
(define_insn "*branch"
  [(set (pc)
	(if_then_else (match_operator 0 "ordered_comparison_operator"
			[(reg:CC FLAGS_REGNUM) (const_int 0)])
		      (label_ref (match_operand 1 "" ""))
		      (pc)))]
  "reload_completed"
{
  if (get_attr_length (insn) == 4)
    return "j%C0 %l1";
  return "j%N0 .Lfar%=\;li %l1 lr\;jmp lr\n.Lfar%=:";
}
  [(set (attr "length")
	(if_then_else (and (ge (minus (match_dup 1) (pc))
			       (const_int -131072))
			   (le (minus (match_dup 1) (pc))
			       (const_int 131052)))
		      (const_int 4)
		      (const_int 16)))])

;; The set of a register to 1 or 0 by a comparison, which set%C makes in
;; the same two steps as the branch.
(define_insn_and_split "cstoresi4"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(match_operator:SI 1 "ordered_comparison_operator"
	  [(match_operand:SI 2 "register_operand" "r")
	   (match_operand:SI 3 "alm_arith_operand" "rI")]))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "#"
  "reload_completed"
  [(set (reg:CC FLAGS_REGNUM)
	(compare:CC (match_dup 2) (match_dup 3)))
   (set (match_dup 0)
	(match_op_dup 1 [(reg:CC FLAGS_REGNUM) (const_int 0)]))])

(define_insn "*setcc"
  [(set (match_operand:SI 0 "register_operand" "=r")
	(match_operator:SI 1 "ordered_comparison_operator"
	  [(reg:CC FLAGS_REGNUM) (const_int 0)]))]
  "reload_completed"
  "set%C1 %0")

;; -------------------------------------------------------------------------
;; Jumps and calls
;; -------------------------------------------------------------------------

;; jmp, or its long form through lr, as for *branch; the long form is 12
;; bytes.
(define_insn "jump"
  [(set (pc) (label_ref (match_operand 0 "" "")))]
  ""
{
  if (get_attr_length (insn) == 4)
    return "jmp %l0";
  return "li %l0 lr\;jmp lr";
}
  [(set (attr "length")
	(if_then_else (and (ge (minus (match_dup 0) (pc))
			       (const_int -131072))
			   (le (minus (match_dup 0) (pc))
			       (const_int 131056)))
		      (const_int 4)
		      (const_int 12)))])

(define_insn "indirect_jump"
  [(set (pc) (match_operand:SI 0 "register_operand" "r"))]
  ""
  "jmp %0")

;; A switch loads the address of its case from a table of absolute
;; addresses, which ASM_OUTPUT_ADDR_VEC_ELT writes, and jumps to it.
(define_insn "tablejump"
  [(set (pc) (match_operand:SI 0 "register_operand" "r"))
   (use (label_ref (match_operand 1 "" "")))]
  ""
  "jmp %0")

;; call keeps the return address in lr.  An address that
;; alm_call_operand does not take goes into a register first.
(define_expand "call"
  [(parallel [(call (match_operand:QI 0 "" "")
		    (match_operand 1 "" ""))
	      (clobber (reg:SI LR_REGNUM))
	      (clobber (reg:CC FLAGS_REGNUM))])]
  ""
{
  rtx addr = XEXP (operands[0], 0);
  if (!alm_call_operand (addr, Pmode))
    operands[0] = replace_equiv_address (operands[0],
					 force_reg (Pmode, addr));
})

(define_insn "*call"
  [(call (mem:QI (match_operand:SI 0 "alm_call_operand" "S,r"))
	 (match_operand 1 "" ""))
   (clobber (reg:SI LR_REGNUM))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "call %0")

(define_expand "call_value"
  [(parallel [(set (match_operand 0 "" "")
		   (call (match_operand:QI 1 "" "")
			 (match_operand 2 "" "")))
	      (clobber (reg:SI LR_REGNUM))
	      (clobber (reg:CC FLAGS_REGNUM))])]
  ""
{
  rtx addr = XEXP (operands[1], 0);
  if (!alm_call_operand (addr, Pmode))
    operands[1] = replace_equiv_address (operands[1],
					 force_reg (Pmode, addr));
})

(define_insn "*call_value"
  [(set (match_operand 0 "register_operand" "=r,r")
	(call (mem:QI (match_operand:SI 1 "alm_call_operand" "S,r"))
	      (match_operand 2 "" "")))
   (clobber (reg:SI LR_REGNUM))
   (clobber (reg:CC FLAGS_REGNUM))]
  ""
  "call %1")

;; -------------------------------------------------------------------------
;; Prologue, epilogue and the rest
;; -------------------------------------------------------------------------

(define_expand "prologue"
  [(const_int 0)]
  ""
{
  alm_expand_prologue ();
  DONE;
})

(define_expand "epilogue"
  [(return)]
  ""
{
  alm_expand_epilogue ();
  DONE;
})

(define_insn "ret"
  [(return)]
  "reload_completed"
  "ret")

(define_insn "nop"
  [(const_int 0)]
  ""
  "nop")

;; Keeps the loads of the saved registers above the move of sp.
(define_insn "blockage"
  [(unspec_volatile [(const_int 0)] UNSPECV_BLOCKAGE)]
  ""
  ""
  [(set_attr "length" "0")])

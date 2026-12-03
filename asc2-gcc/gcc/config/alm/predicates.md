;; Predicates of the Alm port.
;; Under the GNU General Public License v3 or later, as GCC is; see
;; COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

;; The second operand of add, sub, cmp and the logic: a register or a
;; signed 16-bit number, which the instruction extends to 32 bits.
(define_predicate "alm_arith_operand"
  (ior (match_operand 0 "register_operand")
       (and (match_code "const_int")
	    (match_test "IN_RANGE (INTVAL (op), -32768, 32767)"))))

;; The count of a shift in C: a register, whose low 5 bits count, or a
;; number from 0 to 31.  The expanders of the shifts make a count of 0 a
;; move.
(define_predicate "alm_shift_operand"
  (ior (match_operand 0 "register_operand")
       (and (match_code "const_int")
	    (match_test "IN_RANGE (INTVAL (op), 0, 31)"))))

;; The count of shl, shr and sar: a register, or a number from 1 to 31.
(define_predicate "alm_shift_count"
  (ior (match_operand 0 "register_operand")
       (and (match_code "const_int")
	    (match_test "IN_RANGE (INTVAL (op), 1, 31)"))))

;; The target of call: a register, or a symbol, which call reaches
;; relative to itself.  Under -mlong-calls a symbol is not one, so the
;; call expanders load it with li and lih and call the register.
(define_predicate "alm_call_operand"
  (ior (and (match_code "symbol_ref")
	    (match_test "!TARGET_LONG_CALLS"))
       (match_operand 0 "register_operand")))

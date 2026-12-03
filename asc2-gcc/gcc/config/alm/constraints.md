;; Constraints of the Alm port.
;; Under the GNU General Public License v3 or later, as GCC is; see
;; COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

(define_constraint "I"
  "A signed 16-bit number, the immediate of add, sub, cmp and the logic."
  (and (match_code "const_int")
       (match_test "IN_RANGE (ival, -32768, 32767)")))

(define_constraint "K"
  "A shift count from 1 to 31."
  (and (match_code "const_int")
       (match_test "IN_RANGE (ival, 1, 31)")))

;; LRA puts the symbol that a register holds back into an operand whose
;; constraint takes it, whatever the predicate says, so the constraint of
;; a call's target refuses a symbol under -mlong-calls as well.
(define_constraint "S"
  "A symbol that call reaches by name: any symbol but under -mlong-calls."
  (and (match_code "symbol_ref")
       (match_test "!TARGET_LONG_CALLS")))

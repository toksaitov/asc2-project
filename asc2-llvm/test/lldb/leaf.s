# A leaf function with no frame, for the LLDB sessions of session.sh:
# its return address stays in lr and sp does not move, so LLDB finds its
# caller at every instruction by the row of the function's entry.
#
# int leaf(int value) returns 2 * value + 1.

    .section .text
    .globl leaf
    .type leaf, @function
leaf:
    lr 0x0(sp) r0
    add r0 r0
    add 0x1 r0
    ret
    .size leaf, . - leaf

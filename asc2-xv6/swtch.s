# Context switch
#
#   void swtch(struct context **old, struct context *new);
#
# Save the current registers on the stack, creating
# a struct context, and save its address in *old.
# Switch stacks to new and pop previously-saved registers.
#
# A function must give back `r4`-`r7` and `fp` as it found them, and the
# caller keeps the rest by itself, so these five and the return address in
# `lr` are all of the state. The order of the pushes is the layout of
# struct context in proc.h, the last one pushed first.

.global swtch

.section .text
swtch:
    lr 0(sp) r0
    lr 4(sp) r1

    # Save old callee-saved registers
    push lr
    push fp
    push r7
    push r6
    push r5
    push r4

    # Switch stacks
    sr sp 0(r0)
    mov r1 sp

    # Load new callee-saved registers
    pop r4
    pop r5
    pop r6
    pop r7
    pop fp
    pop lr
    ret

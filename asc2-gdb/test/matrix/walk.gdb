# The walk of matrix.sh: GDB steps the clang firmware at -O2 one
# instruction at a time from the entry of outer to its return into main,
# through middle and inner, and prints the stack at every instruction: at
# each entry, in each prologue, body and epilogue. Every frame, its return
# address and its arguments are right at every instruction, the innermost
# frame's included where fp is still the caller's, before `mov sp fp` and
# after `pop fp`: clang's frame base is the CFA less 8, which the call
# frame information gives there.
set pagination off
set confirm off
break *outer
continue
delete
set $back = $lr
while $ip != $back
    stepi
    backtrace
end

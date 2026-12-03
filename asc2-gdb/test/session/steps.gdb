# The walk of session.sh through frames.c: from main to the park, one
# instruction at a time, with a backtrace at each and the registers that
# each frame keeps for its caller. session.sh runs it once with GDB's
# unwinders as they are, and once with the one of the call frame
# information turned off, so that the prologue analyser and the frame
# chain unwind each frame; the two outputs must be equal. At the first
# instruction of inner, GDB's log of the frames names the unwinder of each
# frame, which session.sh takes out of the outputs and checks.

break main
continue
set $steps = 0
while (unsigned int) $pc != (unsigned int) &_park
  if (unsigned int) $pc == (unsigned int) &inner
    set debug frame on
    maint flush register-cache
    backtrace
    set debug frame off
  end
  backtrace
  frame apply all -q printf "r4 %x r5 %x r6 %x r7 %x fp %x sp %x lr %x ip %x\n", $r4, $r5, $r6, $r7, $fp, $sp, $lr, $pc
  stepi
  set $steps = $steps + 1
end
printf "%d steps\n", $steps

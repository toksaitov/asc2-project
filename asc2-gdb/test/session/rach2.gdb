# The session of session.sh on Rach2, built by clang with -g at -O2.
# session.sh has connected GDB to the emulator's server, which holds the
# machine at reset with the kernel's disk. The timer's handler stops at
# an interrupt taken in kernel mode, and the backtrace crosses the frame
# that isr_entry has saved into the interrupted function.

break pit_handler if ($cr4 & 0x20) == 0
continue
backtrace

# The saved words of the trap are the registers of the interrupted frame
frame 1
print/x *params
frame 3
print/x $ip
print/x $sp
print/x $lr
print/x $fp

# The same interrupted frame at each instruction of isr_entry up to its
# call of isr_router, whichever of its registers the entry has saved yet
delete
break *isr_entry if ($cr4 & 0x20) == 0
continue
while (unsigned int) $pc != (unsigned int) &isr_router
  frame apply level 1 -q printf "ip %x sp %x fp %x lr %x flags %x r0 %x r1 %x r2 %x r3 %x r4 %x r5 %x r6 %x r7 %x\n", $pc, $sp, $fp, $lr, $flags, $r0, $r1, $r2, $r3, $r4, $r5, $r6, $r7
  stepi
end
backtrace

# The session of session.sh on traps.c. session.sh has connected GDB to
# the emulator's server, which holds the machine at reset.

# The program in user mode at each instruction of Linux's entry of the
# system call: whichever registers the entry has saved yet, they are the
# program's, and its sp is the user's stack pointer, not the kernel's
break *handle_int
continue
while (unsigned int) $pc != (unsigned int) &do_int
  frame apply level 1 -q printf "ip %x sp %x fp %x lr %x flags %x r0 %x r1 %x r2 %x r3 %x r4 %x r5 %x r6 %x r7 %x\n", $pc, $sp, $fp, $lr, $flags, $r0, $r1, $r2, $r3, $r4, $r5, $r6, $r7
  stepi
end
tbreak do_int
continue
backtrace
print/x *regs
print/x $ksp
frame 2
print/x $sp

# The end of the program: the call returns into the kernel, main returns
# 0, and the start file parks the CPU with 0x600d in r0
continue
print/x $r0

# The session of session.sh on traps.c with a description of the core
# registers alone, as a server without the control registers sends it.
# Until the entry has saved the flags, GDB cannot tell the mode of the
# trap, and so neither the interrupted sp: the user's or the kernel's.
# Before the entry has saved ip, the interrupted frame is not found at
# all, since `cr1' is not there to read.

break *handle_int
continue
while (unsigned int) $pc != (unsigned int) &do_int
  frame apply all -c print/x $sp
  stepi
end
continue
print/x $r0

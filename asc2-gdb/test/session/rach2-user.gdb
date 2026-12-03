# The second session of session.sh on Rach2, on the same build and disk
# as rach2.gdb. The timer's handler stops at an interrupt taken in user
# mode: the interrupted sp is the stack pointer of the program, which
# isr_entry saved, not the kernel's.

break pit_handler if ($cr4 & 0x20) != 0
continue
backtrace
print/x $ksp
frame 3
print/x $ip
print/x $sp

# The session of session.sh on frames.c, run on its builds at -O0 and at
# -O2. session.sh has connected GDB to the emulator's server, which holds
# the machine at reset.

# Every register of the description, at reset
info all-registers

# Three frames with their arguments, a local, the value of a return, a
# global, a structure and an array
break inner
continue
backtrace
next
print sum
finish
print counter
print origin
print squares
up
print p
print n

# Steps through the loop of main, out of it, and into a function
tbreak frames.c:99
continue
next
next
until 101
step

# A narrow result written by `return' fills all of r0
print $r0 = 0x12345600
return (signed char) -1
print/x $r0
next
print narrowed

# A structure returned through the place that main passes, which
# `finish' reads there
tbreak mirror
continue
finish

# A C function with the name of a trap entry of Linux, at its first
# instruction: its call frame information finds main, not the trap
# unwinder. The argument is not in its place yet.
set print frame-arguments presence
tbreak *handle_irq
continue
backtrace
set print frame-arguments scalars

# Three pushes into keep_registers, which never sets fp: the return
# address lies above the pushed fp and r7
tbreak *keep_registers+12
continue
backtrace
frame 1
print/x $sp
print/x $fp

# Frames of GCC without their call frame information: each one's r4-r7,
# which gcc_frame and seed_registers pushed after `mov sp fp'
tbreak weigh
continue
maint frame-unwinder disable -name dwarf2
frame apply all -q printf "r4 %x r5 %x r6 %x r7 %x\n", $r4, $r5, $r6, $r7
maint frame-unwinder enable -name dwarf2

# Calls of functions in the program: three arguments, a structure that
# comes back through the hidden argument, and a 64-bit result in r0 and r1
call weigh(1, 2, 3)
call mirror(origin)
print/x widen(0x1234, 0x5678)

# The end of the program: main returns 0, and the start file parks the
# CPU with 0x600d in r0
continue
print/x $r0

# The session of session.sh on longjmp.c, run on its builds at -O0 and at
# -O2. session.sh has connected GDB to the emulator's server, which holds
# the machine at reset.

# From the body of jump, one instruction at a time, silently, until fp is
# no longer that of jump: the instruction before the stop is the load of
# the fp of land from the buffer. The call frame information then reaches
# the CFA of jump from the copy of its own fp, and the backtrace goes on
# through relay and land to main. The frame base of the debug information
# is reached from the CFA, so buf, which -O0 keeps in the frame of jump,
# still has the value it had before the load.
break jump
continue
set $buf = buf
set $own = $fp
set $steps = 0
set logging file /dev/null
set logging redirect on
set logging enabled on
while $fp == $own && $steps < 100
  stepi
  set $steps = $steps + 1
end
set logging enabled off
x/2i $pc - 4
backtrace
print buf == $buf

# The longjmp has loaded sp: the frame of jump lies below it, and lr, fp
# and the registers it saved have no value, so the backtrace ends at jump.
# The frame base of the debug information leaves the jump out, so GDB
# finds no frame base for buf there.
stepi 2
x/2i $pc - 4
backtrace

# The setjmp returns the second time, and main returns 0: the start file
# parks the CPU with 0x600d in r0
continue
print/x $r0

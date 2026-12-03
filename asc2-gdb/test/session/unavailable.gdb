# The session of session.sh on unavailable.c, through unavailable.py,
# which reports r1 unavailable. session.sh has connected GDB to the
# emulator's server, which holds the machine at reset.

# A 64-bit result whose high word is in r1: `finish' reads r0 and must
# show the whole value as unavailable, not with a high word of 0
break widen
continue
finish
print/x $r0
print $r1

# The program itself sees the whole result: main returns 0, and the start
# file parks the CPU with 0x600d in r0
continue
print/x $r0

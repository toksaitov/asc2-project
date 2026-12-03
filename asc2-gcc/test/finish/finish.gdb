# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# The session of run.sh with GDB, which run.sh has connected to the
# emulator's server, held at reset.

# The result of each function, which `finish' prints
break flip
continue
finish
break dflip
continue
finish

# The end of the program, with 0x600d in r0 when main has returned 0
continue
print/x $r0

#!/bin/sh
#
# lines.sh: prints the lines of a kgdb session that `run.expect` holds, from
# what GDB printed: those that the scripts print with `= `, the refusals, a
# `= bt` line with the function of each frame of the backtrace, and a `= in`
# line with the function that `info symbol` names.
#
# Usage: sh test/kgdb/lines.sh GDB_OUTPUT
#
# `run.sh` adds the statuses of the test programs from the console, which on
# the board come from the shell instead (board.md).

sed -n -e '/^= /p' -e '/Cannot insert breakpoint/p' \
	-e '/Remote failure reply/p' \
	-e 's/^#[0-9][0-9]*  *\(0x[0-9a-f]* in \)\{0,1\}\([A-Za-z_][A-Za-z_0-9.]*\) .*/= bt \2/p' \
	-e 's/^#[0-9][0-9]*  *<signal handler called>/= bt trap frame/p' \
	-e 's/^\([A-Za-z_][A-Za-z_0-9]*\) + [0-9]* in section .*/= in \1/p' \
	"$1"

#!/bin/sh
# The first program of the kgdb test: the programs that run.sh debugs and
# checks, then BusyBox's init, which runs rcS and the shell.
mount -t proc proc /proc
/kgdb/open
/kgdb/int3
echo "int3: $?"
/kgdb/invalid
echo "invalid: $?"
exec /init

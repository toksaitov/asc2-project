#!/bin/sh
#
# run.sh: the proof of kgdb on Alm.
#
# Usage: sh test/kgdb/run.sh
#
# Builds the Clang kernel with `build.sh` and boots it in `asc_gdb_8m`
# running, with no debugger on the emulator's own server. `proxy.py` puts
# `alm-elf-gdb vmlinux` on the console port once kgdb waits, and GDB runs
# the scripts of this folder in the order of their names, each in a file of
# its own, since a refused command ends the file it is in. The lines that
# GDB prints with `= `, the backtrace, the refusals and the statuses that
# `init.sh` prints after the detach must equal `run.expect`. No line of the
# console may say `failed`, as a mount of the start does when it is refused.

set -e

HERE=$(cd "$(dirname "$0")" && pwd)
LINUX_DIR=$(cd "$HERE/../.." && pwd)
PROJECT=$(cd "$LINUX_DIR/.." && pwd)
OUT=$HERE/build/clang
GDB=$PROJECT/asc2-gdb/build/bin/alm-elf-gdb
EMULATOR=$PROJECT/asc2-tools/gdbstub/asc_gdb_8m
MAX_RETIRED=400000000000
SECONDS_MAX=1200
BAD='Bad page|BUG:|kernel BUG|Oops|Unable to handle|Kernel panic|Critical breakpoint'

# Scratch goes under build/tmp of this folder
TMP_ROOT=$HERE/build/tmp
mkdir -p "$TMP_ROOT"
tmp=$(mktemp -d "$TMP_ROOT/kgdb.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

if ! sh "$HERE/build.sh" CC=clang > "$tmp/build.log" 2>&1; then
	tail -n 20 "$tmp/build.log"
	echo "FAILED: kgdb (the build)"
	exit 1
fi
make -s -C "$PROJECT/asc2-tools/gdbstub" asc_gdb_8m

set -- -x "@CONNECT@$tmp/connect.gdb"
for script in "$HERE"/[0-9]-*.gdb; do
	set -- "$@" -x "$script"
done

status=0
python3 "$HERE/proxy.py" "$tmp/console.log" $SECONDS_MAX \
	"$GDB" -nx -batch "$OUT/vmlinux" "$@" -- \
	"$EMULATOR" -r -c 0 -n $MAX_RETIRED -d "$OUT/disk.img" \
	"$LINUX_DIR/boot/build/loader.bin" > "$tmp/gdb.out" 2>&1 || status=$?

sh "$HERE/lines.sh" "$tmp/gdb.out" > "$tmp/run.lines"
tr -d '\r' < "$tmp/console.log" | grep -E '^(open|int3|invalid): ' \
	>> "$tmp/run.lines" || true

if [ "$status" -ne 0 ]; then
	tail -n 20 "$tmp/gdb.out"
	echo "FAILED: kgdb (status $status)"
	exit 1
fi
if grep -E -q "$BAD" "$tmp/console.log"; then
	grep -E "$BAD" "$tmp/console.log" | head -n 5
	echo "FAILED: kgdb (the kernel has reported a fault of its own)"
	exit 1
fi
if tr -d '\r' < "$tmp/console.log" | grep -q 'failed'; then
	tr -d '\r' < "$tmp/console.log" | grep 'failed' | head -n 5
	echo "FAILED: kgdb (a line of the console says 'failed')"
	exit 1
fi
if ! diff -u "$HERE/run.expect" "$tmp/run.lines"; then
	echo "FAILED: kgdb (the lines differ from run.expect)"
	exit 1
fi
echo "PASSED: kgdb ($(wc -l < "$tmp/run.lines") lines, the prompt after the detach)"

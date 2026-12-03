#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks that GDB and LLDB find a complex result where GCC and clang put
# it: in the place whose address the caller passes as a hidden first
# argument, as for a structure. `finish.c` returns a `_Complex float` and a
# `_Complex double`. GCC and clang each build it with -g at -O0 and at -O2,
# and each image runs under asc_gdb, the emulator's debug server, once with
# alm-elf-gdb and `finish.gdb` and once with lldb and `finish.lldb`. The
# lines in which `finish` prints the two results, and r0 at the end of the
# program, must be those that the script expects, and the debugger must
# exit with 0.
#
#     sh test/finish/run.sh
#
# The script needs `make` in this directory, `make` and `make lldb` in
# `../asc2-llvm`, `make` in `../asc2-gdb`, and `make` in
# `../asc2-assembler` and `../asc2-tools`.

cd "$(dirname "$0")/../.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
CLANG="$LLVM/build/bin/clang --target=alm -ffreestanding"
LLD=$LLVM/build/bin/ld.lld
RT=$LLVM/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
GDB=../asc2-gdb/build/bin/alm-elf-gdb
LLDB=$LLVM/build-lldb/bin/lldb
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
ASC_GDB=../asc2-tools/gdbstub/asc_gdb
SRC=test/finish
# The server's bound on retired instructions, far more than the program
# takes
BOUND=1000000
# The bounds in seconds of the wait for the server's port and of a session
LISTEN_TIMEOUT=30
SESSION_TIMEOUT=120

for tool in $GCC $LLD $GDB $LLDB $ASA $ELF2FW $ASC_GDB; do
    if [ ! -x $tool ]; then
        echo "FAILED: finish ($tool is not built)"
        exit 1
    fi
done

# The scratch of this run, a directory of its own under build/tmp, which
# the script removes on every exit with the server it has left. A signal
# while mktemp runs is held until the shell has the path to remove.
mkdir -p build/tmp || exit 1
TMP=
held=
server=
trap '[ -z "$server" ] || kill $server 2> /dev/null
      [ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/finish.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1
failed=0

# The lines that each debugger must print
cat > $TMP/gdb.expect << 'EOF'
Value returned is $1 = -2.5 + 1.5i
Value returned is $2 = -4.75 + 3.25i
$3 = 0x600d
EOF
cat > $TMP/lldb.expect << 'EOF'
Return value: (_Complex float) $0 = -2.5 + 1.5i
Return value: (_Complex double) $1 = -4.75 + 3.25i
  r0 = 0x0000600d
EOF

$ASA -c ../asc2-tests/c/start.s $TMP/start.o > /dev/null || exit 1

# build NAME CC LEVEL: compiles finish.c with CC at LEVEL and links it
# with the runtime library of that compiler into NAME.elf and NAME.bin
build()
{
    if [ $2 = gcc ]; then
        $GCC $3 -g -c -o $TMP/$1.o $SRC/finish.c || return 1
        rt=$($GCC -print-libgcc-file-name)
    else
        $CLANG $3 -g -c -o $TMP/$1.o $SRC/finish.c || return 1
        rt=$RT
    fi
    $LLD -T $LLVM/test/link/firmware.ld -o $TMP/$1.elf $TMP/start.o \
        $TMP/$1.o $rt &&
    $ELF2FW $TMP/$1.elf $TMP/$1.bin > /dev/null
}

# gdb NAME: the session of GDB on NAME.bin, through a pipe to the server,
# into NAME.gdb
gdb()
{
    timeout $SESSION_TIMEOUT $GDB -nx -batch -ex "file $TMP/$1.elf" \
        -ex "target remote | $ASC_GDB -n $BOUND -o $TMP/$1.console $TMP/$1.bin" \
        -x $SRC/finish.gdb > $TMP/$1.gdb 2>&1
}

# lldb NAME: the session of LLDB on NAME.bin into NAME.lldb. The server
# takes a free TCP port and names it on its first line of stderr,
# "Waiting for a debugger on port N", which the script reads from a FIFO
# within LISTEN_TIMEOUT seconds. The session ends with `process kill`,
# which ends the server.
lldb()
{
    rm -f $TMP/server
    mkfifo $TMP/server || return 1
    $ASC_GDB -g 0 -n $BOUND -o $TMP/$1.console $TMP/$1.bin 2> $TMP/server &
    server=$!
    exec 3< $TMP/server
    line=$(timeout $LISTEN_TIMEOUT sh -c 'IFS= read -r line && echo "$line"' <&3)
    cat <&3 > $TMP/$1.server &
    exec 3<&-
    case "$line" in
    "Waiting for a debugger on port "*)
        timeout $SESSION_TIMEOUT $LLDB -b -o "target create $TMP/$1.elf" \
            -o "gdb-remote 127.0.0.1:${line##* }" -s $SRC/finish.lldb \
            > $TMP/$1.lldb 2>&1
        status=$?
        ;;
    *)
        echo "no port: '$line'" > $TMP/$1.lldb
        status=1
        ;;
    esac
    kill $server 2> /dev/null
    wait $server
    server=
    return $status
}

# check NAME DEBUGGER PATTERN: runs the session of DEBUGGER on NAME and
# compares the lines of its output that PATTERN finds with DEBUGGER.expect
check()
{
    if ! $2 $1; then
        tail -n 20 $TMP/$1.$2
        echo "FAILED: finish/$1 with $2 (the session)"
        failed=1
    elif grep -e "$3" $TMP/$1.$2 > $TMP/$1.$2.lines &&
            cmp -s $TMP/$2.expect $TMP/$1.$2.lines; then
        echo "passed: finish/$1 with $2"
    else
        diff $TMP/$2.expect $TMP/$1.$2.lines
        echo "FAILED: finish/$1 with $2 (the results differ)"
        failed=1
    fi
}

for cc in gcc clang; do
    for level in -O0 -O2; do
        name=$cc$level
        if ! build $name $cc $level; then
            echo "FAILED: finish/$name (the build)"
            failed=1
            continue
        fi
        check $name gdb '^Value returned is \|^\$[0-9]* = 0x'
        check $name lldb '^Return value: \|^ *r0 = '
    done
done
exit $failed

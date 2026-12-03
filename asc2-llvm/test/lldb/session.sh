#!/bin/sh
#
# session.sh: the proof of LLDB on Alm, sessions with the emulator's debug
# server.
#
# Usage: test/lldb/session.sh, in asc2-llvm after `make` and `make lldb`
#
# 1. frames.c is compiled by clang at -O0 and at -O2 with -g, chain.c at the
#    same level without it, so `relay` has no call frame information, and
#    leaf.s is assembled. They are linked with the start file of the C suite
#    into a firmware image. gcc.s, whose functions build their frames as GCC
#    does and have no call frame information, is assembled and linked with
#    leaf.s and the start file into a second image.
# 2. For each level, asc_gdb of asc2-tools/gdbstub serves the image on a free
#    TCP port, stopped at the reset; the script reads the port from the line
#    that asc_gdb writes when it listens. build-lldb/bin/lldb runs
#    session.lldb against it: `target create`, `gdb-remote` and a setting
#    that lets the script go on after a command that fails on its command
#    line, then the script with `-b -s`. The script reads every register, sets
#    breakpoints by name and by file and line, prints the stack, the
#    variables and expressions, steps through prologues and epilogues,
#    finishes and disassembles, and runs the program to its end.
# 3. At -O2, a third session runs refuse.lldb through refuse.py, a proxy that
#    refuses the read of r1, so that LLDB cannot read the high word of a
#    result. A fourth runs gcc.lldb on the image of gcc.s: the plan that the
#    assembly profiler makes of a frame of GCC, and r4-r7 of each frame in
#    backtraces from a callee and through the epilogue, where the caller's
#    values come from the slots that the frame of GCC pushed them to.
# 4. The output of each session, with the server's port written as PORT, the
#    scratch folder as TMP and the folder of this clone as ".", must equal
#    frames-O0.expect, frames-O2.expect, refuse.expect or gcc.expect, and
#    lldb must exit with 0.
#
# The files it makes are in a folder of its own under build/tmp, removed on
# exit. It prints a line for each check, the whole difference of an output
# that differs, and exits with 1 when one has failed.

LLVM=build/bin
LLDB=build-lldb/bin/lldb
HERE=test/lldb
CSUITE=../asc2-tests
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
GDBSTUB=../asc2-tools/gdbstub
ASC_GDB=$GDBSTUB/asc_gdb
# The bound of the server on retired instructions: the program retires
# about 250 to its park
MAX_RETIRED=1000000
# The bounds in seconds of the wait for a port and of a session; a session
# takes about two seconds
LISTEN_TIMEOUT=30
SESSION_TIMEOUT=300
LEVELS="-O0 -O2"

cd "$(dirname "$0")/../.." || exit 1

for tool in $LLVM/clang $LLVM/ld.lld $LLDB; do
    if [ ! -x $tool ]; then
        echo "FAILED: $tool is not built; run make and make lldb first"
        exit 1
    fi
done

for dir in ../asc2-assembler ../asc2-tools/elf2fw $GDBSTUB; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

mkdir -p "$PWD/build/tmp" || exit 1
# A signal while mktemp runs is held until the shell has the path to
# remove; mktemp itself ignores it.
TMP=
held=
server=
proxy=
trap '[ -z "$server" ] || kill $server 2> /dev/null
      [ -z "$proxy" ] || kill $proxy 2> /dev/null
      [ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/lldb.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1
# The same folder relative to this clone, as lldb's command lines name it
OUT=${TMP#"$PWD"/}
failed=0

# 1. The programs

if ! $ASA -c $CSUITE/c/start.s $OUT/start.o > $OUT/start.log 2>&1 ||
    ! $LLVM/clang --target=alm -c $HERE/leaf.s -o $OUT/leaf.o \
        >> $OUT/start.log 2>&1; then
    cat $OUT/start.log
    echo "FAILED: the start file or leaf.s"
    exit 1
fi
if ! { $LLVM/clang --target=alm -c $HERE/gcc.s -o $OUT/gcc.o &&
    $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/gcc.elf \
        $OUT/start.o $OUT/gcc.o $OUT/leaf.o &&
    $ELF2FW $OUT/gcc.elf $OUT/gcc.bin; } > $OUT/gcc.log 2>&1; then
    cat $OUT/gcc.log
    echo "FAILED: gcc.s (the build)"
    exit 1
fi

# build LEVEL: compile, link and convert the program at one level
build() {
    $LLVM/clang --target=alm $1 -g -ffreestanding \
            -c $HERE/frames.c -o $OUT/frames$1.o &&
        $LLVM/clang --target=alm $1 -ffreestanding \
            -c $HERE/chain.c -o $OUT/chain$1.o &&
        $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/frames$1.elf \
            $OUT/start.o $OUT/frames$1.o $OUT/chain$1.o $OUT/leaf.o &&
        $ELF2FW $OUT/frames$1.elf $OUT/frames$1.bin > /dev/null
}

# 2., 3. and 4. The sessions

# listen FIFO WORDS: read the first line that a program writes into FIFO,
# within LISTEN_TIMEOUT seconds, keep the rest in FIFO.log, and set port to
# the line's last word when the line begins with WORDS
listen() {
    exec 3< "$1"
    line=$(timeout $LISTEN_TIMEOUT sh -c 'IFS= read -r line && echo "$line"' <&3)
    cat <&3 > "$1.log" &
    exec 3<&-
    port=${line##* }
    case "$line" in
    "$2 "*) return 0 ;;
    esac
    echo "no port: '$line'"
    return 1
}

# stop: end the server and the proxy that the session has left
stop() {
    [ -z "$proxy" ] || kill $proxy 2> /dev/null
    [ -z "$server" ] || kill $server 2> /dev/null
    [ -z "$proxy" ] || wait $proxy
    [ -z "$server" ] || wait $server
    proxy=
    server=
}

# session NAME PROGRAM SCRIPT [proxy]: run SCRIPT on PROGRAM.elf and its
# image, through refuse.py when the fourth argument is given, into NAME.out
session() {
    # asc_gdb takes a free port and names it on stderr: "Waiting for a
    # debugger on port N". The bound of -n ends a run that would not stop.
    rm -f "$TMP/server" "$TMP/proxy"
    mkfifo "$TMP/server" "$TMP/proxy" || return 1
    $ASC_GDB -g 0 -n $MAX_RETIRED $OUT/$2.bin \
        > $OUT/$1.console 2> "$TMP/server" &
    server=$!
    if ! listen "$TMP/server" "Waiting for a debugger on port"; then
        stop
        return 1
    fi
    if [ -n "$4" ]; then
        timeout $SESSION_TIMEOUT python3 -I $HERE/refuse.py $port \
            > "$TMP/proxy" 2> $OUT/$1.proxy &
        proxy=$!
        if ! listen "$TMP/proxy" "Listening on port"; then
            stop
            return 1
        fi
    fi
    timeout $SESSION_TIMEOUT $LLDB -b -o "target create $OUT/$2.elf" \
        -o "gdb-remote 127.0.0.1:$port" \
        -o "settings set interpreter.stop-command-source-on-error false" \
        -s $HERE/$3 \
        > $OUT/$1.raw 2>&1
    status=$?
    # The session ends with `process kill`, which ends the server and so
    # the proxy, whose own status is kept; what lldb has left is stopped.
    proxy_status=0
    if [ -n "$proxy" ]; then
        wait $proxy
        proxy_status=$?
        proxy=
    fi
    stop
    sed -e "s|$TMP|TMP|g" -e "s|$OUT|TMP|g" -e "s|$PWD|.|g" \
        -e "s|127\.0\.0\.1:$port|127.0.0.1:PORT|g" \
        $OUT/$1.raw > $OUT/$1.out
    if [ $status -ne 0 ]; then
        cat $OUT/$1.raw
        echo "lldb exited with $status"
        return 1
    fi
    if [ -n "$4" ] && [ $proxy_status -ne 0 ]; then
        cat $OUT/$1.proxy
        echo "refuse.py exited with $proxy_status"
        return 1
    fi
}

# check NAME PROGRAM SCRIPT [proxy]: run the session and compare its output
# with NAME.expect
check() {
    if ! session "$@"; then
        echo "FAILED: the session $1 (the server, the proxy or lldb)"
        failed=1
    elif cmp -s $HERE/$1.expect $OUT/$1.out; then
        echo "passed: the session $1"
    else
        diff $HERE/$1.expect $OUT/$1.out
        echo "FAILED: the session $1 differs from $HERE/$1.expect"
        failed=1
    fi
}

for level in $LEVELS; do
    if ! build $level > $OUT/frames$level.log 2>&1; then
        cat $OUT/frames$level.log
        echo "FAILED: frames at $level (the build)"
        failed=1
        continue
    fi
    check frames$level frames$level session.lldb
    if [ $level = -O2 ]; then
        check refuse frames$level refuse.lldb proxy
    fi
done
check gcc gcc gcc.lldb

if [ $failed -ne 0 ]; then
    exit 1
fi
echo "lldb: the sessions at -O0 and -O2, through refuse.py and on the frames of GCC passed"

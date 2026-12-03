#!/bin/sh
# os.sh: runs the operating systems of the suites of ../../asc2-tests in
# `qemu-system-alm`, with their images, disks and expected outputs, and
# times each boot and session in QEMU and in `asc_reftrace`:
#
#   sh os.sh [SUITE...]
#
# SUITE is rach2, xv6, linux, linux-mmu or nn; all five when none is given.
# `make os` builds what they need first.
#
# Each run goes first in lockstep mode, where the clock follows the retired
# instructions as the reference's does, and passes on the checks of its
# suite: the status, the console against the `.expect` file, the screen
# against the `.frame` file, and the files of the disk that it leaves. The
# showcase of Rach2 prints speeds by that clock, and its lines are compared
# with the others. QEMU keeps no film of the screen for the check of
# `has_frame.py` in kernel/screen, so a second run of that session stops
# where scenes prints its count of frames, and the screen must then show the
# picture of ../../asc2-demos/scenes.frame. The bus requests of nn/run.sh
# are not counted: QEMU has no bus.
#
# Then each boot and session runs twice more, from the same disk, with the
# same input, to the same stop text: in `asc_reftrace` built with -O2, and in
# QEMU's normal mode with tracing off, where the clock keeps the board's
# time. Each must reach the text with status 0, and the console of each must
# end with it; what it prints on the way is not compared, since the speeds
# and the waits for the disk differ. The presses of the button of
# kernel/screen and kernel/showcase come at counts of retired instructions,
# and in normal mode a hold of seconds by the reference's clock would last
# some milliseconds of the board's, too short to end a program. So the
# reference keeps its events, and in QEMU button.py presses the button
# through QMP from the line with which each program announces itself, the
# presses as far apart as the events put them. The table gives the two
# times and their ratio, the reference's over QEMU's: above 1, QEMU is the
# faster.
#
# The scratch is a directory of ../build/tmp, removed on every exit; the
# disk of linux-mmu is made there by the make of ../../asc2-tests/linux-mmu.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

cd "$(dirname "$0")"

tests=../../asc2-tests
qemu=../build/obj/qemu-system-alm
reftrace_8m=../../asc2-tools/reftrace/asc_reftrace_8m
krffs=../../asc2-tools/krffs/asc_krffs
rach2=../../asc2-rach2/build
xv6=../../asc2-xv6
demos=../../asc2-demos
loader=../../asc2-linux/boot/build/loader.bin
nn=$tests/build/nn

# The longest that a run of QEMU may take, in seconds. A run in lockstep
# ends at the bound of its suite well before; one in normal mode has no
# bound in instructions, since it retires more of them than the reference,
# as many as its waits take.
limit=1800

suites=${*:-rach2 xv6 linux linux-mmu nn}
for suite in $suites; do
    case $suite in
    rach2|xv6|linux|linux-mmu|nn) ;;
    *) echo "Usage: os.sh [rach2|xv6|linux|linux-mmu|nn]..." >&2; exit 2 ;;
    esac
done

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/os.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "os.sh: $*" >&2
    exit 1
}

passed()
{
    echo "os.sh: $1: passed${2:+ ($2)}"
}

# same RUN EXPECTED ACTUAL WHAT: fails RUN, saying WHAT, unless the two files
# are equal
same()
{
    if ! cmp -s "$2" "$3"; then
        diff "$2" "$3" | head -n 20 >&2
        fail "$1: FAILED: $4"
    fi
}

# lockstep NAME RAM OPTIONS IMAGE DISK: runs QEMU in lockstep mode on the
# firmware IMAGE with the machine's OPTIONS, from a copy of DISK unless it is
# "-". The console is in $tmp/NAME.out, the end row in .end, the messages in
# .log and the disk that the run leaves in .img; the status is in $status.
lockstep()
{
    drive=
    if [ "$5" != - ]; then
        cp "$5" "$tmp/$1.img"
        drive=file=$tmp/$1.img,format=raw
    fi
    status=0
    timeout $limit "$qemu" -M "asc2,lockstep=on,end-file=$tmp/$1.end$3" -m "$2" \
        -display none -monitor none -serial "file:$tmp/$1.out" ${drive:+-drive "$drive"} \
        -bios "$4" < /dev/null > /dev/null 2> "$tmp/$1.log" || status=$?
}

# retired NAME: the instructions of the lockstep run NAME, one more than the
# order of its end row
retired()
{
    echo $(($(cut -d , -f 1 "$tmp/$1.end") + 1))
}

# expect_status RUN NAME STATUS...: fails RUN unless the lockstep run NAME
# ended with one of the STATUS
expect_status()
{
    run=$1 log=$2
    shift 2
    for code in "$@"; do
        [ "$status" -ne "$code" ] || return 0
    done
    cat "$tmp/$log.log" >&2
    tail -n 5 "$tmp/$log.out" >&2
    fail "$run: FAILED: status $status, expected $*"
}

# stopwatch FILE COMMAND...: runs COMMAND with no input and its output in
# FILE, prints its time in seconds and exits with its status
stopwatch()
{
    python3 -I -c '
import subprocess, sys, time
with open(sys.argv[1], "w") as out:
    start = time.monotonic()
    status = subprocess.call(sys.argv[2:], stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
    print("%.3f" % (time.monotonic() - start))
sys.exit(status)' "$@"
}

# time_reference: runs $firmware from $start, typing $typed and pressing the
# button as $events says, to the text $text in $runner, with its time in
# $reference, its count of instructions in $count and its console in
# $tmp/timed.ref.out, and leaves the options of QEMU's machine for the same
# run, with no events, in $machine
time_reference()
{
    set -- -q -c -n "$bound"
    machine=,max-retired=0
    if [ "$dirty" = on ]; then
        set -- "$@" -r
        machine=$machine,dirty-ram=on
    fi
    if [ "$text" != - ]; then
        set -- "$@" -u "$text"
        machine=$machine,until=$text
    fi
    if [ "$typed" != - ]; then
        set -- "$@" -i "$typed"
        machine=$machine,input=$typed
    fi
    if [ -n "$prompt" ]; then
        set -- "$@" -p "$prompt"
        machine=$machine,prompt=$prompt
    fi
    [ "$start" = - ] || set -- "$@" -d "$start"
    [ "$events" = - ] || set -- "$@" -e "$events"
    if ! reference=$(stopwatch "$tmp/timed.ref" "$runner" "$@" -o "$tmp/timed.ref.out" "$firmware"); then
        tail -n 5 "$tmp/timed.ref" >&2
        fail "$row: FAILED: asc_reftrace did not reach '$text' with status 0"
    fi
    count=$(sed -n 's/^retired //p' "$tmp/timed.ref")
}

# timed RUN STOP IMAGE DISK INPUT [EVENTS TEXT...]: runs IMAGE from DISK,
# typing INPUT, to the text STOP, first in $runner, then in QEMU's normal mode
# with $ram of RAM, and adds a row to the table. A DISK or INPUT of "-" is
# none, and a STOP of "-" is the park. The reference presses the button at
# the counts of EVENTS; QEMU's run goes through button.py, which presses each
# group of them from the line that begins with its TEXT. The console of each
# run must end with STOP. $dirty, $prompt and $bound are those of the suite.
timed()
{
    row=$1 text=$2 firmware=$3 start=$4 typed=$5 events=${6:--}
    shift 5
    [ $# -eq 0 ] || shift
    time_reference

    drive=
    if [ "$start" != - ]; then
        cp "$start" "$tmp/timed.img"
        drive=file=$tmp/timed.img,format=raw
    fi
    serial=file:$tmp/timed.qemu.out qmp=
    if [ "$events" != - ]; then
        serial=stdio qmp=unix:$tmp/timed.qmp,server=on,wait=off
        set -- python3 -I button.py "$events" "$tmp/timed.qmp" "$tmp/timed.qemu.out" "$@" --
    fi
    if ! normal=$(stopwatch "$tmp/timed.qemu" "$@" timeout $limit "$qemu" -M "asc2$machine" -m "$ram" \
            -display none -monitor none -serial "$serial" ${qmp:+-qmp "$qmp"} ${drive:+-drive "$drive"} \
            -bios "$firmware"); then
        tail -n 5 "$tmp/timed.qemu" "$tmp/timed.qemu.out" >&2
        fail "$row: FAILED: QEMU in normal mode did not reach '$text' with status 0"
    fi
    shown="'$text'"
    if [ "$text" = - ]; then
        shown="the park"
    else
        printf '%s' "$text" > "$tmp/timed.stop"
        tail -c ${#text} "$tmp/timed.ref.out" | cmp -s - "$tmp/timed.stop" ||
            fail "$row: FAILED: the console of asc_reftrace does not end with '$text'"
        tail -c ${#text} "$tmp/timed.qemu.out" | cmp -s - "$tmp/timed.stop" ||
            fail "$row: FAILED: the console of QEMU does not end with '$text'"
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$row" "$shown" "$count" "$reference" "$normal" >> "$tmp/table"
}

# Rach2: the sessions of kernel-suite

# rach2_session NAME DISK STATUS [OPTIONS]: boots Rach2 from a copy of DISK
# with the machine's OPTIONS, types kernel/NAME.in and checks that the run
# ends with STATUS
rach2_session()
{
    lockstep "rach2.$1" 192K ",dirty-ram=on,max-retired=100000000,input=$tests/kernel/$1.in${4:-}" \
        "$rach2/rach2.bin" "$2"
    expect_status "rach2/$1" "rach2.$1" "$3"
}

# rach2_check NAME: the file system of the disk that the run NAME leaves must
# be whole
rach2_check()
{
    if ! "$krffs" check "$tmp/rach2.$1.img" > "$tmp/rach2.$1.check" 2>&1; then
        tail -n 5 "$tmp/rach2.$1.check" >&2
        fail "rach2/$1: FAILED: the file system of the disk is broken"
    fi
}

# rach2_scenes: the session of kernel/screen once more, to where scenes
# prints its count of frames, after it shows its last picture and before it
# gives the screen back to the console. The screen must show the picture of
# the bare machine, ../../asc2-demos/scenes.frame, with its count.
rach2_scenes()
{
    frames=$(sed -n '1s/^frames //p' "$demos/scenes.frame")
    [ -n "$frames" ] || fail "rach2/screen: FAILED: no count of frames in $demos/scenes.frame"
    options=",dirty-ram=on,max-retired=100000000,input=$tests/kernel/screen.in"
    options="$options,until=frames: $frames,screen-file=$tmp/rach2.scenes.frame"
    lockstep rach2.scenes 192K "$options" "$rach2/rach2.bin" "$rach2/tests/disk.img"
    expect_status rach2/screen rach2.scenes 0
    same rach2/screen "$demos/scenes.frame" "$tmp/rach2.scenes.frame" \
        "the scenes have drawn other pixels than on the bare machine"
}

suite_rach2()
{
    rach2_session shell "$rach2/tests/disk.img" 0
    rach2_check shell
    same rach2/shell "$tests/kernel/shell.expect" "$tmp/rach2.shell.out" "the console output differs"
    "$krffs" get "$tmp/rach2.shell.img" copy "$tmp/rach2.shell.copy" || fail "rach2/shell: FAILED: no copy on the disk"
    same rach2/shell "$rach2/bin/ish" "$tmp/rach2.shell.copy" "the copy of a file differs from the file"
    passed rach2/shell

    rach2_session again "$tmp/rach2.shell.img" 1
    rach2_check again
    "$krffs" list "$tmp/rach2.shell.img" > "$tmp/rach2.again.list" || fail "rach2/again: FAILED: krffs list"
    grep '^ ' "$tmp/rach2.again.out" > "$tmp/rach2.again.ls" || true
    grep -v '^ ' "$tmp/rach2.again.out" > "$tmp/rach2.again.rest" || true
    same rach2/again "$tmp/rach2.again.list" "$tmp/rach2.again.ls" "ls does not print the files of the disk"
    same rach2/again "$tests/kernel/again.expect" "$tmp/rach2.again.rest" "the console output differs"
    passed rach2/again

    rach2_session tests "$rach2/tests/disk.img" 0
    rach2_check tests
    same rach2/tests "$tests/kernel/tests.expect" "$tmp/rach2.tests.out" "the console output differs"
    "$krffs" list "$rach2/tests/disk.img" > "$tmp/rach2.tests.before" || fail "rach2/tests: FAILED: krffs list"
    "$krffs" list "$tmp/rach2.tests.img" > "$tmp/rach2.tests.after" || fail "rach2/tests: FAILED: krffs list"
    same rach2/tests "$tmp/rach2.tests.before" "$tmp/rach2.tests.after" "the tests have left other files on the disk"
    passed rach2/tests

    rach2_session edit "$rach2/tests/disk.img" 0
    rach2_check edit
    same rach2/edit "$tests/kernel/edit.expect" "$tmp/rach2.edit.out" "the console output differs"
    passed rach2/edit

    for name in screen showcase tour; do
        disk=$rach2/system.img
        extra=,screen-file=$tmp/rach2.$name.frame
        case $name in
        screen) disk=$rach2/tests/disk.img; extra=$extra,events=$tests/kernel/screen.events ;;
        showcase) extra=$extra,events=$tests/kernel/showcase.events ;;
        esac
        rach2_session $name "$disk" 0 "$extra"
        same rach2/$name "$tests/kernel/$name.expect" "$tmp/rach2.$name.out" "the console output differs"
        same rach2/$name "$tests/kernel/$name.frame" "$tmp/rach2.$name.frame" \
            "the screen does not show the console at the end"
        [ $name != screen ] || rach2_scenes
        passed rach2/$name
    done

    runner=$tmp/asc_reftrace ram=192K dirty=on prompt='' bound=100000000
    stop="Reset it to restart."
    timed rach2/shell "$stop" "$rach2/rach2.bin" "$rach2/tests/disk.img" "$tests/kernel/shell.in"
    timed rach2/again "$stop" "$rach2/rach2.bin" "$tmp/rach2.shell.img" "$tests/kernel/again.in"
    timed rach2/tests "$stop" "$rach2/rach2.bin" "$rach2/tests/disk.img" "$tests/kernel/tests.in"
    timed rach2/edit "$stop" "$rach2/rach2.bin" "$rach2/tests/disk.img" "$tests/kernel/edit.in"
    timed rach2/screen "$stop" "$rach2/rach2.bin" "$rach2/tests/disk.img" "$tests/kernel/screen.in" \
        "$tests/kernel/screen.events" "Burkut: "
    timed rach2/showcase "$stop" "$rach2/rach2.bin" "$rach2/system.img" "$tests/kernel/showcase.in" \
        "$tests/kernel/showcase.events" "race: " "pilot: " "guess: " "fence: " "scope: " "sched: " "shapes: " \
        "flight: " "film: "
    timed rach2/tour "$stop" "$rach2/rach2.bin" "$rach2/system.img" "$tests/kernel/tour.in"
}

# xv6: the sessions of xv6-suite

# The line of xv6/shell.in and usertests.in that ends a session, and the
# lines of `ls`, as XV6_END and XV6_LS_LINE of ../../asc2-tests/Makefile
xv6_end='run "make qemu".'
xv6_ls_line='^[^ ][^ ]*  *[123] [0-9][0-9]* [0-9][0-9]*$'

# xv6_session NAME DISK UNTIL BOUND: boots xv6 from a copy of DISK, types
# xv6/NAME.in if there is one, and checks that the console prints UNTIL in
# BOUND instructions. A new line goes after the console's last byte.
xv6_session()
{
    options=",dirty-ram=on,max-retired=$4,until=$3"
    [ ! -f "$tests/xv6/$1.in" ] || options=$options,input=$tests/xv6/$1.in
    lockstep "xv6.$1" 8M "$options" "$xv6/build/xv6.bin" "$2"
    echo >> "$tmp/xv6.$1.out"
    expect_status "xv6/$1" "xv6.$1" 0
}

# xv6_compare NAME: the lines of `ls` that the session NAME prints must be
# those of $tmp/xv6.NAME.list, read from the disk, and the others those of
# xv6/NAME.expect
xv6_compare()
{
    grep "$xv6_ls_line" "$tmp/xv6.$1.out" > "$tmp/xv6.$1.ls" || true
    grep -v "$xv6_ls_line" "$tmp/xv6.$1.out" > "$tmp/xv6.$1.rest" || true
    same "xv6/$1" "$tmp/xv6.$1.list" "$tmp/xv6.$1.ls" "ls does not print the files of the disk"
    same "xv6/$1" "$tests/xv6/$1.expect" "$tmp/xv6.$1.rest" "the console output differs"
}

# disk_py ARGS...: reads the disk of xv6 as xv6/disk.py does
disk_py()
{
    python3 -I "$tests/xv6/disk.py" "$@"
}

suite_xv6()
{
    xv6_session boot "$xv6/build/fs.img" '$ ' 500000000
    same xv6/boot "$tests/xv6/boot.expect" "$tmp/xv6.boot.out" "the console output differs"
    passed xv6/boot "$(retired xv6.boot) instructions to the first prompt of the shell"

    cp "$xv6/build/fs.img" "$tmp/xv6.damaged.disk"
    printf '\036\0\0\0' | dd of="$tmp/xv6.damaged.disk" bs=1 seek=1024 conv=notrunc 2> /dev/null
    lockstep xv6.damaged 8M ,dirty-ram=on,max-retired=500000000 "$xv6/build/xv6.bin" "$tmp/xv6.damaged.disk"
    expect_status xv6/damaged xv6.damaged 1
    grep -q 'failure code 57005 (0xdead)' "$tmp/xv6.damaged.log" ||
        fail "xv6/damaged: FAILED: not the halt of a panic: $(cat "$tmp/xv6.damaged.log")"
    sed '/^\( [0-9a-f][0-9a-f]*\)\{10\}$/s/[0-9a-f][0-9a-f]*/?/g' "$tmp/xv6.damaged.out" > "$tmp/xv6.damaged.lines"
    same xv6/damaged "$tests/xv6/damaged.expect" "$tmp/xv6.damaged.lines" "the console output differs"
    same xv6/damaged "$tmp/xv6.damaged.disk" "$tmp/xv6.damaged.img" "the kernel wrote to the disk"
    passed xv6/damaged

    xv6_session shell "$tmp/xv6.boot.img" "$xv6_end" 500000000
    { disk_py ls "$tmp/xv6.boot.img" / && disk_py ls "$tmp/xv6.shell.img" dir; } > "$tmp/xv6.shell.list" ||
        fail "xv6/shell: FAILED: disk.py ls"
    xv6_compare shell
    disk_py cat "$tmp/xv6.shell.img" dir/copy > "$tmp/xv6.shell.copy" || fail "xv6/shell: FAILED: disk.py cat"
    same xv6/shell "$xv6/README" "$tmp/xv6.shell.copy" "the copy of a file differs from the file"
    disk_py sectors "$tmp/xv6.shell.img" dir/copy > "$tmp/xv6.shell.sectors" || fail "xv6/shell: FAILED: disk.py sectors"
    [ -n "$(uniq -d "$tmp/xv6.shell.sectors")" ] ||
        fail "xv6/shell: FAILED: no two blocks of the copy are in one sector of the disk"
    passed xv6/shell

    xv6_session again "$tmp/xv6.shell.img" "$xv6_end" 500000000
    { disk_py ls "$tmp/xv6.shell.img" / && disk_py ls "$tmp/xv6.shell.img" dir; } > "$tmp/xv6.again.list" ||
        fail "xv6/again: FAILED: disk.py ls"
    xv6_compare again
    passed xv6/again

    xv6_session usertests "$tmp/xv6.boot.img" "$xv6_end" 10000000000
    sed 's/ ip 0x[0-9a-f]*/ ip 0x?/' "$tmp/xv6.usertests.out" > "$tmp/xv6.usertests.lines"
    same xv6/usertests "$tests/xv6/usertests.expect" "$tmp/xv6.usertests.lines" "the console output differs"
    passed xv6/usertests

    runner=$reftrace_8m ram=8M dirty=on prompt='' bound=500000000
    timed xv6/boot '$ ' "$xv6/build/xv6.bin" "$xv6/build/fs.img" -
    timed xv6/damaged "panic: bad log header" "$xv6/build/xv6.bin" "$tmp/xv6.damaged.disk" -
    timed xv6/shell "$xv6_end" "$xv6/build/xv6.bin" "$tmp/xv6.boot.img" "$tests/xv6/shell.in"
    timed xv6/again "$xv6_end" "$xv6/build/xv6.bin" "$tmp/xv6.shell.img" "$tests/xv6/again.in"
    bound=10000000000
    timed xv6/usertests "$xv6_end" "$xv6/build/xv6.bin" "$tmp/xv6.boot.img" "$tests/xv6/usertests.in"
}

# Linux: the sessions of linux-suite and linux-mmu-suite

# The shell's prompt, "# ", and the bounds of the two suites of Linux, as
# PROMPT and MAX_RETIRED of their Makefiles
prompt_sh='# '
linux_bound=200000000
mmu_bound=40000000000

# The line of the halt, and the faults that the kernel reports of itself
halt='reboot: System halted'
reboot='reboot: Restarting system'
bad='Bad page|BUG|Oops|Unable to handle|Kernel panic'

suite_linux()
{
    disk=$tests/linux/build/disk.img

    lockstep linux.boot 8M ",max-retired=$linux_bound,until=$prompt_sh" "$loader" "$disk"
    expect_status linux/boot linux.boot 0
    passed linux/boot "the shell's prompt after $(retired linux.boot) instructions"

    lockstep linux.session 8M ",max-retired=$linux_bound,input=$tests/linux/session.in,prompt=$prompt_sh" \
        "$loader" "$disk"
    expect_status linux/session linux.session 0 1
    tr -d '\r' < "$tmp/linux.session.out" | sed -n '/^# /,$p' |
        sed 's/^\([A-Za-z_()]*: *\)[0-9][0-9]*\( kB\)*$/\1N\2/' > "$tmp/linux.session.lines"
    same linux/session "$tests/linux/session.expect" "$tmp/linux.session.lines" "the console output differs"
    passed linux/session "the machine halts after $(retired linux.session) instructions"

    runner=$reftrace_8m ram=8M dirty=off prompt='' bound=$linux_bound
    timed linux/boot "$prompt_sh" "$loader" "$disk" -
    prompt=$prompt_sh
    timed linux/session "$halt" "$loader" "$disk" "$tests/linux/session.in"
}

# mmu_session NAME DISK UNTIL [OPTIONS]: boots Linux with the MMU from a copy
# of DISK with the machine's OPTIONS, and checks that the console prints
# UNTIL and no fault of the kernel
mmu_session()
{
    lockstep "mmu.$1" 8M ",max-retired=$mmu_bound,until=$3${4:-}" "$loader" "$2"
    expect_status "linux-mmu/$1" "mmu.$1" 0
    ! grep -E -q "$bad" "$tmp/mmu.$1.out" || fail "linux-mmu/$1: FAILED: the kernel has reported a fault of its own"
}

# mmu_compare NAME: the console of the session NAME from the first prompt on,
# its numbers masked as MASK of ../../asc2-tests/linux-mmu/Makefile does,
# must be the lines of NAME.expect
mmu_compare()
{
    { tr -d '\r' < "$tmp/mmu.$1.out"; echo; } | sed -n '/^# /,$p' |
        sed -e '/^= /b' -e 's/[0-9][0-9]*/N/g' -e 's/  */ /g' -e 's/ [JFMASOND][a-z][a-z] N / M N /' \
        > "$tmp/mmu.$1.lines"
    same "linux-mmu/$1" "$tests/linux-mmu/$1.expect" "$tmp/mmu.$1.lines" "the console output differs"
}

suite_linux_mmu()
{
    # The make's TMP reaches clang's environment, so the directory is there
    # before the kernel is built.
    disk=$tmp/mmu/disk.img
    mkdir "$tmp/mmu"
    if ! ${MAKE:-make} -C "$tests/linux-mmu" TMP="$tmp/mmu" "$disk" > "$tmp/mmu.make" 2>&1; then
        tail -n 20 "$tmp/mmu.make" >&2
        fail "linux-mmu: FAILED: the disk was not made"
    fi

    mmu_session boot "$disk" "$prompt_sh"
    passed linux-mmu/boot "the shell's prompt after $(retired mmu.boot) instructions"

    input=$tests/linux-mmu/session1.in
    mmu_session session1 "$disk" "$reboot" ",input=$input,prompt=$prompt_sh"
    mmu_compare session1
    passed linux-mmu/session1 "'$reboot' after $(retired mmu.session1) instructions"

    input=$tests/linux-mmu/session2.in
    mmu_session session2 "$tmp/mmu.session1.img" "$halt" ",input=$input,prompt=$prompt_sh"
    mmu_compare session2
    passed linux-mmu/session2 "'$halt' after $(retired mmu.session2) instructions"

    runner=$reftrace_8m ram=8M dirty=off prompt='' bound=$mmu_bound
    timed linux-mmu/boot "$prompt_sh" "$loader" "$disk" -
    prompt=$prompt_sh
    timed linux-mmu/session1 "$reboot" "$loader" "$disk" "$tests/linux-mmu/session1.in"
    timed linux-mmu/session2 "$halt" "$loader" "$tmp/mmu.session1.img" "$tests/linux-mmu/session2.in"
}

# The programs of the network: those of nn-suite

# The instructions of the empty job from the console's '[' to its ']', as
# EMPTY_RETIRED of ../../asc2-tests/nn/run.sh
empty_retired=19

# nn_run NAME IMAGE [UNTIL]: runs a program of nn/build.sh to its park, or to
# the text UNTIL, with status 0
nn_run()
{
    lockstep "$1" 192K ",dirty-ram=on,max-retired=100000000${3:+,until=$3}" "$2" -
    expect_status "nn/${1#nn.}" "$1" 0
}

# nn_marks NAME IMAGE: the instructions from the console's '[' to its ']',
# in QEMU into $job and in the reference into $reference_job
nn_marks()
{
    nn_run "$1.open" "$2" "["
    nn_run "$1.close" "$2" "]"
    job=$(($(retired "$1.close") - $(retired "$1.open")))
    for mark in open close; do
        text="["
        [ $mark = open ] || text="]"
        "$tmp/asc_reftrace" -q -r -c -n 100000000 -u "$text" "$2" > "$tmp/$1.$mark.count" ||
            fail "nn/${1#nn.}: FAILED: asc_reftrace did not print '$text'"
    done
    reference_job=$(($(sed -n 's/^retired //p' "$tmp/$1.close.count") - $(sed -n 's/^retired //p' "$tmp/$1.open.count")))
}

suite_nn()
{
    for program in digits digits_conv; do
        expected=../../asc2-nn/model/expected.txt
        [ $program = digits ] || expected=../../asc2-nn/model/conv_expected.txt
        for form in plain array; do
            nn_run "nn.$program.$form" "$nn/$form/$program.bin"
            same "nn/$program ($form)" "$expected" "$tmp/nn.$program.$form.out" "the output differs from $expected"
            passed "nn/$program" "$form, $(tail -n 1 "$expected")"
        done
    done
    for name in empty dense conv picture convnet; do
        "$nn/host/$name" < /dev/null > "$tmp/nn.$name.host" || fail "nn/$name: FAILED: the host's build"
        for form in plain array; do
            nn_run "nn.$name.$form" "$nn/$form/$name.bin"
            same "nn/$name ($form)" "$tmp/nn.$name.host" "$tmp/nn.$name.$form.out" "the output differs from the host's"
            nn_marks "nn.$name.$form" "$nn/$form/$name.bin"
            [ $job -eq $reference_job ] ||
                fail "nn/$name ($form): FAILED: $job instructions from '[' to ']', asc_reftrace $reference_job"
            [ $name != empty ] || [ $job -eq $empty_retired ] ||
                fail "nn/empty ($form): FAILED: $job instructions from '[' to ']', not $empty_retired"
        done
        passed "nn/$name" "plain and array equal to the host, and the instructions of the job to asc_reftrace's"
    done

    runner=$tmp/asc_reftrace ram=192K dirty=on prompt='' bound=100000000
    for program in digits digits_conv; do
        for form in plain array; do
            timed "nn/$program ($form)" - "$nn/$form/$program.bin" - -
        done
    done
}

# The reference for the runs on 192 KB, built with -O2 as asc_reftrace_8m is
case " $suites " in
*" rach2 "*|*" nn "*)
    ${CC:-cc} -std=c11 -O2 -o "$tmp/asc_reftrace" ../../asc2-tools/reftrace/asc_reftrace.c ||
        fail "the build of asc_reftrace failed"
    ;;
esac

: > "$tmp/table"
for suite in $suites; do
    case $suite in
    linux-mmu) suite_linux_mmu ;;
    *) "suite_$suite" ;;
    esac
done

echo
echo "os.sh: the time of each run to its stop text in seconds, in asc_reftrace built with -O2 and in QEMU's normal mode, and the ratio of the two"
echo
awk -F '\t' 'BEGIN {
    printf "%-24s %-28s %13s %12s %10s %8s\n", "run", "stop text", "instructions", "asc_reftrace", "QEMU", "ratio"
}
{
    printf "%-24s %-28s %13s %12.3f %10.3f %8s\n", $1, $2, $3, $4, $5, ($5 > 0 ? sprintf("%.3g", $4 / $5) : "-")
}' "$tmp/table"

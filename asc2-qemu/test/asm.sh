#!/bin/sh
# asm.sh: runs the programs of ../../asc2-tests/asm in `qemu-system-alm`,
# in normal and in lockstep mode, and compares each run with the run of
# `asc_reftrace`, the reference, on the same image:
#
#   sh asm.sh [-l LIST] GROUP...
#
# GROUP is a group of the manifest LIST, asm.list by default: user, system,
# accelerator or devices. A manifest with a row of another group, but na,
# is refused, and so is a GROUP with no programs, before anything runs. A
# run passes when
#
#   * the reference ends as asm.list says, with 0 for a park and 3 for a
#     double fault;
#   * QEMU exits with the reference's status;
#   * for a program with a `.stop` file, the first line that QEMU prints on
#     its standard error equals it, as the reference's does: the stop of a
#     double fault, with the faulting `ip` and the trap record;
#   * QEMU's `end-file` row equals the reference's last row, except outside
#     lockstep for a program marked `timed` in asm.list, whose execution
#     depends on elapsed device time;
#   * the console prints what the reference's console prints, the screen
#     file of `screen-file` equals the reference's `-f`, frames and pixels,
#     and the disk ends as the reference's `-s`.
#
# The programs check their own memory, so RAM is not compared. Both
# machines start with the dirty RAM of `asc_reftrace -r` and stop at its
# default bound of 100000 retired instructions. Outside lockstep a `timed`
# program runs with `-icount shift=10,sleep=off`, so that the time of
# the devices follows the instructions and a run repeats; cpu_irq_kbd runs
# in lockstep alone, since it counts on the timer's speed in instructions,
# which outside lockstep is the board's in time. The programs of the group
# na are printed with their reasons.
#
# The scratch is a directory of ../build/tmp, removed on every exit.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

list=asm.list
if [ "${1:-}" = -l ] && [ $# -ge 2 ]; then
    case $2 in
    /*) list=$2 ;;
    *) list=$PWD/$2 ;;
    esac
    shift 2
fi

cd "$(dirname "$0")"

asm=../../asc2-tests/asm
qemu=../build/obj/qemu-system-alm
asa=../../asc2-assembler/asa
reftrace=../../asc2-tools/reftrace/asc_reftrace
bound=100000

# The disk of a test: its `.disk` file and this many 4 KB sectors of zeros,
# as DISK_SECTORS of ../../asc2-tests/Makefile
disk_sectors=4

[ $# -gt 0 ] || { echo "Usage: asm.sh [-l LIST] user|system|accelerator|devices..." >&2; exit 2; }

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/asm.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "asm.sh: $*" >&2
    exit 1
}

# The manifest names every program of the directory once.
ls "$asm" | sed -n 's/\.s$//p' | sort > "$tmp/programs"
grep -v '^#' "$list" | awk 'NF { print $2 }' | sort > "$tmp/listed"
cmp -s "$tmp/programs" "$tmp/listed" ||
    fail "$list does not name each program of $asm once: $(diff "$tmp/programs" "$tmp/listed" | sed -n 's/^[<>] //p' | tr '\n' ' ')"

# Each row is of a group that asm.sh knows: a misspelled group would keep
# its programs' names and leave them out of every run.
bad=$(awk '!/^#/ && NF && $1 !~ /^(user|system|accelerator|devices|na)$/ { print NR, $1; exit }' "$list")
[ -z "$bad" ] || fail "Invalid group in $list on line ${bad%% *}: '${bad#* }'"

bad=$(awk '!/^#/ && NF && $1 != "na" && $8 !~ /^(-|timed)$/ { print NR, $8; exit }' "$list")
[ -z "$bad" ] || fail "Invalid timing in $list on line ${bad%% *}: '${bad#* }'"

# Each group as it was given: an empty one would vanish from $groups.
for group in "$@"; do
    case $group in
    user|system|accelerator|devices) ;;
    *) fail "Invalid group '$group'" ;;
    esac
    # a group with no programs would pass with no run
    awk -v group="$group" '!/^#/ && $1 == group' "$list" | grep -q . ||
        fail "The group '$group' of $list has no programs"
done
groups=$* # the runs below give $@ to QEMU

# run_reference PROGRAM ARGS...: the reference's status in $tmp/PROGRAM.status,
# its last row in $tmp/PROGRAM.ref, its console in $tmp/PROGRAM.con and its
# screen in $tmp/PROGRAM.scr
run_reference()
{
    prog=$1
    shift
    { ref_status=0
      "$reftrace" -r -n "$bound" -o "$tmp/$prog.con" -f "$tmp/$prog.scr" \
          "$@" "$tmp/$prog.bin" < /dev/null 2> "$tmp/$prog.log" || ref_status=$?
      echo $ref_status > "$tmp/$prog.status"; } | tail -n 1 > "$tmp/$prog.ref"
}

# run_qemu PROGRAM RAM MODE OPTIONS ARGS...: the run of QEMU with the machine's
# OPTIONS, `end-file` in $tmp/PROGRAM.MODE.end, the console in .con and the
# screen in .scr, and its status in $status
run_qemu()
{
    prog=$1 ram=$2 mode=$3 options=$4
    shift 4
    status=0
    timeout 300 "$qemu" \
        -M "asc2,dirty-ram=on,lockstep=$mode,max-retired=$bound,end-file=$tmp/$prog.$mode.end,screen-file=$tmp/$prog.$mode.scr$options" \
        -m "$ram" -display none -monitor none \
        -serial "file:$tmp/$prog.$mode.con" "$@" -bios "$tmp/$prog.bin" \
        < /dev/null > "$tmp/$prog.$mode.out" 2> "$tmp/$prog.$mode.log" ||
        status=$?
}

# differ WHAT: WHAT of this run differs from the reference's
differ()
{
    echo "asm.sh: $prog: $name: FAILED: $1 differs from asc_reftrace's"
    differences=$((differences + 1))
    failed=1
}

runs=0
differences=0
for group in $groups; do
    grep -v '^#' "$list" | awk -v group="$group" '$1 == group' > "$tmp/group"
    while read -r _ prog ram end input disk events timing; do
        args=
        options=
        if [ "$input" != - ]; then
            args="$args -i $asm/$input"
            options="$options,input=$asm/$input"
        fi
        if [ "$events" != - ]; then
            args="$args -e $asm/$events"
            options="$options,events=$asm/$events"
        fi
        if [ "$disk" != - ]; then
            cp "$asm/$disk" "$tmp/$prog.img"
            dd if=/dev/zero bs=4096 count=$disk_sectors >> "$tmp/$prog.img" 2> /dev/null
            args="$args -d $tmp/$prog.img -s $tmp/$prog.disk"
        fi
        case $end in
        park) expected=0 ;;
        dfault) expected=3 ;;
        *) fail "$prog: invalid end '$end'" ;;
        esac

        "$asa" "$asm/$prog.s" "$tmp/$prog.bin" || fail "$prog: asa failed"
        # shellcheck disable=SC2086
        run_reference "$prog" $args
        ref_status=$(cat "$tmp/$prog.status")
        if [ "$ref_status" -ne "$expected" ]; then
            cat "$tmp/$prog.log" >&2
            fail "$prog: asc_reftrace ended with $ref_status, not $expected"
        fi
        stop=$asm/$prog.stop
        if [ -f "$stop" ] && ! head -n 1 "$tmp/$prog.log" | cmp -s "$stop" -; then
            cat "$tmp/$prog.log" >&2
            fail "$prog: the stop of asc_reftrace differs from $prog.stop"
        fi

        for mode in off on; do
            name=normal
            [ $mode = off ] || name=lockstep
            if [ $mode = off ] && [ "$prog" = cpu_irq_kbd ]; then
                echo "asm.sh: $prog: normal: not run: its check 6 needs 64 steps of the timer in the 720 instructions before the key, which the timer of asc.h takes in 64 and QEMU's in 1280, at 20.48 us a step and its slowest icount of 1.024 us an instruction"
                continue
            fi
            runs=$((runs + 1))
            set --
            if [ "$disk" != - ]; then
                cp "$tmp/$prog.img" "$tmp/$prog.$mode.img"
                set -- "$@" -drive "file=$tmp/$prog.$mode.img,format=raw"
            fi
            if [ $mode = off ] && [ "$timing" = timed ]; then
                set -- "$@" -icount shift=10,sleep=off
            fi
            run_qemu "$prog" "$ram" $mode "$options" "$@"
            failed=0
            if [ "$status" -ne "$ref_status" ]; then
                cat "$tmp/$prog.$mode.log" >&2
                echo "asm.sh: $prog: $name: FAILED: status $status, asc_reftrace $ref_status"
                differences=$((differences + 1))
                continue
            fi
            if [ -f "$stop" ] &&
               ! head -n 1 "$tmp/$prog.$mode.log" | cmp -s "$stop" -; then
                echo "asm.sh: $prog: $name: FAILED: the stop differs from $prog.stop"
                echo "  $prog.stop: $(cat "$stop")"
                echo "  qemu:       $(head -n 1 "$tmp/$prog.$mode.log")"
                differences=$((differences + 1))
                failed=1
            fi
            if [ $mode = on ] || [ "$timing" != timed ]; then
                if ! cmp -s "$tmp/$prog.ref" "$tmp/$prog.$mode.end"; then
                    differ "the end row"
                    echo "  asc_reftrace: $(cat "$tmp/$prog.ref")"
                    echo "  qemu:         $(cat "$tmp/$prog.$mode.end" 2> /dev/null)"
                fi
            fi
            cmp -s "$tmp/$prog.con" "$tmp/$prog.$mode.con" || differ "the console"
            cmp -s "$tmp/$prog.scr" "$tmp/$prog.$mode.scr" || differ "the screen"
            if [ "$disk" != - ]; then
                cmp -s "$tmp/$prog.disk" "$tmp/$prog.$mode.img" || differ "the disk"
            fi
            [ $failed -ne 0 ] || echo "asm.sh: $prog: $name: passed"
        done
    done < "$tmp/group"
done

grep -v '^#' "$list" | awk '$1 == "na"' | while read -r _ prog reason; do
    echo "asm.sh: not applicable: $prog: $reason"
done

echo "asm.sh: $groups: $runs runs, $differences differences"
[ "$differences" -eq 0 ]

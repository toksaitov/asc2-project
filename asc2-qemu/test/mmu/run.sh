#!/bin/sh
# run.sh: the checks of QEMU's translations against the TLB of Alm:
#
#   sh mmu/run.sh
#
# Each program of this directory but debug_soft.s runs in `qemu-system-alm`,
# in normal and in lockstep mode, and passes when QEMU exits with the status
# of `asc_reftrace` on the same image, 0 for a park, and its `end-file` row
# equals the reference's last row. cache_evict.s runs in lockstep alone,
# the mode that keeps the tags of the instruction cache. Then debug.py
# reads memory through QEMU's gdbstub while debug_soft.s runs.
#
# The scratch is a directory of ../build/tmp, removed on every exit.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

cd "$(dirname "$0")/.."

qemu=../build/obj/qemu-system-alm
asa=../../asc2-assembler/asa
reftrace=../../asc2-tools/reftrace/asc_reftrace

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/mmu.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

runs=0
differences=0
for prog in tlb_evict code_evict code_remap cache_evict; do
    "$asa" "mmu/$prog.s" "$tmp/$prog.bin"
    ref_status=0
    "$reftrace" "$tmp/$prog.bin" > "$tmp/$prog.trace" 2> "$tmp/$prog.log" ||
        ref_status=$?
    if [ "$ref_status" -ne 0 ]; then
        cat "$tmp/$prog.log" >&2
        echo "run.sh: $prog: asc_reftrace ended with $ref_status, not 0" >&2
        exit 1
    fi
    tail -n 1 "$tmp/$prog.trace" > "$tmp/$prog.ref"
    modes="off on"
    [ $prog != cache_evict ] || modes=on
    for mode in $modes; do
        name=normal
        [ $mode = off ] || name=lockstep
        runs=$((runs + 1))
        status=0
        timeout 300 "$qemu" -M "asc2,lockstep=$mode,end-file=$tmp/$prog.$mode.end" \
            -display none -monitor none -serial none -bios "$tmp/$prog.bin" \
            > /dev/null 2> "$tmp/$prog.$mode.log" || status=$?
        if [ "$status" -ne 0 ]; then
            cat "$tmp/$prog.$mode.log" >&2
            echo "run.sh: $prog: $name: FAILED: status $status, asc_reftrace 0"
            differences=$((differences + 1))
        elif ! cmp -s "$tmp/$prog.ref" "$tmp/$prog.$mode.end"; then
            echo "run.sh: $prog: $name: FAILED: the end row differs"
            echo "  asc_reftrace: $(cat "$tmp/$prog.ref")"
            echo "  qemu:         $(cat "$tmp/$prog.$mode.end" 2> /dev/null)"
            differences=$((differences + 1))
        else
            echo "run.sh: $prog: $name: passed"
        fi
    done
done
echo "run.sh: $runs runs, $differences differences"

mkdir "$tmp/debug"
python3 -I mmu/debug.py "$qemu" "$asa" "$reftrace" \
    ../../asc2-tools/gdbstub/rsp-check.py "$tmp/debug"
[ "$differences" -eq 0 ]

#!/bin/sh
# asm-list.sh: asm.sh and trace.sh refuse a manifest or a group that would
# leave programs out of their runs, before they run any:
#
#   sh asm-list.sh
#
# A copy of asm.list with a misspelled group keeps the programs' names, and
# no group would run them; a copy whose accelerator rows are all in the
# devices group gives the group accelerator no programs, and a run of it
# would pass with none; and an empty group, which the splitting of words
# would drop, would leave asm.sh no group to run and pass as well. A
# misspelled group of trace.sh would run nothing of the asm programs.
#
# The scratch is a directory of ../build/tmp, removed on every exit.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

cd "$(dirname "$0")"

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/asm-list.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "asm-list.sh: $*" >&2
    exit 1
}

# changed NAME SCRIPT: the copy $tmp/NAME.list of asm.list that the sed
# SCRIPT makes, which must differ from asm.list
changed()
{
    sed "$2" asm.list > "$tmp/$1.list"
    ! cmp -s asm.list "$tmp/$1.list" || fail "sed '$2' changed nothing"
}

# refused SCRIPT NAME GROUP MESSAGE: SCRIPT -l $tmp/NAME.list GROUP fails
# with MESSAGE and runs no program
refused()
{
    rc=0
    sh "$1" -l "$tmp/$2.list" "$3" > "$tmp/out" 2>&1 || rc=$?
    [ "$rc" = 1 ] || fail "$1, $2.list, group $3: status $rc, not 1: $(cat "$tmp/out")"
    grep -q "$4" "$tmp/out" ||
        fail "$1, $2.list, group $3: no message '$4': $(cat "$tmp/out")"
    ! grep -q ': passed' "$tmp/out" || fail "$1, $2.list, group $3: a program ran"
}

changed typo 's/^system /sytem /'
refused asm.sh typo system "Invalid group in .*typo.list on line [0-9]*: 'sytem'"
refused asm.sh typo user "Invalid group in .*typo.list on line [0-9]*: 'sytem'"
refused trace.sh typo asm "Invalid group in .*typo.list on line [0-9]*: 'sytem'"
refused trace.sh typo asm-user "Invalid group in .*typo.list on line [0-9]*: 'sytem'"

changed empty 's/^accelerator /devices /'
refused asm.sh empty accelerator "The group 'accelerator' of .*empty.list has no programs"
refused trace.sh empty asm "The group 'accelerator' of .*empty.list has no programs"
refused trace.sh empty asm-accelerator "The group 'accelerator' of .*empty.list has no programs"

changed timing 's/cpu_privilege\(.*\)-$/cpu_privilege\1tmed/'
refused asm.sh timing devices "Invalid timing in .*timing.list on line [0-9]*: 'tmed'"

cp asm.list "$tmp/same.list"
refused asm.sh same '' "Invalid group ''"
refused trace.sh same '' "Invalid group ''"
refused trace.sh same asm-sytem "Invalid group 'asm-sytem'"

echo "asm-list.sh: passed"

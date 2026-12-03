#!/bin/sh
#
# refuse.sh: gives alm-elf2flt a program that it must refuse.
#
# Usage: refuse.sh build_dir kind text
#
# `kind` is a program of mkelf. alm-elf2flt must end with an error whose line
# has `text`, a pattern of grep, and must leave no flat file.

build=$1
kind=$2
text=$3

rm -f "$build/$kind.flt"
"$build/mkelf" "$kind" "$build/$kind.elf" || exit 1

./alm-elf2flt "$build/$kind.elf" "$build/$kind.flt" 2> "$build/$kind.log"
status=$?

if [ $status -eq 0 ] || [ -e "$build/$kind.flt" ] || ! grep -q "$text" "$build/$kind.log"; then
    cat "$build/$kind.log"
    echo "FAILED: $kind (status $status, expected a refusal with '$text')"
    exit 1
fi

echo "passed: $kind (refused: $(cat "$build/$kind.log"))"

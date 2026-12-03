#!/bin/sh
# Runs a digit recognizer on this computer, then its plain form and its
# array form on asc_reftrace, and compares each output with the answers of
# the int8 model in Python. The recognizer is the program named first,
# digits if none is, and the answers are the file named second,
# model/expected.txt if none is. The programs are those `make digits` and
# `make digits-conv` build; run it by `make digits-check` or
# `make digits-conv-check`.

set -u

cd "$(dirname "$0")/.." || exit 1

REFTRACE=../asc2-tools/reftrace/asc_reftrace
BUILD_DIR=build
STEPS=100000000
PROGRAM=${1:-digits}
EXPECTED=${2:-model/expected.txt}

scratch=$(mktemp -d "$PWD/$BUILD_DIR/$PROGRAM.XXXXXX") || exit 1
trap 'rm -rf "$scratch"' EXIT INT TERM

failed=0
for form in host plain array; do
    got=$scratch/$form
    if [ $form = host ]; then
        "$BUILD_DIR/host/$PROGRAM" >"$got"
    else
        "$REFTRACE" -q -r -n $STEPS -o "$got" "$BUILD_DIR/$form/$PROGRAM.bin"
    fi
    if [ $? != 0 ]; then
        echo "FAILED: $PROGRAM ($form did not return 0)"
        failed=1
    elif ! cmp -s "$EXPECTED" "$got"; then
        echo "FAILED: $PROGRAM ($form differs from $EXPECTED)"
        diff "$EXPECTED" "$got" | head -n 8
        failed=1
    else
        echo "passed: $PROGRAM ($form, $(tail -n 1 "$got"))"
    fi
done
exit $failed

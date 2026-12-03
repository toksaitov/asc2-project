#!/bin/sh
# Runs each test of the layers on this computer, then its plain form and its
# array form on asc_reftrace, and compares the outputs byte for byte. The
# programs are those `make` builds; run it by `make check`.
#
#   sh test/check.sh [layer ...]

set -u

cd "$(dirname "$0")/.." || exit 1

REFTRACE=../asc2-tools/reftrace/asc_reftrace
BUILD_DIR=build
STEPS=200000000

layers=${*:-"dense conv act pool argmax"}
scratch=$(mktemp -d "$PWD/$BUILD_DIR/check.XXXXXX") || exit 1
trap 'rm -rf "$scratch"' EXIT INT TERM

failed=0
for layer in $layers; do
    expected=$scratch/$layer.host
    if ! "$BUILD_DIR/host/test_$layer" >"$expected"; then
        echo "FAILED: $layer (the host program did not return 0)"
        failed=1
        continue
    fi
    shapes=$(sed -n 's/^shapes //p' "$expected")

    ok=1
    for form in plain array; do
        got=$scratch/$layer.$form
        if ! "$REFTRACE" -q -r -n $STEPS -o "$got" "$BUILD_DIR/$form/test_$layer.bin"; then
            echo "FAILED: $layer ($form did not return 0 in $STEPS steps)"
            ok=0
        elif ! cmp -s "$expected" "$got"; then
            echo "FAILED: $layer ($form differs from the host)"
            diff "$expected" "$got" | head -n 8
            ok=0
        fi
    done
    if [ $ok = 1 ]; then
        echo "passed: $layer ($shapes shapes, plain and array equal to the host)"
    else
        failed=1
    fi
done
exit $failed

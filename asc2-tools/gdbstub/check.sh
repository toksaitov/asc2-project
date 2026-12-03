#!/bin/sh
# check.sh: runs rsp-check.py on asc_gdb over the programs of asc2-tests/asm,
# with its scratch in a directory of build/tmp that it removes on every exit.

set -eu

mkdir -p build/tmp
tmp=$(mktemp -d "$(pwd)/build/tmp/check.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

python3 -I rsp-check.py "$(pwd)/asc_gdb" ../../asc2-assembler/asa \
    ../reftrace/asc_reftrace ../../asc2-tests/asm gdb_probe.s "$tmp"

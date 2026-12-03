#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# check.sh: self-checks for `compare` and `-M asc2,trace=PATH`:
#   * `trace=PATH` without `lockstep=on` is refused with status 2;
#   * `until=TEXT` with `trace=PATH` writes `retired N` matching `asc_reftrace -u`;
#   * `compare` rejects empty streams, header-only streams, bad headers,
#     mid-line truncations, 1-byte row differences (including across 64 KB
#     chunks), mismatched `retired N` trailers, wrong exit statuses, and
#     non-halted last rows for a park.

set -eu

cd "$(dirname "$0")/.."

qemu=../build/obj/qemu-system-alm
asa=../../asc2-assembler/asa
reftrace=../../asc2-tools/reftrace/asc_reftrace
compare=../build/trace/compare
hdr='order,ip,inst,r0,r1,r2,r3,r4,r5,r6,r7,fp,ksp,usp,lr,next_ip,flags,cr0,cr1,cr2,cr3,cr4,cr5,halted'
row0='0,80800000,00000000,0000600d,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,80800000,02,4,00000000,00000000,00000000,00,00000000,1'
row0_bad='0,80800000,00000000,0000600e,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,80800000,02,4,00000000,00000000,00000000,00,00000000,1'
row0_run='0,80800000,00000000,0000600d,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,00000000,80800004,02,4,00000000,00000000,00000000,00,00000000,0'

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/trace-check.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "trace/check.sh: $*" >&2
    exit 1
}

make -s -C trace all

# expect_fail NAME PATTERN COMPARE_ARGS...
expect_fail()
{
    name=$1
    pat=$2
    shift 2
    rc=0
    "$compare" "$@" > "$tmp/out" 2> "$tmp/err" || rc=$?
    if [ "$rc" -eq 0 ]; then
        fail "$name: expected failure, got status 0"
    fi
    if ! grep -q "$pat" "$tmp/err"; then
        cat "$tmp/err" >&2
        fail "$name: error did not match '$pat'"
    fi
}

# 1. `trace` without `lockstep=on` is refused with status 2.
cat > "$tmp/until.s" <<'EOF'
.section .text
main:
    li 0x80ff0000 r1
    li 0x4f r0
    sr r0 0x14(r1)
    li 0x4b r0
    sr r0 0x14(r1)
    li 0x600d r0
    hlt
EOF
"$asa" "$tmp/until.s" "$tmp/until.bin" || fail "asa until.s failed"

rc=0
"$qemu" -M "asc2,trace=$tmp/unused.csv" -display none -monitor none -serial none \
    -bios "$tmp/until.bin" > /dev/null 2> "$tmp/err" || rc=$?
[ "$rc" -eq 2 ] || fail "trace without lockstep gave status $rc, expected 2"
grep -q "trace requires lockstep=on" "$tmp/err" ||
    fail "trace without lockstep gave unexpected message"

# 2. End-to-end `until=OK` with `trace={TRACE}` matches `asc_reftrace -u OK`.
"$compare" -s 0 -e until -t 60 -r "$tmp/ref.log" -q "$tmp/qemu.log" \
    -- "$reftrace" -r -n 1000 -u OK "$tmp/until.bin" \
    -- "$qemu" -M "asc2,dirty-ram=on,lockstep=on,max-retired=1000,until=OK,trace={TRACE}" \
       -m 192k -display none -monitor none -serial none -bios "$tmp/until.bin" \
    > "$tmp/out" 2> "$tmp/err" || {
    cat "$tmp/err" >&2
    fail "until=OK comparison failed"
}
grep -q '^rows 6 retired 6$' "$tmp/out" ||
    fail "until=OK gave '$(cat "$tmp/out")', expected 'rows 6 retired 6'"

# 3. `compare` negative checks using synthetic stream emitters.
expect_fail empty-ref "bad asc_reftrace header" \
    -s 0 -e park -- sh -c 'true' -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail empty-qemu "bad qemu header" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'true > "$1"' _ '{TRACE}'

expect_fail header-only "empty trace" \
    -s 0 -e park -- sh -c 'printf "%s\n" "$1"' _ "$hdr" -- sh -c 'printf "%s\n" "$1" > "$2"' _ "$hdr" '{TRACE}'

expect_fail bad-header "bad qemu header" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "bad\n%s\n" "$1" > "$2"' _ "$row0" '{TRACE}'

expect_fail truncated-midline "truncated mid-line" \
    -s 0 -e park -- sh -c 'printf "%s\n%s" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail diff-row0 "first difference at row 0" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"' _ "$hdr" "$row0_bad" '{TRACE}'

expect_fail short-qemu "qemu ended early" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n%s\n" "$1" "$2" "$3"' _ "$hdr" "$row0_run" "$row0" -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"' _ "$hdr" "$row0_run" '{TRACE}'

expect_fail missing-retired "missing 'retired N'" \
    -s 0 -e until -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail unexpected-retired "unexpected 'retired N'" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\nretired 1\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\nretired 1\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail wrong-retired-count "does not equal row count" \
    -s 0 -e until -- sh -c 'printf "%s\n%s\nretired 2\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\nretired 2\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail diff-retired-count "retired count differs" \
    -s 0 -e until -- sh -c 'printf "%s\n%s\nretired 1\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\nretired 2\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail trailing-after-retired "unexpected data after retired" \
    -s 0 -e until -- sh -c 'printf "%s\n%s\nretired 1\nextra\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\nretired 1\n" "$1" "$2" > "$3"' _ "$hdr" "$row0" '{TRACE}'

expect_fail wrong-status "exited with status 1, expected 0" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0" -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"; exit 1' _ "$hdr" "$row0" '{TRACE}'

expect_fail not-parked "expected parked end" \
    -s 0 -e park -- sh -c 'printf "%s\n%s\n" "$1" "$2"' _ "$hdr" "$row0_run" -- sh -c 'printf "%s\n%s\n" "$1" "$2" > "$3"' _ "$hdr" "$row0_run" '{TRACE}'

# 4. Difference after > 64 KB of identical rows (exercises the fast path and fallback).
cat > "$tmp/emit.py" <<'EOF'
import sys
hdr, r0, r1, out_path, flip = sys.argv[1:6]
flip = int(flip)
out = open(out_path, "w") if out_path != "-" else sys.stdout
out.write(hdr + "\n")
for i in range(600):
    row = r1 if i == flip else r0
    out.write(row + "\n")
out.close()
EOF
expect_fail diff-past-64kb "first difference at row 517" \
    -s 0 -e park \
    -- python3 -I "$tmp/emit.py" "$hdr" "$row0_run" "$row0_bad" - -1 \
    -- python3 -I "$tmp/emit.py" "$hdr" "$row0_run" "$row0_bad" '{TRACE}' 517

echo "trace/check.sh: passed"

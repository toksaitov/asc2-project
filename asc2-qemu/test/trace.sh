#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# trace.sh: compares the retirement trace of `qemu-system-alm -M asc2` in
# lockstep mode against `asc_reftrace`, instruction by instruction, over
# pipes without writing a trace to disk:
#
#   sh trace.sh [-l LIST] [GROUP...]
#
# With no arguments, runs the full set:
#   smoke      the short program in trace/ (fault, int, timer, keyboard, hlt)
#   asm        every program of asm.list except the not-applicable group
#   c          every program of ../../asc2-tests/c
#   kernel     Rach2's boot and its seven sessions from kernel-suite
#   linux-mmu  the boot of Linux with the MMU to its prompt
#
# Individual asm groups (asm-user, asm-system, asm-accelerator, asm-devices)
# may also be named. LIST is the manifest of the asm programs, asm.list by
# default. A GROUP that trace.sh does not know, a manifest with a row of a
# group that asm.sh does not know, and an asm group with no programs are
# refused before anything runs, as asm.sh refuses them: each would leave
# programs out of the runs and pass.
#
# The make that owns each tool and image runs before the comparison, so
# that its dependencies decide what to rebuild and no changed source is
# compared in an old image. Scratch goes under ../build/tmp and is removed
# on exit.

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

qemu=../build/obj/qemu-system-alm
asa=../../asc2-assembler/asa
reftrace=../../asc2-tools/reftrace/asc_reftrace
reftrace_8m=../../asc2-tools/reftrace/asc_reftrace_8m
compare=../build/trace/compare

tests_dir=../../asc2-tests
asm_dir=$tests_dir/asm
c_build=$tests_dir/build/c
kernel_dir=$tests_dir/kernel
rach2_build=../../asc2-rach2/build
linux_dir=../../asc2-linux
linux_mmu_dir=$tests_dir/linux-mmu

disk_sectors=4
asm_bound=100000
c_bound=50000000
kernel_bound=100000000
linux_bound=100000000
linux_prompt='# '

if [ $# -eq 0 ]; then
    set -- smoke asm c kernel linux-mmu
fi

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/trace.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "trace.sh: $*" >&2
    exit 1
}

# check_asm_manifest GROUP...: the manifest names every program of the
# directory once, each row is of a group that asm.sh knows, and each GROUP
# has programs, as asm.sh checks them. A misspelled group would keep its
# programs' names and leave them out of every run.
check_asm_manifest()
{
    ls "$asm_dir" | sed -n 's/\.s$//p' | sort > "$tmp/asm.programs"
    grep -v '^#' "$list" | awk 'NF { print $2 }' | sort > "$tmp/asm.listed"
    cmp -s "$tmp/asm.programs" "$tmp/asm.listed" ||
        fail "$list does not name each program of $asm_dir once"
    bad=$(awk '!/^#/ && NF && $1 !~ /^(user|system|accelerator|devices|na)$/ { print NR, $1; exit }' "$list")
    [ -z "$bad" ] || fail "Invalid group in $list on line ${bad%% *}: '${bad#* }'"
    for group in "$@"; do
        awk -v group="$group" '!/^#/ && $1 == group' "$list" | grep -q . ||
            fail "The group '$group' of $list has no programs"
    done
}

# Each GROUP as it was given, before anything runs or is built.
asm_groups=
for arg in "$@"; do
    case $arg in
    smoke|c|kernel|linux-mmu)
        ;;
    asm)
        asm_groups="$asm_groups user system accelerator devices"
        ;;
    asm-user|asm-system|asm-accelerator|asm-devices)
        asm_groups="$asm_groups ${arg#asm-}"
        ;;
    *)
        fail "Invalid group '$arg' (expected smoke, asm, asm-*, c, kernel or linux-mmu)"
        ;;
    esac
done
if [ -n "$asm_groups" ]; then
    check_asm_manifest $asm_groups
fi

[ -x "$qemu" ] || fail "missing $qemu; run make in asc2-qemu first"
make -s -C ../../asc2-assembler all
make -s -C ../../asc2-tools/reftrace asc_reftrace asc_reftrace_8m
make -s -C trace all

runs=0
differences=0
total_rows=0

# run_pair NAME BIN RAM DIRTY BOUND END EXPECTED TIMEOUT INPUT EVENTS REF_DISK REF_DISK_OUT QEMU_DISK UNTIL
#
# Runs `asc_reftrace` (or `asc_reftrace_8m` for 8m) and `qemu-system-alm`
# through `compare` on pipes, recording only the first difference.
run_pair()
{
    name=$1
    bin=$2
    ram=$3
    dirty=$4
    bound=$5
    end_kind=$6
    expected=$7
    tsec=$8
    input=$9
    shift 9
    events=$1
    ref_disk=$2
    ref_disk_out=$3
    qemu_disk=$4
    until_text=$5

    ref_bin=$reftrace
    case $ram in
    8m|8M)
        ref_bin=$reftrace_8m
        ;;
    esac

    # Build the asc_reftrace and qemu-system-alm command lines safely with
    # positional parameters via two scratch arg lists (no eval).
    ref_log="$tmp/$name.ref.log"
    qemu_log="$tmp/$name.qemu.log"
    cmp_out="$tmp/$name.cmp.out"
    cmp_err="$tmp/$name.cmp.err"

    # Build QEMU machine option string.
    mopt="asc2,lockstep=on,max-retired=$bound,trace={TRACE}"
    if [ "$dirty" = on ]; then
        mopt="$mopt,dirty-ram=on"
    fi
    if [ "$input" != - ]; then
        mopt="$mopt,input=$input"
    fi
    if [ "$events" != - ]; then
        mopt="$mopt,events=$events"
    fi
    if [ "$until_text" != - ]; then
        mopt="$mopt,until=$until_text"
    fi

    runs=$((runs + 1))

    # Assemble argv for `compare` without word-splitting `until_text` or paths.
    set -- "$compare" -s "$expected" -e "$end_kind" -t "$tsec" \
        -r "$ref_log" -q "$qemu_log" -- "$ref_bin" -n "$bound"
    if [ "$dirty" = on ]; then
        set -- "$@" -r
    fi
    if [ "$input" != - ]; then
        set -- "$@" -i "$input"
    fi
    if [ "$events" != - ]; then
        set -- "$@" -e "$events"
    fi
    if [ "$ref_disk" != - ]; then
        set -- "$@" -d "$ref_disk"
    fi
    if [ "$ref_disk_out" != - ]; then
        set -- "$@" -s "$ref_disk_out"
    fi
    if [ "$until_text" != - ]; then
        set -- "$@" -u "$until_text"
    fi
    set -- "$@" "$bin" -- \
        "$qemu" -M "$mopt" -m "$ram" -display none -monitor none -serial none
    if [ "$qemu_disk" != - ]; then
        set -- "$@" -drive "file=$qemu_disk,format=raw"
    fi
    set -- "$@" -bios "$bin"

    rc=0
    "$@" > "$cmp_out" 2> "$cmp_err" || rc=$?

    if [ "$rc" -ne 0 ]; then
        echo "trace.sh: $name: FAILED"
        cat "$cmp_err" >&2
        if [ -s "$ref_log" ]; then
            echo "  asc_reftrace stderr:" >&2
            sed 's/^/    /' "$ref_log" >&2
        fi
        if [ -s "$qemu_log" ]; then
            echo "  qemu stderr:" >&2
            sed 's/^/    /' "$qemu_log" >&2
        fi
        differences=$((differences + 1))
        return 0
    fi

    row_count=$(awk '{ print $2 }' "$cmp_out")
    total_rows=$((total_rows + row_count))
    if [ "$end_kind" = until ]; then
        ret_count=$(awk '{ print $4 }' "$cmp_out")
        echo "trace.sh: $name: passed ($row_count rows, retired $ret_count)"
    else
        echo "trace.sh: $name: passed ($row_count rows)"
    fi
}

run_smoke()
{
    "$asa" trace/smoke.s "$tmp/smoke.bin" || fail "smoke: asa failed"
    run_pair smoke "$tmp/smoke.bin" 192k on "$asm_bound" park 0 300 \
        - trace/smoke.events - - - -
}

run_asm_group()
{
    group=$1
    grep -v '^#' "$list" | awk -v g="$group" '$1 == g' > "$tmp/asm.$group"
    while read -r _ prog ram end input disk events _; do
        in_path=-
        ev_path=-
        ref_disk=-
        qemu_disk=-
        [ "$input" = - ] || in_path="$asm_dir/$input"
        [ "$events" = - ] || ev_path="$asm_dir/$events"
        if [ "$disk" != - ]; then
            cp "$asm_dir/$disk" "$tmp/asm_$prog.ref.img"
            dd if=/dev/zero bs=4096 count=$disk_sectors >> "$tmp/asm_$prog.ref.img" 2> /dev/null
            cp "$tmp/asm_$prog.ref.img" "$tmp/asm_$prog.qemu.img"
            ref_disk="$tmp/asm_$prog.ref.img"
            qemu_disk="$tmp/asm_$prog.qemu.img"
        fi
        case $end in
        park) expected=0 ;;
        dfault) expected=3 ;;
        *) fail "asm/$prog: invalid end '$end'" ;;
        esac

        "$asa" "$asm_dir/$prog.s" "$tmp/asm_$prog.bin" || fail "asm/$prog: asa failed"
        run_pair "asm_$prog" "$tmp/asm_$prog.bin" "$ram" on "$asm_bound" \
            "$end" "$expected" 300 "$in_path" "$ev_path" "$ref_disk" - "$qemu_disk" -
    done < "$tmp/asm.$group"
}

run_c()
{
    # c-suite builds every test anew and checks it in asc_reftrace.
    make -C "$tests_dir" c-suite > "$tmp/c-build.log" 2>&1 || {
        tail -40 "$tmp/c-build.log" >&2
        fail "failed to build c-suite"
    }
    c_tests=$(make -s -C "$tests_dir" print-c-tests)
    [ -n "$c_tests" ] || fail "c: the suite names no tests"
    for t in $c_tests; do
        run_pair "c_$t" "$c_build/$t.bin" 192k on "$c_bound" park 0 600 \
            - - - - - -
    done
}

run_kernel()
{
    kernel_bin="$rach2_build/rach2.bin"
    kernel_disk="$rach2_build/tests/disk.img"
    showcase_disk="$rach2_build/system.img"
    make -C "$tests_dir" rach2 > "$tmp/rach2-build.log" 2>&1 || {
        tail -40 "$tmp/rach2-build.log" >&2
        fail "failed to build rach2"
    }

    # 1. shell: each machine gets its own copy of the starting disk and saves it.
    cp "$kernel_disk" "$tmp/kernel_shell.ref.img"
    cp "$kernel_disk" "$tmp/kernel_shell.qemu.img"
    run_pair kernel_shell "$kernel_bin" 192k on "$kernel_bound" park 0 1800 \
        "$kernel_dir/shell.in" - \
        "$tmp/kernel_shell.ref.img" "$tmp/kernel_shell.ref.saved.img" \
        "$tmp/kernel_shell.qemu.img" -

    # 2. again: second boot, each machine taking only its own saved disk; exits 1.
    if [ -f "$tmp/kernel_shell.ref.saved.img" ]; then
        cp "$tmp/kernel_shell.ref.saved.img" "$tmp/kernel_again.ref.img"
        cp "$tmp/kernel_shell.qemu.img" "$tmp/kernel_again.qemu.img"
        run_pair kernel_again "$kernel_bin" 192k on "$kernel_bound" park 1 1800 \
            "$kernel_dir/again.in" - \
            "$tmp/kernel_again.ref.img" - "$tmp/kernel_again.qemu.img" -
    else
        echo "trace.sh: kernel_again: FAILED (no saved disk from kernel_shell)"
        differences=$((differences + 1))
    fi

    # 3-7. tests, edit, screen, showcase, tour.
    for entry in \
        "tests:$kernel_disk:$kernel_dir/tests.in:-" \
        "edit:$kernel_disk:$kernel_dir/edit.in:-" \
        "screen:$kernel_disk:$kernel_dir/screen.in:$kernel_dir/screen.events" \
        "showcase:$showcase_disk:$kernel_dir/showcase.in:$kernel_dir/showcase.events" \
        "tour:$showcase_disk:$kernel_dir/tour.in:-"
    do
        sess=${entry%%:*}
        rest=${entry#*:}
        src_disk=${rest%%:*}
        rest=${rest#*:}
        in_file=${rest%%:*}
        ev_file=${rest#*:}

        cp "$src_disk" "$tmp/kernel_$sess.ref.img"
        cp "$src_disk" "$tmp/kernel_$sess.qemu.img"
        run_pair "kernel_$sess" "$kernel_bin" 192k on "$kernel_bound" park 0 1800 \
            "$in_file" "$ev_file" \
            "$tmp/kernel_$sess.ref.img" - "$tmp/kernel_$sess.qemu.img" -
    done
}

run_linux_mmu()
{
    loader="$linux_dir/boot/build/loader.bin"
    mkdir -p "$tmp/linux-mmu"
    make -C "$linux_mmu_dir" TMP="$tmp/linux-mmu" "$tmp/linux-mmu/disk.img" \
        > "$tmp/linux-build.log" 2>&1 || {
        tail -40 "$tmp/linux-build.log" >&2
        fail "failed to build linux-mmu disk"
    }
    cp "$tmp/linux-mmu/disk.img" "$tmp/linux_mmu.ref.img"
    cp "$tmp/linux-mmu/disk.img" "$tmp/linux_mmu.qemu.img"
    run_pair linux_mmu "$loader" 8m off "$linux_bound" until 0 3600 \
        - - "$tmp/linux_mmu.ref.img" - "$tmp/linux_mmu.qemu.img" "$linux_prompt"
}

for arg in "$@"; do
    case $arg in
    smoke)
        run_smoke
        ;;
    asm)
        for g in user system accelerator devices; do
            run_asm_group "$g"
        done
        ;;
    asm-*)
        run_asm_group "${arg#asm-}"
        ;;
    c)
        run_c
        ;;
    kernel)
        run_kernel
        ;;
    linux-mmu)
        run_linux_mmu
        ;;
    esac
done

if [ -n "$asm_groups" ]; then
    grep -v '^#' "$list" | awk '$1 == "na"' | while read -r _ prog reason; do
        echo "trace.sh: not applicable: $prog: $reason"
    done
fi

echo "trace.sh: $runs runs, $total_rows rows, $differences differences"
[ "$differences" -eq 0 ]

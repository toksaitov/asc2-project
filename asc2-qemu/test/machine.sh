#!/bin/sh
# machine.sh: a check of the machine `qemu-system-alm -M asc2`, named by the
# first argument:
#
#   image      load.s loaded with -S: its text in the boot ROM, its data at
#              0x00001000, the high page zero up to 0xfffff3ff and nothing
#              at 0xfffff400, and the reset state of the CPU
#   dirty-ram  dirty-ram=on: the data of load.s kept, the rest of RAM 0xff
#   ram-size   -m of 8 KB to 8 MB in steps of 4 KB taken exactly, any other
#              refused; another machine still rounds -m up to 8 KB
#   bad-image  an image with a bad header or sizes out of range refused
#   debug      the registers, memory, reset and end of a run through the
#              debug port, by debug.py, in normal and in lockstep mode: a
#              write that reaches the boot ROM is refused whole, a read of
#              the console's data in physical mode is refused and leaves
#              the byte of the input for the program, a write of it prints
#              nothing, a second continue stops again, and a detach after
#              the end exits with the run's status
#   bound      a hlt at the bound of max-retired=1 ends the run as a park,
#              with the status and end row of asc_reftrace -n 1; an
#              invalid word, a hlt, a li, a load that faults or an int
#              after the bound's instruction ends it with 4, undone, as
#              there, and so does a bound in the middle of a loop's block
#              that QEMU has run since long before; at each end a debugger
#              reads the registers of the end row, cr2 among them
#   until      until.s, which prints the text of until=ok and runs on, ends
#              the run with 0 and the end row of asc_reftrace -u ok
#   end-file   the end file of a run that retired nothing is empty, that of
#              a double fault after one instruction holds the instruction's
#              row in both modes, and an end file that cannot be written
#              ends the run with 2
#   hlt-irq    hlt-irq.s, in lockstep, where the timer requests in the step
#              of a hlt, takes the interrupt at that boundary and parks
#              with the status and end row of asc_reftrace
#   hlt-key    hlt-key.s, in normal and in lockstep mode, where the timer is
#              masked and a recorded key is due on the retiring hlt, wakes
#              on that key and parks with the status and end row of
#              asc_reftrace
#   last-step  in lockstep, a button event due on a parking hlt reaches the
#              bridge, and a timer expiry on the last byte of until, or on
#              the instruction at the bound of max-retired, enters the
#              handler before the debugger stops
#   freeze-props  QOM refuses changes to `until` and `prompt` after startup
#   max-event  an event at UINT64_MAX does not disable a finite max-retired
#   kbd-pause  Pause pressed and released through QEMU's input layer sends
#              its eight-byte set-2 make sequence and no break sequence,
#              with a clock that counts instructions
#   smoke      smoke.s, run in normal and in lockstep mode, prints the
#              string of its data on the console and parks with 0x600d
#   linux-mmu  the stand-in firmware of the memory code of the Linux port,
#              which `make mmu-check` of ../../asc2-linux builds, prints
#              its test/mmu/checks.expect in 8 MB of RAM, in both modes
#
# The checks from image to debug run no guest code but what the debugger
# continues. The scratch is a directory of ../build/tmp, removed on every
# exit.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

check=${1:?Usage: machine.sh image|dirty-ram|ram-size|bad-image|debug|bound|until|end-file|hlt-irq|hlt-key|last-step|freeze-props|max-event|kbd-pause|smoke|linux-mmu}
qemu=../build/obj/qemu-system-alm
asa=../../asc2-assembler/asa
reftrace=../../asc2-tools/reftrace/asc_reftrace

mkdir -p ../build/tmp
tmp=$(mktemp -d "$(cd ../build/tmp && pwd)/machine.XXXXXX")
pid=
trap 'if [ -n "$pid" ]; then kill "$pid" 2> /dev/null || :; fi; rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "machine.sh: $check: $*" >&2
    exit 1
}

# monitor OPTIONS: run the machine stopped before its first instruction,
# give its monitor the commands of standard input and `quit`, and leave
# the words that `xp` printed in $tmp/words and its other lines in
# $tmp/monitor
monitor()
{
    { cat; echo quit; } | "$qemu" -M asc2 -S -display none -monitor stdio \
        "$@" > "$tmp/out" 2>&1 || fail "qemu-system-alm $* failed"
    tr -d '\r' < "$tmp/out" > "$tmp/monitor"
    sed -n 's/^[0-9a-f]*: \(0x\)/\1/p' "$tmp/monitor" | tr ' ' '\n' > "$tmp/words"
}

# expect WORDS: the words that `xp` printed are WORDS
expect()
{
    for word in "$@"; do
        echo "$word"
    done > "$tmp/expected"
    cmp -s "$tmp/expected" "$tmp/words" ||
        fail "the memory holds $(echo $(cat "$tmp/words")), not $*"
}

# console IMAGE RAM BOUND EXPECTED: IMAGE runs in normal and in lockstep
# mode with RAM and `max-retired` BOUND, ends with status 0, and its
# console prints the file EXPECTED
console()
{
    for mode in off on; do
        "$qemu" -M "asc2,dirty-ram=on,lockstep=$mode,max-retired=$3" \
            -m "$2" -display none -monitor none \
            -serial "file:$tmp/console.$mode" -bios "$1" \
            < /dev/null > "$tmp/out" 2>&1 ||
            fail "lockstep=$mode: qemu-system-alm failed: $(cat "$tmp/out")"
        cmp -s "$4" "$tmp/console.$mode" ||
            fail "lockstep=$mode: the console differs from $4"
    done
}

# image_words OFFSET SIZE: the words of SIZE bytes of the image from OFFSET,
# the last one padded with zeros
image_words()
{
    od -An -v -tx4 -j "$1" -N "$2" "$tmp/load.bin" | tr -s ' ' '\n' |
        sed -n 's/^/0x/p' | grep -v '^0x$'
}

# refused STATUS MESSAGE OPTIONS: the machine refuses OPTIONS with STATUS
# and MESSAGE
refused()
{
    status=$1 message=$2
    shift 2
    rc=0
    echo quit | "$qemu" -M asc2 -S -display none -monitor stdio "$@" \
        > "$tmp/out" 2>&1 || rc=$?
    [ "$rc" = "$status" ] || fail "$* gave status $rc, not $status"
    grep -q "$message" "$tmp/out" || fail "$* did not say '$message'"
}

# ram_size OPTIONS: the bytes of RAM that the monitor gives for OPTIONS
ram_size()
{
    printf 'info memory_size_summary\nquit\n' |
        "$qemu" -S -display none -monitor stdio "$@" > "$tmp/out" 2>&1 ||
        fail "qemu-system-alm $* failed"
    tr -d '\r' < "$tmp/out" | sed -n 's/^base memory: //p'
}

# reference NAME OPTIONS: the run of asc_reftrace OPTIONS on $tmp/NAME.bin,
# its status in $ref_status and its last row, if any, in $tmp/NAME.ref; the
# line `retired N` that -u adds after the rows is not a row
reference()
{
    name=$1
    shift
    ref_status=0
    "$reftrace" "$@" "$tmp/$name.bin" > "$tmp/$name.trace" 2> /dev/null ||
        ref_status=$?
    sed -e 1d -e '/^retired /d' "$tmp/$name.trace" | tail -n 1 > "$tmp/$name.ref"
}

# image NAME LINE...: $tmp/NAME.bin, the image of a text of the LINEs,
# instructions and labels
image()
{
    name=$1
    shift
    { echo '.section .text'
      echo 'main:'
      for line in "$@"; do
          case $line in
          *:) echo "$line" ;;
          *) echo "    $line" ;;
          esac
      done; } > "$tmp/$name.s"
    "$asa" "$tmp/$name.s" "$tmp/$name.bin" > /dev/null ||
        fail "asa $name.s failed"
}

# ends NAME STATUS OPTIONS: QEMU runs $tmp/NAME.bin with -M asc2,OPTIONS
# in normal and in lockstep mode, ends with STATUS, and its end file holds
# the row of $tmp/NAME.ref
ends()
{
    name=$1 status=$2 options=$3
    for mode in off on; do
        rc=0
        timeout 60 "$qemu" -M "asc2,lockstep=$mode,end-file=$tmp/$name.$mode.end$options" \
            -m 64k -display none -bios "$tmp/$name.bin" \
            > "$tmp/out" 2>&1 || rc=$?
        [ "$rc" = "$status" ] ||
            fail "$name, lockstep=$mode: status $rc, not $status: $(cat "$tmp/out")"
        cmp -s "$tmp/$name.ref" "$tmp/$name.$mode.end" ||
            fail "$name, lockstep=$mode: the end row is '$(cat "$tmp/$name.$mode.end")', not '$(cat "$tmp/$name.ref")'"
    done
}

# stops NAME STATUS OPTIONS: as `ends`, and again with a debugger, for
# which the machine stops at the end of the run: there the debugger reads
# the registers r0 to cr5 of the row of $tmp/NAME.ref, and its detach ends
# QEMU with STATUS
stops()
{
    name=$1 status=$2 options=$3
    ends "$name" "$status" "$options"
    cut -d, -f4-23 "$tmp/$name.ref" > "$tmp/$name.regs"
    for mode in off on; do
        rm -f "$tmp/gdb"
        "$qemu" -M "asc2,lockstep=$mode$options" -S -display none \
            -monitor none -m 64k -bios "$tmp/$name.bin" \
            -chardev socket,id=gdb,path="$tmp/gdb",server=on,wait=off \
            -gdb chardev:gdb > "$tmp/out" 2>&1 &
        pid=$!
        python3 -I debug.py -r "$tmp/gdb" > "$tmp/$name.$mode.regs" ||
            fail "$name, lockstep=$mode: $(cat "$tmp/out")"
        rc=0
        wait "$pid" || rc=$?
        pid=
        [ "$rc" = "$status" ] ||
            fail "$name, lockstep=$mode: status $rc after the detach, not $status: $(cat "$tmp/out")"
        cmp -s "$tmp/$name.regs" "$tmp/$name.$mode.regs" ||
            fail "$name, lockstep=$mode: the debugger reads '$(cat "$tmp/$name.$mode.regs")', not '$(cat "$tmp/$name.regs")'"
    done
}

"$asa" load.s "$tmp/load.bin" > /dev/null || fail "asa load.s failed"
set -- $(od -An -tu4 -j 4 -N 8 "$tmp/load.bin")
data_size=$1 text_size=$2
data_words=$(((data_size + 3) / 4))
text_words=$((text_size / 4))

case $check in
image)
    monitor -m 64k -bios "$tmp/load.bin" <<EOF
xp /${text_words}wx 0x00800000
xp /${data_words}wx 0x00001000
xp /4wx 0xfffff000
xp /1wx 0xfffff3fc
xp /1wx 0xfffff400
info registers
EOF
    expect $(image_words 12 "$text_size") \
           $(image_words $((12 + text_size)) "$data_size") \
           0x00000000 0x00000000 0x00000000 0x00000000 0x00000000
    grep -q '^fffff400: Cannot access memory$' "$tmp/monitor" ||
        fail "0xfffff400, past the high page, is not refused"
    for line in '  ip: 0x80800000' '  flags: 000010, 0x02' \
                '  cr0: 000100, 0x04 (control)' '  cr8: 0 (debug lock)' \
                '  w0: 0x00000000  x0: 0x00000000' \
                '  w2: 0x00000000  x2: 0x00000000'; do
        grep -qx "$line" "$tmp/monitor" ||
            fail "info registers does not show '$line'"
    done
    ;;
dirty-ram)
    # The last word of the data holds its zero byte and three bytes 0xff.
    monitor -M asc2,dirty-ram=on -m 64k -bios "$tmp/load.bin" <<EOF
xp /2wx 0x00000000
xp /3wx 0x00001000
xp /2wx 0x0000fff8
EOF
    expect 0xffffffff 0xffffffff 0x44434241 0x61746164 0xffffff00 \
           0xffffffff 0xffffffff
    ;;
ram-size)
    for size in 8k 12k 4092k 8m; do
        echo | monitor -m "$size" -bios "$tmp/load.bin"
    done
    size=$(ram_size -M asc2 -m 12k -bios "$tmp/load.bin")
    [ "$size" = 12288 ] || fail "-M asc2 -m 12k gave $size bytes of RAM"
    size=$(ram_size -M none -m 12k)
    [ "$size" = 16384 ] || fail "-M none -m 12k gave $size bytes, not 16384"
    for size in 4k 10k 8196k 12m; do
        refused 2 "multiple of 4 KB, from 8 KB to 8 MB" \
            -m "$size" -bios "$tmp/load.bin"
    done
    ;;
bad-image)
    # The header is the magic 0x61736232, the data's size and the text's.
    head -c 8 "$tmp/load.bin" > "$tmp/short.bin"
    refused 2 "Failed to read the header" -bios "$tmp/short.bin"
    { printf 'xxxx'; tail -c +5 "$tmp/load.bin"; } > "$tmp/magic.bin"
    refused 2 "incorrect magic number" -bios "$tmp/magic.bin"
    printf '2bsa\000\000\000\000\000\000\000\001' > "$tmp/text.bin"
    refused 2 "text section .* is too big" -bios "$tmp/text.bin"
    printf '2bsa\001\020\000\000\000\000\000\000' > "$tmp/data.bin"
    refused 2 "data section .* is too big" -m 8k -bios "$tmp/data.bin"
    head -c 40 "$tmp/load.bin" > "$tmp/end.bin"
    refused 2 "bigger than the file itself" -bios "$tmp/end.bin"
    refused 2 "Failed to open" -bios "$tmp/none.bin"
    ;;
debug)
    park=$(printf '%08x' $((0x80800000 + text_size - 4)))
    # The one byte of the console's input, which debug.py expects in r4.
    printf Z > "$tmp/input"
    # 8 MB of RAM, which end where the boot ROM begins.
    for mode in off on; do
        rm -f "$tmp/gdb"
        "$qemu" -M "asc2,lockstep=$mode,input=$tmp/input" -S -display none \
            -monitor none -m 8m -bios "$tmp/load.bin" \
            -serial "file:$tmp/console.$mode" \
            -chardev socket,id=gdb,path="$tmp/gdb",server=on,wait=off \
            -gdb chardev:gdb > "$tmp/out" 2>&1 &
        pid=$!
        python3 -I debug.py "$tmp/gdb" "$park" "$tmp/console.$mode" ||
            fail "lockstep=$mode: $(cat "$tmp/out")"
        # debug.py detaches after a run that ends with the failure status.
        rc=0
        wait "$pid" || rc=$?
        pid=
        [ "$rc" = 1 ] ||
            fail "lockstep=$mode: status $rc after the detach, not 1: $(cat "$tmp/out")"
    done
    ;;
bound)
    # One hlt, which parks the CPU with 0 in r0: a failure, 1, at the bound.
    printf '2bsa\000\000\000\000\004\000\000\000\000\000\000\000' \
        > "$tmp/hlt.bin"
    reference hlt -n 1
    [ "$ref_status" = 1 ] || fail "asc_reftrace -n 1 gave $ref_status, not 1"
    stops hlt 1 ,max-retired=1
    # `li 0x12 r1`, the one instruction of the bound, then an invalid word,
    # a hlt, a li of r2, a load from 0x12, which is not a multiple of 4 and
    # whose fault would write cr2, or an int, which would enter its handler:
    # in a block of QEMU with the li, none may come.
    printf '2bsa\000\000\000\000\010\000\000\000\220\001\022\000\377\377\377\377' \
        > "$tmp/fault.bin"
    printf '2bsa\000\000\000\000\010\000\000\000\220\001\022\000\000\000\000\000' \
        > "$tmp/late.bin"
    image twice 'li 0x12 r1' 'li 0x34 r2' hlt
    image load 'li 0x12 r1' 'lr 0(r1) r2'
    image int 'li 0x12 r1' 'int 0x5'
    for name in fault late twice load int; do
        reference $name -n 1
        [ "$ref_status" = 4 ] ||
            fail "asc_reftrace -n 1 gave $ref_status for $name, not 4"
        stops $name 4 ,max-retired=1
    done
    # A loop of four instructions, whose block QEMU translates at its first
    # turn and runs from then on; the bound comes after the second add of
    # the 251st turn.
    image loop _next: 'add 0x1 r1' 'add 0x1 r2' 'add 0x1 r3' 'jmp _next'
    reference loop -n 1002
    [ "$ref_status" = 4 ] ||
        fail "asc_reftrace -n 1002 gave $ref_status for loop, not 4"
    stops loop 4 ,max-retired=1002
    ;;
until)
    "$asa" until.s "$tmp/until.bin" > /dev/null || fail "asa until.s failed"
    reference until -u ok
    [ "$ref_status" = 0 ] || fail "asc_reftrace -u ok gave $ref_status, not 0"
    ends until 0 ,until=ok
    ;;
end-file)
    # A first word that double faults, so nothing retires.
    printf '2bsa\000\000\000\000\004\000\000\000\377\377\377\377' \
        > "$tmp/none.bin"
    reference none -r
    [ "$ref_status" = 3 ] || fail "asc_reftrace -r gave $ref_status, not 3"
    [ ! -s "$tmp/none.ref" ] || fail "asc_reftrace retired an instruction"
    ends none 3 ,dirty-ram=on
    # `li 0x12 r1`, then a word that double faults.
    printf '2bsa\000\000\000\000\010\000\000\000\220\001\022\000\377\377\377\377' \
        > "$tmp/one.bin"
    reference one -r
    [ "$ref_status" = 3 ] || fail "asc_reftrace -r gave $ref_status, not 3"
    [ -s "$tmp/one.ref" ] || fail "asc_reftrace retired no instruction"
    ends one 3 ,dirty-ram=on
    # An end file that cannot be opened, and one that cannot be written.
    for file in "$tmp/none/park.end" /dev/full; do
        rc=0
        "$qemu" -M "asc2,end-file=$file" -m 64k -display none \
            -bios "$tmp/load.bin" > "$tmp/out" 2>&1 || rc=$?
        [ "$rc" = 2 ] || fail "end-file=$file: status $rc, not 2"
        grep -q "Failed to .* the end file" "$tmp/out" ||
            fail "end-file=$file: no message: $(cat "$tmp/out")"
    done
    ;;
hlt-irq)
    # In lockstep alone: outside it the timer keeps the time of the board.
    "$asa" hlt-irq.s "$tmp/hlt-irq.bin" > /dev/null ||
        fail "asa hlt-irq.s failed"
    reference hlt-irq
    [ "$ref_status" = 0 ] || fail "asc_reftrace gave $ref_status, not 0"
    rc=0
    timeout 60 "$qemu" -M "asc2,lockstep=on,max-retired=100000,end-file=$tmp/hlt-irq.end" \
        -m 64k -display none -bios "$tmp/hlt-irq.bin" > "$tmp/out" 2>&1 ||
        rc=$?
    [ "$rc" = 0 ] || fail "status $rc, not 0: $(cat "$tmp/out")"
    cmp -s "$tmp/hlt-irq.ref" "$tmp/hlt-irq.end" ||
        fail "the end row is '$(cat "$tmp/hlt-irq.end")', not '$(cat "$tmp/hlt-irq.ref")'"
    ;;
hlt-key)
    "$asa" hlt-key.s "$tmp/hlt-key.bin" > /dev/null ||
        fail "asa hlt-key.s failed"
    # Order 15 is the retiring `hlt` after `sti` and `nop`.
    echo "15,0x1c" > "$tmp/hlt-key.events"
    reference hlt-key -e "$tmp/hlt-key.events"
    [ "$ref_status" = 0 ] || fail "asc_reftrace gave $ref_status, not 0"
    for mode in off on; do
        rc=0
        timeout 15 "$qemu" \
            -M "asc2,lockstep=$mode,events=$tmp/hlt-key.events,max-retired=100000,end-file=$tmp/hlt-key.$mode.end" \
            -m 64k -display none -monitor none -bios "$tmp/hlt-key.bin" \
            < /dev/null > "$tmp/out" 2>&1 || rc=$?
        [ "$rc" = 0 ] ||
            fail "lockstep=$mode: status $rc, not 0: $(cat "$tmp/out")"
        cmp -s "$tmp/hlt-key.ref" "$tmp/hlt-key.$mode.end" ||
            fail "lockstep=$mode: the end row is '$(cat "$tmp/hlt-key.$mode.end")', not '$(cat "$tmp/hlt-key.ref")'"
    done
    ;;
last-step)
    # Part 1: button-down event due on the parking `hlt` (order 1).
    printf '.section .text\nmain:\n    li 0x600d r0\n    hlt\n' > "$tmp/park.s"
    "$asa" "$tmp/park.s" "$tmp/park.bin" > /dev/null || fail "asa park.s failed"
    echo "1,down" > "$tmp/park.events"
    rm -f "$tmp/gdb"
    "$qemu" -M "asc2,lockstep=on,events=$tmp/park.events" -S -display none \
        -monitor none -m 64k -bios "$tmp/park.bin" \
        -chardev socket,id=gdb,path="$tmp/gdb",server=on,wait=off \
        -gdb chardev:gdb > "$tmp/out" 2>&1 &
    pid=$!
    python3 -I last-step.py button "$tmp/gdb" ||
        fail "button: $(cat "$tmp/out")"
    wait "$pid" || fail "button: qemu-system-alm failed: $(cat "$tmp/out")"
    pid=

    # Part 2: timer expiry coinciding with the last byte of `until=ok`.
    "$asa" until-irq.s "$tmp/until-irq.bin" > /dev/null ||
        fail "asa until-irq.s failed"
    reference until-irq -u ok
    [ "$ref_status" = 0 ] || fail "asc_reftrace -u ok gave $ref_status, not 0"
    rm -f "$tmp/gdb"
    "$qemu" -M "asc2,lockstep=on,until=ok,end-file=$tmp/until-irq.end" -S \
        -display none -monitor none -m 64k -bios "$tmp/until-irq.bin" \
        -chardev socket,id=gdb,path="$tmp/gdb",server=on,wait=off \
        -gdb chardev:gdb > "$tmp/out" 2>&1 &
    pid=$!
    python3 -I last-step.py until-irq "$tmp/gdb" ||
        fail "until-irq: $(cat "$tmp/out")"
    wait "$pid" || fail "until-irq: qemu-system-alm failed: $(cat "$tmp/out")"
    pid=
    cmp -s "$tmp/until-irq.ref" "$tmp/until-irq.end" ||
        fail "until-irq: the end row is '$(cat "$tmp/until-irq.end")', not '$(cat "$tmp/until-irq.ref")'"

    # Part 3: the same expiry with `until` unset and the bound of
    # `max-retired` on the store, where the run ends with 4.
    retired=$(sed -n 's/^retired //p' "$tmp/until-irq.trace")
    reference until-irq -n "$retired"
    [ "$ref_status" = 4 ] ||
        fail "asc_reftrace -n $retired gave $ref_status, not 4"
    rm -f "$tmp/gdb"
    "$qemu" -M "asc2,lockstep=on,max-retired=$retired,end-file=$tmp/bound-irq.end" \
        -S -display none -monitor none -m 64k -bios "$tmp/until-irq.bin" \
        -chardev socket,id=gdb,path="$tmp/gdb",server=on,wait=off \
        -gdb chardev:gdb > "$tmp/out" 2>&1 &
    pid=$!
    python3 -I last-step.py bound-irq "$tmp/gdb" ||
        fail "bound-irq: $(cat "$tmp/out")"
    rc=0
    wait "$pid" || rc=$?
    pid=
    [ "$rc" = 4 ] ||
        fail "bound-irq: status $rc after the detach, not 4: $(cat "$tmp/out")"
    cmp -s "$tmp/until-irq.ref" "$tmp/bound-irq.end" ||
        fail "bound-irq: the end row is '$(cat "$tmp/bound-irq.end")', not '$(cat "$tmp/until-irq.ref")'"
    ;;
freeze-props)
    for pair in "hello:world" ":"; do
        until_val=${pair%%:*}
        prompt_val=${pair#*:}
        opts=asc2
        [ -z "$until_val" ] || opts="$opts,until=$until_val"
        [ -z "$prompt_val" ] || opts="$opts,prompt=$prompt_val"
        rm -f "$tmp/qmp"
        "$qemu" -M "$opts" -S -display none -monitor none -m 64k \
            -bios "$tmp/load.bin" \
            -qmp "unix:$tmp/qmp,server=on,wait=off" > "$tmp/out" 2>&1 &
        pid=$!
        python3 -I freeze-props.py "$tmp/qmp" "$until_val" "$prompt_val" ||
            fail "$opts: $(cat "$tmp/out")"
        wait "$pid" || fail "$opts: qemu-system-alm failed: $(cat "$tmp/out")"
        pid=
    done
    ;;
max-event)
    printf '.section .text\nmain:\n    jmp main\n' > "$tmp/loop.s"
    "$asa" "$tmp/loop.s" "$tmp/loop.bin" > /dev/null || fail "asa loop.s failed"
    for order in 18446744073709551615 18446744073709551614; do
        echo "$order,0x1c" > "$tmp/max.events"
        reference loop -n 10 -e "$tmp/max.events"
        [ "$ref_status" = 4 ] ||
            fail "order=$order: asc_reftrace -n 10 gave $ref_status, not 4"
        for mode in off on; do
            rc=0
            timeout 15 "$qemu" \
                -M "asc2,lockstep=$mode,max-retired=10,events=$tmp/max.events" \
                -m 64k -display none -monitor none -bios "$tmp/loop.bin" \
                < /dev/null > "$tmp/out" 2>&1 || rc=$?
            [ "$rc" = 4 ] ||
                fail "order=$order, lockstep=$mode: status $rc, not 4: $(cat "$tmp/out")"
        done
    done
    ;;
kbd-pause)
    "$asa" kbd-pause.s "$tmp/kbd-pause.bin" > /dev/null ||
        fail "asa kbd-pause.s failed"
    # The clock counts instructions, 1 ns each, and skips a hlt to the next
    # timer, so the handler reads each byte long before the next one ends
    # on the wire, whenever the host runs QEMU's threads.
    rm -f "$tmp/qmp" "$tmp/con"
    timeout 15 "$qemu" -M "asc2,lockstep=off,max-retired=0" \
        -icount shift=0,sleep=off -S -display none -monitor none -m 64k \
        -serial "file:$tmp/con" -bios "$tmp/kbd-pause.bin" \
        -qmp "unix:$tmp/qmp,server=on,wait=off" > "$tmp/out" 2>&1 &
    pid=$!
    python3 -I kbd-pause.py "$tmp/qmp" ||
        fail "kbd-pause.py failed: $(cat "$tmp/out")"
    rc=0
    wait "$pid" || rc=$?
    pid=
    [ "$rc" = 0 ] || fail "status $rc, not 0: $(cat "$tmp/out")"
    got=$(cat "$tmp/con")
    want="e1 14 77 e1 f0 14 f0 77 1c"
    [ "$got" = "$want" ] ||
        fail "console printed '$got', expected '$want'"
    ;;
smoke)
    "$asa" smoke.s "$tmp/smoke.bin" > /dev/null || fail "asa smoke.s failed"
    echo "smoke: the text has read the data" > "$tmp/expected"
    console "$tmp/smoke.bin" 64k 100000 "$tmp/expected"
    ;;
linux-mmu)
    image=../../asc2-linux/build/test/mmu/mmu.bin
    [ -f "$image" ] || fail "no $image: run make mmu-check in asc2-linux"
    # The bound is MMU_MAX_RETIRED of ../../asc2-linux/Makefile.
    console "$image" 8m 10000000 ../../asc2-linux/test/mmu/checks.expect
    ;;
*)
    fail "no such check"
    ;;
esac
echo "machine.sh: $check: passed"

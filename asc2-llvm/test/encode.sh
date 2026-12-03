#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# encode.sh: check that `llvm-mc` encodes every instruction of Alm as `asa`
# does.
#
# Usage: encode.sh
#
# The lines are made from the tables of `asc2-emulated/asc.h`: for every row
# of `INST_ENC_TABLE`, a line for each register that an operand can name and
# for the smallest, the largest and a middle value of each number. Both
# assemblers read the same lines, and the bytes of each line must be equal.
# The lines that `asa` refuses, a number one past its range among them, must
# be refused by `llvm-mc` too. What `llvm-mc` prints for a line is the line
# in the syntax of `asa` again, so `asa` reads the printed lines as well and
# must give the same bytes once more.
#
# A jump to a label is the one exception. `asa` takes only a label there and
# `llvm-mc` only a number so far, the distance in bytes. So `asa` gets a
# program with the label at the distance, and `llvm-mc` the distance.
#
# The script needs `make` in `asc2-llvm` first; it builds `asa` itself. It
# prints the numbers of lines checked and of differences, and its exit status
# is zero when there is no difference.

dir=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$dir/../.." && pwd)
asa=$top/asc2-assembler/asa
mc=$top/asc2-llvm/build/bin/llvm-mc
tmp=$top/asc2-llvm/build/tmp/encode.$$

if [ ! -x "$mc" ]; then
    echo "encode: $mc is not built: run make in asc2-llvm" >&2
    exit 1
fi
make -s -C "$top/asc2-assembler" || exit 1

trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
mkdir -p "$tmp" || exit 1

# The lines, from the tables of asc.h:
#
#     one.s     lines of one instruction word
#     two.s     `li` with a number of 32 bits, which is two words
#     refused.s lines that neither assembler takes
#     jumps     for each jump to a label, the mnemonic, the distance in
#               bytes and `ok` or `refused`
awk -v out="$tmp" '
    function one(line)     { print "    " line > (out "/one.s") }
    function two(line)     { print "    " line > (out "/two.s") }
    function refused(line) { print "    " line > (out "/refused.s") }
    function jump(distance, verdict) {
        print mnem, distance, verdict > (out "/jumps")
    }

    /^#define CPU_DOT_ROWS / { rows = $3 }

    /^static const .*INST_ENC_TABLE\[/     { table = "inst" }
    /^static const .*REG_ENC_TABLE\[/      { table = "reg" }
    /^static const .*CTRL_REG_ENC_TABLE\[/ { table = "ctrl" }
    /^static const .*DOT_REG_ENC_TABLE\[/  { table = "dot" }
    /^};/                                  { table = "" }

    table != "" && /^ *\{ *"/ {
        split($0, part, "\"")
        name = part[2]

        if (table == "inst") {
            match($0, /CPU_FMT_[A-Z]+/)
            mnems[++insts] = name
            fmts[insts] = substr($0, RSTART + 8, RLENGTH - 8)
        } else if (table == "reg") {
            regs[++nregs] = name
        } else if (table == "ctrl") {
            ctrls[++nctrls] = name
        } else {
            # A register of a row that the array does not have is no register
            row = match($0, /\+ *[0-9]+/) ? substr($0, RSTART + 1, RLENGTH - 1) + 0 : 0
            if (row < rows) {
                dots[++ndots] = name
            } else {
                nodots[++nnodots] = name
            }
        }
    }

    END {
        # A number that the CPU extends from 16 bits: the ends of its range,
        # a middle value, zero and minus one, and one past each end
        nfit = split("-32768 32767 0x1234 0 -1", fit, " ")
        npast = split("32768 -32769", past, " ")

        # The same numbers written in the other ways that asa reads, and
        # numbers that do not fit in 32 bits
        nspelled = split("-0x8000 0xffff8000 0xffffffff 0X7fFF 0b101 0B101 010 -010 09", spelled, " ")
        nhuge = split("0x100000000 -0x80000001", huge, " ")

        # `li` takes the lower half of a longer number and `lih` the upper
        nlong = split("32768 -32769 0xffff 0x12345678 0x80000000 -0x80000000 0xffff7fff", long, " ")

        # A displacement, which `(fp)` and `fp` leave out
        ndisps = split("-32768( 32767( 0x1234( 0( (", disps, " ")

        for (i = 1; i <= insts; i++) {
            mnem = mnems[i]
            fmt = fmts[i]

            if (fmt == "NONE") {
                one(mnem)
            } else if (fmt == "A" || fmt == "B") {
                for (a = 1; a <= nregs; a++) {
                    one(mnem " " regs[a])
                }
            } else if (fmt == "AB") {
                for (a = 1; a <= nregs; a++) {
                    for (b = 1; b <= nregs; b++) {
                        one(mnem " " regs[a] " " regs[b])
                    }
                }
            } else if (fmt == "CB" || fmt == "AC") {
                for (c = 1; c <= nctrls; c++) {
                    for (r = 1; r <= nregs; r++) {
                        one(mnem " " (fmt == "CB" ? ctrls[c] " " regs[r] : regs[r] " " ctrls[c]))
                    }
                }
            } else if (fmt == "DB" || fmt == "AD") {
                for (d = 1; d <= ndots; d++) {
                    for (r = 1; r <= nregs; r++) {
                        one(mnem " " (fmt == "DB" ? dots[d] " " regs[r] : regs[r] " " dots[d]))
                    }
                }
                for (d = 1; d <= nnodots; d++) {
                    refused(mnem " " (fmt == "DB" ? nodots[d] " r0" : "r0 " nodots[d]))
                }
            } else if (fmt == "I" && mnem == "int") {
                one(mnem " 0")
                one(mnem " 100")
                one(mnem " 255")
                refused(mnem " 256")
                refused(mnem " -1")
            } else if (fmt == "I") {
                for (v = 1; v <= nfit; v++) {
                    one(mnem " " fit[v])
                }
                for (v = 1; v <= nspelled; v++) {
                    one(mnem " " spelled[v])
                }
                for (v = 1; v <= npast; v++) {
                    refused(mnem " " past[v])
                }
                for (v = 1; v <= nhuge; v++) {
                    refused(mnem " " huge[v])
                }
                refused(mnem " - 5")
            } else if (fmt == "IB" && mnem == "lih") {
                for (b = 1; b <= nregs; b++) {
                    one(mnem " 0 " regs[b])
                    one(mnem " 0x1234 " regs[b])
                    one(mnem " 65535 " regs[b])
                }
                refused(mnem " 65536 r0")
                refused(mnem " -1 r0")
            } else if (fmt == "IB") {
                for (b = 1; b <= nregs; b++) {
                    for (v = 1; v <= nfit; v++) {
                        one(mnem " " fit[v] " " regs[b])
                    }
                }
                if (mnem == "li") {
                    for (b = 1; b <= nregs; b++) {
                        for (v = 1; v <= nlong; v++) {
                            # `ip` cannot hold half of an address
                            if (regs[b] == "ip") {
                                refused(mnem " " long[v] " " regs[b])
                            } else {
                                two(mnem " " long[v] " " regs[b])
                            }
                        }
                    }
                    for (v = 1; v <= nhuge; v++) {
                        refused(mnem " " huge[v] " r0")
                    }
                } else {
                    for (v = 1; v <= npast; v++) {
                        refused(mnem " " past[v] " r0")
                    }
                }
            } else if (fmt == "REL") {
                # In bytes: the ends of the range, a middle distance, the
                # jump itself and its neighbours, one instruction past each
                # end, and a place between two instructions
                jump(-131072, "ok")
                jump(131068, "ok")
                jump(18640, "ok")
                jump(0, "ok")
                jump(-4, "ok")
                jump(4, "ok")
                jump(131072, "refused")
                jump(-131076, "refused")
                jump(6, "refused")
            } else if (fmt == "LOAD" || fmt == "STORE") {
                for (a = 1; a <= nregs; a++) {
                    for (b = 1; b <= nregs; b++) {
                        for (d = 1; d <= ndisps; d++) {
                            place = disps[d] regs[a] ")"
                            one(mnem " " (fmt == "LOAD" ? place " " regs[b] : regs[b] " " place))
                        }
                        one(mnem " " regs[a] " " regs[b])
                    }
                }
                for (v = 1; v <= npast; v++) {
                    place = past[v] "(fp)"
                    refused(mnem " " (fmt == "LOAD" ? place " r0" : "r0 " place))
                }
                # Operands are parted by spaces, so this is one too many
                refused(mnem " " (fmt == "LOAD" ? "8 (fp) r0" : "r0 8 (fp)"))
            } else if (fmt == "ABC") {
                for (a = 1; a <= nregs; a++) {
                    for (b = 1; b <= nregs; b++) {
                        for (c = 1; c <= nregs; c++) {
                            one(mnem " " regs[a] " " regs[b] " " regs[c])
                        }
                    }
                }
            } else {
                print "encode: no lines for the format " fmt " of " mnem > "/dev/stderr"
                exit 1
            }
        }
    }
' "$top/asc2-emulated/asc.h" || exit 1

# words FILE: the text section of a firmware image, one instruction word a
# line as eight hexadecimal digits in the order of the bytes. The text follows
# a header of 12 bytes (`bin_fmt_header` of asc.h).
words()
{
    od -An -v -tx1 -j12 "$1" | tr -s ' ' '\n' | awk '
        $0 != "" { word = word $0; if (++count % 4 == 0) { print word; word = "" } }
    '
}

# encodings FILE: the words that `llvm-mc` prints for the lines of FILE, in
# the same form. What it prints is left in `mc.out`: each instruction as text
# and, in a comment, its bytes.
encodings()
{
    "$mc" -triple=alm -show-encoding "$1" > "$tmp/mc.out" 2> "$tmp/mc.err"
    sed -n 's/.*# encoding: \[\(.*\)\]$/\1/p' "$tmp/mc.out" | sed 's/0x//g; s/,//g'
}

# compare LINES PER ASA MC: print the number of lines in the file LINES and
# the number of them whose PER words in the file ASA are not those in MC.
compare()
{
    awk -v lines="$1" -v per="$2" -v asa="$3" -v mc="$4" '
        BEGIN {
            while ((getline line < lines) > 0) {
                ++checked
                theirs = ""
                ours = ""
                for (i = 0; i < per; i++) {
                    if ((getline word < asa) > 0) theirs = theirs word
                    if ((getline word < mc) > 0) ours = ours word
                }
                if (ours != theirs) {
                    ++differences
                    printf "encode:%s: asa %s, llvm-mc %s\n", line, theirs, ours > "/dev/stderr"
                }
            }
            # Words that no line accounts for
            while ((getline word < asa) > 0) ++differences
            while ((getline word < mc) > 0) ++differences
            print checked + 0, differences + 0
        }
    '
}

# untaken FILE: the lines of FILE that `llvm-mc` does not refuse. It reports
# every line that it refuses with the number of the line.
untaken()
{
    "$mc" -triple=alm -show-encoding "$1" 2>&1 > /dev/null |
        sed -n 's/^.*:\([0-9]*\):[0-9]*: error: .*/\1/p' | sort -u > "$tmp/refused.lines"
    awk -v refused="$tmp/refused.lines" '
        BEGIN { while ((getline number < refused) > 0) is_refused[number] = 1 }
        !(NR in is_refused)
    ' "$1"
}

checked=0
differences=0
printed=0
misprinted=0
refused=0
taken=0

# The jumps. For asa each is a program of its own, with the label `t` at the
# distance: before the jump after a filler of words, or after the jump and a
# filler. The word of the jump is the last of the text or the first.
while read -r mnem distance verdict; do
    count=$((distance / 4))
    if [ $((distance % 4)) -ne 0 ]; then
        printf '    %s t\n.byte 0 %d\nt:\n' "$mnem" $((distance - 4))
    elif [ "$count" -le 0 ]; then
        printf 't:\n.long 0 %d\n    %s t\n' $((-count)) "$mnem"
    else
        printf '    %s t\n.long 0 %d\nt:\n' "$mnem" $((count - 1))
    fi > "$tmp/jump.s"

    if [ "$verdict" = refused ]; then
        echo "    $mnem $distance" >> "$tmp/far.s"
        refused=$((refused + 1))
        if "$asa" "$tmp/jump.s" "$tmp/jump.bin" 2> /dev/null; then
            taken=$((taken + 1))
            echo "encode: asa takes a jump of $distance bytes: $mnem" >&2
        fi
        continue
    fi

    echo "    $mnem $distance" >> "$tmp/jumps.s"
    if ! "$asa" "$tmp/jump.s" "$tmp/jump.bin"; then
        echo "encode: asa refuses a jump of $distance bytes: $mnem" >&2
        exit 1
    fi
    if [ "$count" -le 0 ]; then
        words "$tmp/jump.bin" | tail -n 1
    else
        words "$tmp/jump.bin" | head -n 1
    fi >> "$tmp/jumps.asa"
done < "$tmp/jumps"

# The lines that both take: asa assembles each file into one image, and the
# words of the two assemblers are compared line by line. A line of two.s is
# two words.
for name in one two jumps; do
    if [ "$name" != jumps ]; then
        if ! "$asa" "$tmp/$name.s" "$tmp/$name.bin"; then
            echo "encode: asa refuses a line of $name.s" >&2
            exit 1
        fi
        words "$tmp/$name.bin" > "$tmp/$name.asa"
    fi

    encodings "$tmp/$name.s" > "$tmp/$name.mc"
    if [ -s "$tmp/mc.err" ]; then
        grep -A 1 'error' "$tmp/mc.err" | head -n 20 >&2
        echo "encode: llvm-mc refuses lines that asa takes" >&2
        exit 1
    fi

    result=$(compare "$tmp/$name.s" "$([ "$name" = two ] && echo 2 || echo 1)" \
                     "$tmp/$name.asa" "$tmp/$name.mc")
    checked=$((checked + ${result% *}))
    differences=$((differences + ${result#* }))

    # The instructions as llvm-mc has printed them, read by asa: the words
    # must be those of the lines they were printed for. asa has no number for
    # the target of a jump, so the jumps are left out.
    if [ "$name" != jumps ]; then
        sed -n 's/[[:space:]]*# encoding: .*//p' "$tmp/mc.out" > "$tmp/printed.s"
        if ! "$asa" "$tmp/printed.s" "$tmp/printed.bin"; then
            echo "encode: asa refuses a line that llvm-mc has printed for $name.s" >&2
            exit 1
        fi
        words "$tmp/printed.bin" > "$tmp/printed.asa"

        result=$(compare "$tmp/printed.s" 1 "$tmp/printed.asa" "$tmp/$name.mc")
        printed=$((printed + ${result% *}))
        misprinted=$((misprinted + ${result#* }))
    fi
done
echo "encode: $checked lines assembled by llvm-mc and by asa, $differences differences"
echo "encode: $printed lines printed by llvm-mc and assembled by asa, $misprinted differences"

# The lines that neither takes. asa stops at its first error, so it reads
# each line alone.
while IFS= read -r line; do
    refused=$((refused + 1))
    echo "$line" > "$tmp/line.s"
    if "$asa" "$tmp/line.s" "$tmp/line.bin" 2> /dev/null; then
        taken=$((taken + 1))
        echo "encode:$line: asa takes it" >&2
    fi
done < "$tmp/refused.s"

for name in refused far; do
    untaken "$tmp/$name.s" > "$tmp/untaken"
    while IFS= read -r line; do
        taken=$((taken + 1))
        echo "encode:$line: llvm-mc takes it" >&2
    done < "$tmp/untaken"
done
echo "encode: $refused lines refused by llvm-mc and by asa, $taken differences"

[ "$differences" -eq 0 ] && [ "$misprinted" -eq 0 ] && [ "$taken" -eq 0 ]

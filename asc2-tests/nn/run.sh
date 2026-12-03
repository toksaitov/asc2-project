#!/bin/sh
# Runs the programs that nn/build.sh builds and prints the cost of one unit
# of work of each job of nn/measure.c in the plain form and the array form
# of the layers. The output of every run must be that of the build on this
# computer, and the output of digits and digits_conv that of
# ../asc2-nn/model/expected.txt and conv_expected.txt.
#
# The cost of a job is that of its call alone, which asc_reftrace and
# asc_trace both count with -j: from the fetch of the first instruction of
# NAME_job to its `ret`, the last instruction to retire before the CPU
# fetches `measure_return` in nn/start.s. The count holds the job's own
# frame of `lr` and `fp` and nothing of `measure`, so no empty job is
# measured and taken away. The marks '[' and ']' that `measure` prints on
# the console only frame the run: on the chip there must be one of each,
# '[' first, and the clocks of the job must fit between them. The
# instructions that retire in the job on the chip must be those on
# asc_reftrace.
#
#   sh nn/run.sh emu        on asc_reftrace: the retired instructions and
#                           the requests on the bus
#   sh nn/run.sh chip TRACE on the simulated chip on its own time: the
#                           clocks, with an RP2040 that answers a change
#                           of REQ at once and after 4 clocks, each run
#                           to at most TRACE_MAX_CLOCKS clocks, four
#                           billion if not set

set -u

cd "$(dirname "$0")/.." || exit 1

REFTRACE=../asc2-tools/reftrace/asc_reftrace
LLVM_NM=../asc2-llvm/build/bin/llvm-nm
EXPECTED=../asc2-nn/model/expected.txt
CONV_EXPECTED=../asc2-nn/model/conv_expected.txt
BUILD_DIR=build/nn
STEPS=100000000
MAX_CLOCKS=${TRACE_MAX_CLOCKS:-4000000000}
DELAYS="0 4"
JOBS="dense conv picture convnet"

mode=${1:-}
trace=${2:-}
if [ "$mode" != emu ] && { [ "$mode" != chip ] || [ -z "$trace" ]; }; then
    echo "usage: sh nn/run.sh emu | chip TRACE"
    exit 1
fi

scratch=$(mktemp -d "$PWD/$BUILD_DIR/run.XXXXXX") || exit 1
trap 'rm -rf "$scratch"' EXIT INT TERM

# Runs an image to its end and checks its output: ON NAME IMAGE EXPECTED
# [WINDOW]. ON is emu for asc_reftrace, or the delay of the RP2040 on the
# chip. WINDOW is the call to count with -j; the count is left in
# $scratch/count, and on the chip with the clocks of the console
cost()
{
    on=$1
    shift
    if [ "$on" = emu ]; then
        "$REFTRACE" -q -r -n $STEPS ${4:+-j "$4"} -o "$scratch/out" "$2" > "$scratch/count" 2> "$scratch/log"
    else
        ASC_CLOCKS=1 "$trace" -q -r -t -n $STEPS -c $MAX_CLOCKS -w "$on" ${4:+-j "$4"} -o "$scratch/out" "$2" > "$scratch/log" 2> "$scratch/count"
    fi
    if [ $? -ne 0 ]; then
        echo "FAILED: $1 (did not return 0 in $STEPS steps)" >&2
        exit 1
    fi
    if ! cmp -s "$3" "$scratch/out"; then
        echo "FAILED: $1 (the output differs from $3)" >&2
        diff "$3" "$scratch/out" | head -n 8 >&2
        exit 1
    fi
}

# Prints the call of a job for -j, the address of NAME_job and that of
# `measure_return` in its program: ELF NAME
window_of()
{
    "$LLVM_NM" "$1" | awk -v job="$2_job" '
        $3 == job { start = $1 }
        $3 == "measure_return" { stop = $1 }
        END {
            if (start == "" || stop == "") {
                exit 1
            }
            print "0x" start ",0x" stop
        }'
}

# Prints the two counts of -j in the output of a run: FILE. Fails unless
# the file has exactly one line `window` with two counts
window_count()
{
    awk '$1 == "window" {
             lines++
             if (NF == 3 && $2 ~ /^[0-9]+$/ && $3 ~ /^[0-9]+$/) {
                 count = $2 " " $3
             }
         }
         END {
             if (lines != 1 || count == "") {
                 exit 1
             }
             print count
         }' "$1"
}

# Prints the clocks from the console's '[' to its ']' in the log of a run
# on the chip: LOG. Fails unless the log has exactly one whole record
# "The console took 0x5b at clock N", then exactly one of 0x5d, each N at
# most MAX_CLOCKS. Any other line that tells of 0x5b or 0x5d on the console
# fails, and a record of another device is not a mark
chip_marks()
{
    awk -v limit=$MAX_CLOCKS '/The console took 0x5[bd]/ {
             if ($0 !~ /^The console took 0x5[bd] at clock [0-9]+$/ || $7 + 0 > limit) {
                 bad = 1
             } else if ($4 == "0x5b") {
                 opens++
                 start = $7
                 if (closes > 0) {
                     bad = 1
                 }
             } else {
                 closes++
                 stop = $7
             }
         }
         END {
             if (bad || opens != 1 || closes != 1 || stop + 0 <= start + 0) {
                 exit 1
             }
             print stop - start
         }' "$1"
}

# Shows that chip_marks takes a good log, past a record of another device,
# and refuses each bad one: a lone ']', ']' before '[', two of ']', a mark
# without its clock, the records of another device alone, a wrong word,
# more text after the clock and a clock past MAX_CLOCKS
check_marks()
{
    m="The console took"
    printf '%s 0x5b at clock 10\nThe disk took 0x5b at clock 12\n%s 0x5d at clock 25\n' "$m" "$m" > "$scratch/marks"
    if ! clocks=$(chip_marks "$scratch/marks") || [ "$clocks" != 15 ]; then
        echo "FAILED: nn/run.sh (chip_marks did not read a good log)" >&2
        exit 1
    fi
    for bad in \
        "$m 0x5d at clock 25" \
        "$m 0x5d at clock 10|$m 0x5b at clock 25" \
        "$m 0x5b at clock 10|$m 0x5d at clock 25|$m 0x5d at clock 40" \
        "$m 0x5b at clock|$m 0x5d at clock 25" \
        "The disk took 0x5b at clock 10|The disk took 0x5d at clock 25" \
        "$m 0x5b by clock 10|$m 0x5d at clock 25" \
        "$m 0x5b at clock 10|$m 0x5d at clock 25 and more" \
        "$m 0x5b at clock 10|$m 0x5d at clock 4000000001"; do
        printf '%s\n' "$bad" | tr '|' '\n' > "$scratch/marks"
        if chip_marks "$scratch/marks" > /dev/null; then
            echo "FAILED: nn/run.sh (chip_marks took a bad log: $bad)" >&2
            exit 1
        fi
    done
}

# The expected output of a program of asc2-nn
expected_of()
{
    case $1 in
    digits) echo "$EXPECTED" ;;
    *) echo "$CONV_EXPECTED" ;;
    esac
}

# The name of a job in the tables
unit_of()
{
    case $1 in
    dense) echo "dense layer, 256 to 64" ;;
    conv) echo "convolution, 16x16 by 3x3, 1 to 8" ;;
    picture) echo "picture of digits, 3 layers" ;;
    *) echo "picture of digits_conv, 2 layers" ;;
    esac
}

# Prints a row of a table: UNIT COUNT PLAIN ARRAY
row()
{
    awk -v unit="$1" -v count="$2" -v plain="$3" -v array="$4" 'BEGIN {
        printf "%-36s %-22s %10d %10d %7.1fx\n", unit, count, plain, array, plain / array
    }'
}

header()
{
    echo "$1"
    echo
    printf "%-36s %-22s %10s %10s %8s\n" "unit of work" "count" "plain" "array" "gain"
}

if [ "$mode" = emu ]; then
    for program in digits digits_conv; do
        expected=$(expected_of $program)
        for form in plain array; do
            cost emu "nn/$program ($form)" "$BUILD_DIR/$form/$program.bin" "$expected"
            echo "passed: nn/$program ($form, $(tail -n 1 "$expected"))"
        done
    done
    for name in $JOBS; do
        "$BUILD_DIR/host/$name" < /dev/null > "$scratch/$name.host" || exit 1
        for form in plain array; do
            if ! window=$(window_of "$BUILD_DIR/$form/$name.elf" $name); then
                echo "FAILED: nn/$name ($form, no ${name}_job or measure_return in its program)" >&2
                exit 1
            fi
            cost emu "nn/$name ($form)" "$BUILD_DIR/$form/$name.bin" "$scratch/$name.host" "$window"
            if ! window_count "$scratch/count" > "$scratch/$name.$form"; then
                echo "FAILED: nn/$name ($form, ${name}_job did not return to measure_return)" >&2
                exit 1
            fi
        done
        echo "passed: nn/$name (plain and array equal to the host)"
    done
    echo
    header "The cost of one unit of work on asc_reftrace, from the first fetch of the job to its return, with an empty instruction cache"
    for name in $JOBS; do
        read -r retired_plain bus_plain < "$scratch/$name.plain"
        read -r retired_array bus_array < "$scratch/$name.array"
        row "$(unit_of $name)" "retired instructions" $retired_plain $retired_array
        row "$(unit_of $name)" "bus requests" $bus_plain $bus_array
    done
else
    for program in digits digits_conv; do
        for delay in $DELAYS; do
            for form in plain array; do
                cost $delay "nn/$program ($form, delay $delay)" "$BUILD_DIR/$form/$program.bin" \
                    "$(expected_of $program)"
            done
        done
        echo "passed: nn/$program on its own time (plain and array, delays $DELAYS)"
    done
    check_marks
    echo "passed: nn/run.sh (chip_marks refuses a lone ']', a reversed pair, two ']', a mark without its clock," \
        "the marks of another device, a wrong word, more text and a clock past $MAX_CLOCKS)"
    for name in $JOBS; do
        "$BUILD_DIR/host/$name" < /dev/null > "$scratch/$name.host" || exit 1
        for form in plain array; do
            if ! window=$(window_of "$BUILD_DIR/$form/$name.elf" $name); then
                echo "FAILED: nn/$name ($form, no ${name}_job or measure_return in its program)" >&2
                exit 1
            fi
            cost emu "nn/$name ($form)" "$BUILD_DIR/$form/$name.bin" "$scratch/$name.host" "$window"
            if ! emu=$(window_count "$scratch/count"); then
                echo "FAILED: nn/$name ($form, ${name}_job did not return on asc_reftrace)" >&2
                exit 1
            fi
            for delay in $DELAYS; do
                cost $delay "nn/$name ($form, delay $delay)" "$BUILD_DIR/$form/$name.bin" \
                    "$scratch/$name.host" "$window"
                if ! marks=$(chip_marks "$scratch/count"); then
                    echo "FAILED: nn/$name ($form, delay $delay, did not print one '[' and then one ']')" >&2
                    exit 1
                fi
                if ! chip=$(window_count "$scratch/count"); then
                    echo "FAILED: nn/$name ($form, delay $delay, ${name}_job did not return on the chip)" >&2
                    exit 1
                fi
                if [ "${chip% *}" -ne "${emu% *}" ] || [ "${chip#* }" -ge "$marks" ]; then
                    echo "FAILED: nn/$name ($form, delay $delay, ${chip% *} retired and not ${emu% *}," \
                        "or ${chip#* } clocks not within the $marks between the marks)" >&2
                    exit 1
                fi
                echo "${chip#* }" > "$scratch/$name.$form.$delay"
            done
        done
    done
    echo "passed: nn/dense, nn/conv, nn/picture, nn/convnet on its own time (equal to the host, each job" \
        "retires what it retires on asc_reftrace)"
    for delay in $DELAYS; do
        echo
        header "The clocks of one unit of work on the chip, from the first fetch of the job to its return, with an empty instruction cache (the RP2040 answers after $delay clocks)"
        for name in $JOBS; do
            row "$(unit_of $name)" "clocks" $(cat "$scratch/$name.plain.$delay") $(cat "$scratch/$name.array.$delay")
        done
    done
fi

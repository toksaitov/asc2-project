#!/bin/sh
#
# measure.sh: build LLVM with LLDB from nothing and report what the build
# took: the seconds, the size of the build folders and of a package's part
# of them, and the least free memory and disk seen, sampled once a minute.
# The plan of the SDK takes its figures from here; the file goes when they
# are in the plan.
#
# Usage: measure.sh JOBS

set -eu

[ "$#" -eq 1 ] || { echo 'usage: measure.sh JOBS' >&2; exit 2; }
jobs=$1
root=$(cd "$(dirname "$0")/.." && pwd)
llvm=$root/asc2-llvm
samples=$root/asc2-sdk/build/measure.txt
mkdir -p "$root/asc2-sdk/build"

# Free memory in MB: the pages that macOS can give at once, or what
# /proc/meminfo calls available, or free where it has no such line
free_memory()
{
    if command -v vm_stat > /dev/null 2>&1; then
        vm_stat | awk '
            /page size of/ { size = $8 }
            /Pages free|Pages inactive|Pages speculative/ { gsub("\\.", "", $NF); pages += $NF }
            END { printf "%d\n", pages * size / 1048576 }'
    else
        awk '
            /^MemAvailable:/ { available = $2 }
            /^MemFree:/ { free = $2 }
            END { printf "%d\n", (available ? available : free) / 1024 }' /proc/meminfo
    fi
}

# Free disk in MB where the build is
free_disk()
{
    df -Pk "$root" | awk 'NR == 2 { printf "%d\n", $4 / 1024 }'
}

sample()
{
    while :; do
        echo "$(date +%s) $(free_memory) $(free_disk)"
        sleep 60
    done
}

# What a package would take from the build, in MB: the programs, the shared
# libraries beside or under them, and clang's own headers
package()
{
    cd "$llvm/build-lldb"
    find bin lib -maxdepth 1 ! -type d ! -name '*tblgen*' ! -name '*.a' -print0 |
        xargs -0 du -skc lib/clang | awk 'END { printf "%d", $1 / 1024 }'
}

# Runs on every way out, so a build that fails still tells how far it came
report()
{
    kill "$sampler" 2> /dev/null || true
    echo "jobs: $jobs"
    echo "seconds: $(($(date +%s) - start))"
    for folder in build build-lldb; do
        [ -d "$llvm/$folder" ] || continue
        echo "$folder, MB: $(du -sk "$llvm/$folder" | awk '{ printf "%d", $1 / 1024 }')"
    done
    echo "least free memory, MB: $(awk 'NR == 1 || $2 < least { least = $2 } END { print least }' "$samples")"
    echo "least free disk, MB: $(awk 'NR == 1 || $3 < least { least = $3 } END { print least }' "$samples")"
    if [ -d "$llvm/build-lldb/lib/clang" ]; then
        echo "package's part, MB: $(package)"
        "$llvm/build-lldb/bin/clang" --version | head -1
        "$llvm/build-lldb/bin/lldb" --version | head -1
    fi
}

start=$(date +%s)
sample > "$samples" &
sampler=$!
trap report EXIT

echo "free memory, MB: $(free_memory)"
echo "free disk, MB: $(free_disk)"
make -C "$llvm" lldb-tools JOBS="$jobs"

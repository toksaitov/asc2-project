#!/bin/sh
# user.sh: a check of the user mode, qemu-alm, named by the first argument.
# The Makefile here builds what each needs first.
#
#   syscall-tbl  ../../linux-user/alm/syscall.tbl is the kernel's table with
#                syscalls.patch applied, scripts/syscall.tbl of asc2-linux
#   examples     the two programs of ../../examples print "hello" and end
#                with status 0, started with no -cpu
#   musl         the test programs of asc2-musl each print their .expect
#   busybox      busybox.sh, run by the shell of BusyBox from the root of
#                the kernel with the MMU, prints busybox.expect; every
#                command is a launcher on the PATH that runs BusyBox under
#                qemu-alm
#   array        array.c of the MMU suite, started through a launcher so
#                that its own execl(argv[0]) runs under qemu-alm too, prints
#                the lines of /mnt/array in that suite's session1.expect
#   signals      signals.c prints signals.expect
#   tls          tls.c prints tls.expect
#   mmap         mmap.c prints mmap.expect
#   binfmt       the rule of ../../binfmt/qemu-alm.conf takes the ELFs that
#                ld.lld links for Alm and no other file
#   kernel       busybox.sh, signals, tls and mmap print the same .expect
#                files in a session of the kernel with the MMU on
#                asc_reftrace_8m, and array the same lines as in the MMU
#                suite
#
# A launcher is a script that runs qemu-alm on a program and gives the
# program the launcher's own path as its name, with -0. The host runs an
# Alm program only through the binfmt_misc rule, which needs root, but it
# runs a launcher, so a program that starts another by its path starts it
# under qemu-alm. The scratch is a directory of ../../build/tmp, removed
# on every exit.
#
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

check=${1:?Usage: user.sh syscall-tbl|examples|musl|busybox|array|signals|tls|mmap|binfmt|kernel}

here=$(pwd)
project=$(cd ../../.. && pwd)
qemu=$(cd ../../build/obj && pwd)/qemu-alm
build=$(cd ../.. && pwd)/build/user
examples=$(cd ../../examples && pwd)/build
linux=$project/asc2-linux
busybox=$linux/rootfs/build/busybox/busybox
mmu_tests=$project/asc2-tests/linux-mmu

mkdir -p ../../build/tmp
tmp=$(mktemp -d "$(cd ../../build/tmp && pwd)/user.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "user.sh: $check: $*" >&2
    exit 1
}

passed()
{
    echo "user.sh: $check: passed${1:+ ($1)}"
}

# launcher NAME PROGRAM: a launcher $tmp/bin/NAME that runs PROGRAM
launcher()
{
    mkdir -p "$tmp/bin"
    printf '#!/bin/sh\nexec %s -0 "$0" %s "$@"\n' "$qemu" "$2" > "$tmp/bin/$1"
    chmod 755 "$tmp/bin/$1"
}

# same EXPECTED OUTPUT WHAT: OUTPUT has the lines of EXPECTED
same()
{
    diff -u "$1" "$2" > "$tmp/diff" || { cat "$tmp/diff" >&2; fail "$3 differs"; }
}

# array_lines: the lines of /mnt/array in the session of the MMU suite
array_lines()
{
    grep '^= array ' "$mmu_tests/session1.expect"
}

# run_program NAME PROGRAM EXPECTED: PROGRAM under qemu-alm ends with
# status 0 and prints EXPECTED
run_program()
{
    rc=0
    "$qemu" "$2" > "$tmp/$1.out" 2>&1 || rc=$?
    [ "$rc" = 0 ] || { cat "$tmp/$1.out" >&2; fail "$1 ended with status $rc"; }
    same "$3" "$tmp/$1.out" "the output of $1"
}

check_syscall_tbl()
{
    table=$linux/build/linux-6.18.65/scripts/syscall.tbl
    grep -q '	alm	atomic_cmpxchg_32	' "$table" ||
        fail "$table has no calls of alm"
    cmp -s "$table" ../../linux-user/alm/syscall.tbl ||
        fail "linux-user/alm/syscall.tbl differs from $table"
    passed
}

# The programs start with no -cpu, so the loader names the model itself.
check_examples()
{
    for name in hello-asm hello-c; do
        rc=0
        "$qemu" "$examples/$name" > "$tmp/$name.out" 2>&1 || rc=$?
        [ "$rc" = 0 ] || { cat "$tmp/$name.out" >&2; fail "$name ended with status $rc"; }
        echo hello | cmp -s - "$tmp/$name.out" || fail "$name did not print hello"
    done
    passed "hello-asm, hello-c"
}

check_musl()
{
    count=0
    for expect in "$project"/asc2-musl/test/*.expect; do
        name=$(basename "$expect" .expect)
        run_program "$name" "$project/asc2-musl/build/test/alm/$name" "$expect"
        count=$((count + 1))
    done
    passed "$count programs"
}

# Every command of BusyBox gets a launcher, the shell among them, and the
# PATH holds only them. The output goes to a file, as it goes through a
# pipe in the session of the kernel, where the console is a terminal.
check_busybox()
{
    for link in $(cat "$linux/rootfs/build/busybox/busybox.links"); do
        launcher "$(basename "$link")" "$busybox"
    done
    mkdir "$tmp/dir"
    rc=0
    PATH=$tmp/bin "$tmp/bin/sh" busybox.sh "$tmp/dir" > "$tmp/busybox.out" 2>&1 || rc=$?
    [ "$rc" = 0 ] || fail "busybox.sh ended with status $rc"
    same busybox.expect "$tmp/busybox.out" "the output of busybox.sh"
    passed "$(grep -c . "$tmp/busybox.out") lines"
}

check_array()
{
    launcher array "$build/array"
    rc=0
    "$tmp/bin/array" > "$tmp/array.out" 2>&1 || rc=$?
    [ "$rc" = 0 ] || { cat "$tmp/array.out" >&2; fail "array ended with status $rc"; }
    array_lines > "$tmp/array.expect"
    same "$tmp/array.expect" "$tmp/array.out" "the output of array"
    passed
}

# The other files are the object files of the same programs, which ld.lld
# has not linked, and two programs of the host.
check_binfmt()
{
    musl=$project/asc2-musl/build/test/alm
    set --
    for expect in "$project"/asc2-musl/test/*.expect; do
        set -- "$@" "$musl/$(basename "$expect" .expect)"
    done
    python3 -I binfmt.py ../../binfmt/qemu-alm.conf \
        "$examples/hello-asm" "$examples/hello-c" "$build/signals" \
        "$build/tls" "$build/mmap" "$build/array" "$busybox" "$@" \
        -- "$examples/hello-asm.o" "$examples/hello-c.o" "$musl"/*.o \
        "$qemu" /bin/sh ||
        fail "binfmt.py failed"
    passed
}

# segment COMMAND: the lines of the console after the prompt of COMMAND,
# up to the next prompt
segment()
{
    awk -v line="# $1" '
        found && /^# / { exit }
        found { print }
        $0 == line { found = 1 }
    ' "$tmp/console.txt"
}

# The disk of the MMU suite's kernel, with the programs, busybox.sh and an
# empty directory for it in the root's ext2 image on its partition. The
# kernel boots quietly, the commands are typed at the shell's prompts, and
# the run ends when the kernel says that it has halted.
check_kernel()
{
    image=$mmu_tests/build/kernel/arch/alm/boot/Image
    cp "$linux/rootfs/build/rootfs.ext2" "$tmp/rootfs.ext2"
    for file in "$build/signals" "$build/tls" "$build/mmap" "$build/array" "$here/busybox.sh"; do
        debugfs -w -R "write $file $(basename "$file")" "$tmp/rootfs.ext2" > /dev/null 2>&1 ||
            fail "debugfs could not write $file"
        # debugfs can fail a write and still end well: the file is read back, into a file removed just
        # before, since a dump that finds nothing leaves its file as it was
        rm -f "$tmp/back"
        debugfs -R "dump $(basename "$file") $tmp/back" "$tmp/rootfs.ext2" > /dev/null 2>&1 ||
            fail "debugfs could not read $file back"
        cmp -s "$file" "$tmp/back" || fail "debugfs has not written $file whole"
    done
    sh "$linux/boot/mkdisk.sh" "$image" 0x00030000 0x00030000 "quiet" "$tmp/disk.img" > /dev/null
    sh "$linux/rootfs/mkpart.sh" "$tmp/disk.img" "$tmp/rootfs.ext2" > /dev/null
    cat > "$tmp/session.in" << 'EOF'
mkdir /tmp/user
sh /mnt/busybox.sh /tmp/user 2>&1 | cat
/mnt/signals
/mnt/tls
/mnt/mmap
/mnt/array
halt
EOF
    rc=0
    "$project/asc2-tools/reftrace/asc_reftrace_8m" -q -c -n 40000000000 \
        -u "reboot: System halted" -i "$tmp/session.in" -p "# " \
        -d "$tmp/disk.img" -o "$tmp/console.raw" "$linux/boot/build/loader.bin" \
        > "$tmp/count" || rc=$?
    tr -d '\r' < "$tmp/console.raw" > "$tmp/console.txt"
    [ "$rc" = 0 ] || { tail -n 20 "$tmp/console.txt" >&2; fail "the session ended with status $rc"; }

    segment "sh /mnt/busybox.sh /tmp/user 2>&1 | cat" > "$tmp/busybox.out"
    same busybox.expect "$tmp/busybox.out" "the kernel's output of busybox.sh"
    segment /mnt/signals > "$tmp/signals.out"
    same signals.expect "$tmp/signals.out" "the kernel's output of signals"
    segment /mnt/tls > "$tmp/tls.out"
    same tls.expect "$tmp/tls.out" "the kernel's output of tls"
    segment /mnt/mmap > "$tmp/mmap.out"
    same mmap.expect "$tmp/mmap.out" "the kernel's output of mmap"
    segment /mnt/array > "$tmp/array.out"
    array_lines > "$tmp/array.expect"
    same "$tmp/array.expect" "$tmp/array.out" "the kernel's output of array"
    passed "halted after $(sed -n 's/^retired //p' "$tmp/count") instructions"
}

case $check in
syscall-tbl) check_syscall_tbl ;;
examples) check_examples ;;
musl) check_musl ;;
busybox) check_busybox ;;
array) check_array ;;
signals) run_program signals "$build/signals" signals.expect; passed ;;
tls) run_program tls "$build/tls" tls.expect; passed ;;
mmap) run_program mmap "$build/mmap" mmap.expect; passed ;;
binfmt) check_binfmt ;;
kernel) check_kernel ;;
*) fail "no such check" ;;
esac

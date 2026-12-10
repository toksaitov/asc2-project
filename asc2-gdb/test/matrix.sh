#!/bin/sh
#
# matrix.sh: the debug matrix, each debugger on each server that it
# supports, with the same short session in every cell, printed as one
# table.
#
# Usage: test/matrix.sh, after `make` in asc2-gdb, with ../asc2-llvm built
# by `make` and `make lldb`, ../asc2-gcc, ../asc2-qemu and the root file
# system of ../asc2-linux, `make -C rootfs` there, which builds musl
#
# 1. matrix/matrix.c is built with -g at -O2 by clang and by alm-elf-gcc
#    into firmware images, with the start file of the C suite, and by clang
#    with musl into a static Linux program.
# 2. build.sh of ../asc2-linux/test/kgdb builds a clang and a gcc kernel
#    with kgdb and debug information, each in its own folder. For each, the
#    script checks the debug sections of vmlinux and the options of kgdb in
#    its .config, takes the compiler from the .comment of vmlinux, which
#    Image drops, and makes a second disk of the kernel with no wait for
#    kgdb, for QEMU. The kernel on each disk must equal Image.
# 3. A cell is a debugger, GDB or LLDB, on a server with a program:
#        asc_gdb   the firmware of clang and of gcc, on a TCP port
#        qemu      the same firmware in qemu-system-alm, on a Unix socket
#        qemu      the kernels in qemu-system-alm, through QEMU's server
#        kgdb      the kernels in asc_gdb_8m, through kgdb on the console,
#                  which proxy.py of the kgdb test puts on a TCP port
#        qemu-alm  the Linux program under `qemu-alm -g`, on a Unix socket
#    The debugger runs program.gdb or kernel.gdb, program.lldb or
#    kernel.lldb, then the end that its server takes. Its output, with what
#    changes from run to run written as words, is cut at the markers into
#    parts: connect, then break, bt, print, step, finish and x/4i, the six
#    operations, and the end. The table marks each part that equals its
#    part of matrix/CELL.expect ok, n/a for an operation that UNSUPPORTED
#    lists for the server, and DIFF otherwise. A row has passed when the
#    whole output equals the file and the debugger has ended with 0.
# 4. Rach2 is built with its debug server by clang and by alm-elf-gcc,
#    with -g at -O2, with the disk of its programs. A cell of the second
#    table is a debugger on that kernel in asc_gdb or in QEMU, whose console
#    console.py puts on a TCP port once the server waits. The debugger runs
#    rach2.gdb or rach2.lldb and then the end, shell, and its output is
#    compared as in the first table, in the parts connect, exec, user,
#    break, bt, print, step, finish, x/4i, write, shell and end. A row has
#    passed when the whole output equals its file, the debugger has ended
#    with 0, and the kernel has said goodbye after the shell's `exit`.
# 5. walk.gdb steps the clang firmware on asc_gdb one instruction at a time
#    through outer, middle and inner, with a backtrace at each, and its
#    output must equal matrix/walk.expect.
#
# The builds and the outputs are in a folder of their own under build/tmp,
# which the script removes when it exits. It prints the table, the
# difference of each row that failed and a line for each other check, and
# exits with 1 when one has failed.

cd "$(dirname "$0")/.." || exit 1

PROJECT=$(cd .. && pwd)
LLVM=../asc2-llvm/build
GDB=build/bin/alm-elf-gdb
LLDB=../asc2-llvm/build-lldb/bin/lldb
GCC=../asc2-gcc/build/install/bin/alm-elf-gcc
QEMU=../asc2-qemu/build/obj/qemu-system-alm
QEMU_ALM=../asc2-qemu/build/obj/qemu-alm
GDBSTUB=../asc2-tools/gdbstub
RACH2=../asc2-rach2
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
LINUX=../asc2-linux
KGDB=$LINUX/test/kgdb
LOADER=$LINUX/boot/build/loader.bin
SYSROOT=$PROJECT/asc2-musl/build/sysroot
UAPI=$PROJECT/asc2-linux/rootfs/build/uapi
HERE=test/matrix
# The bounds of the servers on retired instructions: far more than a
# session takes, so that a program that runs away stops by itself
FIRMWARE_BOUND=1000000
KERNEL_BOUND=400000000000
# The bounds in seconds of the wait for a server to listen, of a session,
# of a boot of the kernel under kgdb, which takes about half a minute, and
# of a session on Rach2, which takes about as long
LISTEN_TIMEOUT=30
SESSION_TIMEOUT=120
KGDB_TIMEOUT=900
RACH2_TIMEOUT=300
# The threads of a build of the kernel
KERNEL_JOBS=12
# The command line of the kernel in QEMU: build.sh's, with no kgdb
QEMU_CMDLINE="rdinit=/kgdb-init"
# The parts of a session, and the operations that a server does not
# support, from the packets of its contract, as SERVER:OPERATION words.
# Every server here supports all six.
PARTS="connect break bt print step finish x/4i end"
UNSUPPORTED=
# The parts of a session on Rach2
RACH2_PARTS="connect exec user break bt print step finish x/4i write shell end"

[ "$(uname -s)" = Linux ] || QEMU_ALM=
for tool in "$GDB" "$LLDB" "$LLVM/bin/clang" "$GCC" "$QEMU" ${QEMU_ALM:+"$QEMU_ALM"}; do
    if [ ! -x "$tool" ]; then
        echo "FAILED: $tool is not built; run make in its directory first"
        exit 1
    fi
done

mkdir -p "$PWD/build/tmp" || exit 1
# A signal while mktemp runs is held until the shell has the path to
# remove; mktemp itself ignores it.
OUT=
held=
server=
trap '[ -z "$server" ] || kill $server 2> /dev/null
      [ -z "$OUT" ] || rm -rf "$OUT"' EXIT
trap 'held=1' HUP INT TERM
OUT=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/matrix.XXXXXX") || exit 1
# Unix socket names have a fixed bound, even when the checkout is deep.
socket_path=build/tmp/${OUT##*/}/socket
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1
failed=0

pass()
{
    echo "passed: $1"
}

fail()
{
    echo "FAILED: $1"
    failed=1
}

for dir in $GDBSTUB ../asc2-tools/elf2fw ../asc2-tools/krffs ../asc2-assembler; do
    if ! make -s -C "$dir" > "$OUT/tools.log" 2>&1; then
        cat "$OUT/tools.log"
        echo "FAILED: make in $dir"
        exit 1
    fi
done

# 1. The programs. The compilers run in the folder of the source, so the
# debug information names the file `matrix.c`.

MUSL_CC="../../$LLVM/bin/clang --target=alm -fhosted -nostdinc
    -isystem $SYSROOT/include -isystem $UAPI/include
    -isystem $PROJECT/asc2-llvm/build/lib/clang/23/include -D__linux__ -D__unix__
    -Wl,--image-base=0x00400000 $SYSROOT/lib/crt1.o $SYSROOT/lib/crti.o
    -L$SYSROOT/lib"
MUSL_LIBS="-lc $SYSROOT/lib/crtn.o"

if ! "$ASA" -c ../asc2-tests/c/start.s "$OUT/start.o" > "$OUT/programs.log" 2>&1 ||
    ! (cd $HERE &&
        ../../$LLVM/bin/clang --target=alm -ffreestanding -g -O2 \
            -c -o "$OUT/clang.o" matrix.c &&
        ../../$GCC -ffreestanding -g -O2 -c -o "$OUT/gcc.o" matrix.c &&
        $MUSL_CC -g -O2 -o "$OUT/musl-clang" matrix.c $MUSL_LIBS) \
        >> "$OUT/programs.log" 2>&1; then
    cat "$OUT/programs.log"
    echo "FAILED: matrix.c (the build)"
    exit 1
fi
for cc in clang gcc; do
    if ! "$LLVM/bin/clang" --target=alm -nostdlib \
            -Wl,-T,$LLVM/../test/link/firmware.ld -o "$OUT/$cc.elf" \
            "$OUT/start.o" "$OUT/$cc.o" > "$OUT/programs.log" 2>&1 ||
        ! "$ELF2FW" "$OUT/$cc.elf" "$OUT/$cc.bin" >> "$OUT/programs.log" 2>&1; then
        cat "$OUT/programs.log"
        echo "FAILED: matrix.c of $cc (the link)"
        exit 1
    fi
done

# 2. The kernels

# holds DISK IMAGE: the kernel on DISK equals IMAGE, in its size in the
# header at 1 KB, after the magic number and the load address, and in its
# bytes from the sector 1 on
holds()
{
    holds_size=$(wc -c < "$2")
    [ "$(od -A n -t u4 -j 1032 -N 4 "$1")" -eq "$holds_size" ] &&
        tail -c +4097 "$1" | head -c "$holds_size" | cmp -s - "$2"
}

# kernel CC: builds and checks the kernel of CC, and makes its disk for QEMU
kernel()
{
    kernel_dir=$KGDB/build/$1
    if ! JOBS=$KERNEL_JOBS sh $KGDB/build.sh CC=$1 > "$OUT/kernel-$1.log" 2>&1; then
        tail -20 "$OUT/kernel-$1.log"
        fail "the $1 kernel (build.sh)"
        return 1
    fi
    kernel_sections=$("$LLVM/bin/llvm-readelf" -S "$kernel_dir/vmlinux")
    for section in .debug_info .debug_abbrev .debug_line .debug_str .debug_frame; do
        case $kernel_sections in
        *" $section "*) ;;
        *) fail "the $1 kernel: vmlinux has no $section"; return 1 ;;
        esac
    done
    for option in CONFIG_DEBUG_INFO=y CONFIG_KGDB=y CONFIG_KGDB_SERIAL_CONSOLE=y; do
        if ! grep -q -x "$option" "$kernel_dir/kernel/.config"; then
            fail "the $1 kernel: its .config has no $option"
            return 1
        fi
    done
    kernel_compiler=$("$LLVM/bin/llvm-readelf" -p .comment "$kernel_dir/vmlinux" |
        sed -n -e 's/.*\] *\(clang version [0-9.]*\)$/\1/p' \
            -e 's/.*\] *\(GCC: (GNU) [0-9.]*\)$/\1/p')
    case $1/$kernel_compiler in
    "clang/clang version "*|"gcc/GCC: (GNU) "*) ;;
    *) kernel_compiler=none ;;
    esac
    if [ "$(echo "$kernel_compiler" | wc -l)" -ne 1 ] || [ "$kernel_compiler" = none ]; then
        fail "the $1 kernel: the .comment of vmlinux names no single $1"
        return 1
    fi
    if ! sh $LINUX/boot/mkdisk.sh "$kernel_dir/Image" 0x00030000 0x00030000 \
            "$QEMU_CMDLINE" "$OUT/linux-$1.img" > "$OUT/kernel-$1.log" 2>&1; then
        cat "$OUT/kernel-$1.log"
        fail "the $1 kernel (the disk for QEMU)"
        return 1
    fi
    for disk in "$kernel_dir/disk.img" "$OUT/linux-$1.img"; do
        if ! holds "$disk" "$kernel_dir/Image"; then
            fail "the $1 kernel: the kernel on $disk differs from Image"
            return 1
        fi
    done
    pass "the $1 kernel: the debug sections and kgdb, built by $kernel_compiler, and Image on both disks"
}

kernel clang
kernel gcc

# rach2_kernel CC: builds Rach2 with its debug server and its disk by CC, in
# rach2-CC; the debug information of the kernel and of the programs names
# the files from ../asc2-rach2, where the compiler runs
rach2_kernel()
{
    rach2_dir=$OUT/rach2-$1
    case $1 in
    clang)
        rach2_cc="$PROJECT/asc2-llvm/build/bin/clang --target=alm -O2 -ffreestanding -g"
        rach2_lib=$PROJECT/asc2-llvm/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
        ;;
    gcc)
        rach2_cc="$PROJECT/asc2-gcc/build/install/bin/alm-elf-gcc -O2 -ffreestanding"
        rach2_cc="$rach2_cc -fno-isolate-erroneous-paths-dereference -g"
        rach2_lib=$("$GCC" -print-libgcc-file-name)
        ;;
    esac
    if ! make -C $RACH2 -j4 BUILD_DIR="$rach2_dir" TCC="$rach2_cc" LIBTCC1="$rach2_lib" \
            PROGRAM_LDFLAGS="-nostdlib -Wl,-T,$PROJECT/asc2-llvm/test/link/program.ld" \
            TOOLCHAIN= GDB_SERVER=1 "$rach2_dir/rach2.bin" "$rach2_dir/debug.img" \
            > "$OUT/rach2-$1.log" 2>&1; then
        tail -20 "$OUT/rach2-$1.log"
        fail "Rach2 of $1 with its debug server (the build)"
        return 1
    fi
    rach2_sections=$("$LLVM/bin/llvm-readelf" -S "$rach2_dir/rach2.elf" "$rach2_dir/bin/ish")
    for section in .debug_info .debug_line; do
        if [ "$(echo "$rach2_sections" | grep -c " $section ")" -ne 2 ]; then
            fail "Rach2 of $1: rach2.elf or bin/ish has no $section"
            return 1
        fi
    done
    pass "Rach2 of $1: the debug sections of the kernel and of the shell"
}

rach2_kernel clang
rach2_kernel gcc

# 3. The cells

# The ends of the sessions on each server. The firmware runs on to its
# park with its status in r0, 0x600d for the right sums, and the server
# ends when the debugger detaches. The program of qemu-alm runs to its
# exit. Under kgdb the kernel runs on to the stop in kgdb that /kgdb/open
# makes. In QEMU the kernel runs on alone, and matrix.sh stops QEMU.
printf '%s\n' delete continue 'print/x $r0' detach > "$OUT/park.gdb"
printf '%s\n' 'breakpoint delete -f' continue 'register read r0' detach > "$OUT/park.lldb"
printf '%s\n' delete continue > "$OUT/exit.gdb"
printf '%s\n' 'breakpoint delete -f' continue > "$OUT/exit.lldb"
printf '%s\n' delete continue detach > "$OUT/kgdb.gdb"
printf '%s\n' 'breakpoint delete -f' continue detach > "$OUT/kgdb.lldb"
printf '%s\n' detach > "$OUT/alone.gdb"
printf '%s\n' detach > "$OUT/alone.lldb"
# On Rach2 the kernel runs on to the shell's prompt, which the server sends
# in packets, and console.py sends Ctrl-C a second later. The stop is in
# wait_for_interrupt, at its `hlt` or after it, so its address is not
# printed. The session has taken its breakpoints away. console.py types
# `exit` at the shell after the detach.
printf '%s\n' 'echo == shell\n' 'set print address off' continue backtrace \
    'echo == end\n' detach > "$OUT/shell.gdb"
printf '%s\n' '# == shell' 'settings set stop-disassembly-display never' \
    'settings set frame-format "frame #${frame.index}: ${module.file.basename}{`${function.name-with-args}}{ at ${line.file.basename}:${line.number}{:${line.column}}}\n"' \
    continue bt '# == end' detach > "$OUT/shell.lldb"

# The command that proxy.py starts for LLDB, which has no `target remote`:
# it takes the address from the line that proxy.py writes into the file of
# @CONNECT@.
LLDB_KGDB='exec "$1" -b -o "target create $2" \
    -o "gdb-remote $(sed -n "s/^target remote //p" "$3")" \
    -o "settings set interpreter.stop-command-source-on-error false" \
    -s "$4" -s "$5"'

# listen FIFO WORDS: reads the first line that a server writes into FIFO,
# within LISTEN_TIMEOUT seconds, keeps the rest in FIFO.log, and sets port
# to the line's last word when the line begins with WORDS
listen()
{
    exec 3< "$1"
    line=$(timeout $LISTEN_TIMEOUT sh -c 'IFS= read -r line && echo "$line"' <&3)
    cat <&3 > "$1.log" &
    exec 3<&-
    port=${line##* }
    case "$line" in
    "$2 "*) return 0 ;;
    esac
    echo "no port: '$line'"
    return 1
}

# socket PATH: waits up to LISTEN_TIMEOUT seconds for the Unix socket PATH,
# where QEMU listens; QEMU writes nothing when it does
socket()
{
    if ! timeout $LISTEN_TIMEOUT sh -c 'while [ ! -S "$1" ]; do sleep 0.1; done' \
            sh "$1"; then
        echo "no socket: $1"
        return 1
    fi
}

# serve SERVER PROGRAM CELL: starts SERVER with PROGRAM held before its
# first instruction, and sets server to its PID and address to where it
# listens, 127.0.0.1:PORT or the path of a Unix socket
serve()
{
    rm -f "$OUT/listen" "$OUT/socket"
    address=$socket_path
    case $1/$2 in
    asc_gdb/*)
        mkfifo "$OUT/listen" || return 1
        $GDBSTUB/asc_gdb -g 0 -n $FIRMWARE_BOUND -o "$OUT/$3.console" \
            "$OUT/$2.bin" 2> "$OUT/listen" &
        server=$!
        # asc_gdb takes a free port and names it on stderr
        listen "$OUT/listen" "Waiting for a debugger on port" || return 1
        address=127.0.0.1:$port
        return 0
        ;;
    qemu/linux-*)
        "$QEMU" -M asc2,max-retired=0 -m 8M -display none -monitor none \
            -serial "file:$OUT/$3.console" -bios "$LOADER" \
            -drive "file=$OUT/$2.img,format=raw" -S \
            -gdb "unix:$address,server=on,wait=off" \
            < /dev/null > "$OUT/$3.server" 2>&1 &
        ;;
    qemu/*)
        "$QEMU" -M asc2 -display none -monitor none \
            -serial "file:$OUT/$3.console" -bios "$OUT/$2.bin" -S \
            -gdb "unix:$address,server=on,wait=off" \
            < /dev/null > "$OUT/$3.server" 2>&1 &
        ;;
    qemu-alm/*)
        "$QEMU_ALM" -g "$address" "$OUT/$2" < /dev/null > "$OUT/$3.console" 2>&1 &
        ;;
    esac
    server=$!
    socket "$address"
}

# stop: ends the server that a session has left
stop()
{
    [ -z "$server" ] || kill $server 2> /dev/null
    [ -z "$server" ] || wait $server 2> /dev/null
    server=
}

# debug DEBUGGER CELL TARGET SCRIPT END: runs SCRIPT of test/matrix and then
# the commands of END on TARGET, connected to the server at $address, with
# the output in CELL.raw, and returns the debugger's status
debug()
{
    case $1 in
    gdb)
        timeout $SESSION_TIMEOUT "$GDB" -nx -batch "$3" \
            -ex "target remote $address" -x "$HERE/$4.gdb" -x "$OUT/$5.gdb"
        ;;
    lldb)
        case $address in
        */*) debug_connect="process connect --plugin gdb-remote unix-connect://$address" ;;
        *) debug_connect="gdb-remote $address" ;;
        esac
        timeout $SESSION_TIMEOUT "$LLDB" -b -o "target create $3" \
            -o "$debug_connect" \
            -o "settings set interpreter.stop-command-source-on-error false" \
            -s "$HERE/$4.lldb" -s "$OUT/$5.lldb"
        ;;
    esac > "$OUT/$2.raw" 2>&1
}

# kgdb DEBUGGER CELL CC: boots the kernel of CC in asc_gdb_8m through
# proxy.py of the kgdb test, which starts the debugger on the console once
# kgdb waits, with the output in CELL.raw, and returns the proxy's status,
# which is the debugger's when the console ends in the shell's prompt
kgdb()
{
    kgdb_cell=$2
    kgdb_dir=$KGDB/build/$3
    case $1 in
    gdb)
        set -- "$GDB" -nx -batch "$kgdb_dir/vmlinux" -x "@CONNECT@$OUT/connect" \
            -x "$HERE/kernel.gdb" -x "$OUT/kgdb.gdb"
        ;;
    lldb)
        set -- sh -c "$LLDB_KGDB" sh "$LLDB" "$kgdb_dir/vmlinux" "@CONNECT@$OUT/connect" \
            "$HERE/kernel.lldb" "$OUT/kgdb.lldb"
        ;;
    esac
    python3 -I "$KGDB/proxy.py" "$OUT/$kgdb_cell.console" $KGDB_TIMEOUT "$@" -- \
        $GDBSTUB/asc_gdb_8m -r -c 0 -n $KERNEL_BOUND -d "$kgdb_dir/disk.img" \
        "$LOADER" > "$OUT/$kgdb_cell.raw" 2>&1
}

# rach2 DEBUGGER SERVER CELL CC: boots Rach2 of CC on SERVER through
# console.py, which starts the debugger on the console once the server
# waits, with the output in CELL.raw, and returns the proxy's status,
# which is the debugger's when the kernel has said goodbye
rach2()
{
    rach2_debugger=$1
    rach2_cell=$3
    rach2_dir=$OUT/rach2-$4
    case $2 in
    asc_gdb)
        set -- $GDBSTUB/asc_gdb -r -c 0 -n $KERNEL_BOUND -d "$rach2_dir/debug.img" \
            "$rach2_dir/rach2.bin"
        ;;
    qemu)
        set -- "$QEMU" -M asc2,max-retired=$KERNEL_BOUND -display none -monitor none \
            -serial tcp:127.0.0.1:@PORT@ -bios "$rach2_dir/rach2.bin" \
            -drive "file=$rach2_dir/debug.img,format=raw"
        ;;
    esac
    sed "s|@BIN@|$rach2_dir/bin|" "$HERE/rach2.$rach2_debugger" \
        > "$OUT/$rach2_cell.$rach2_debugger"
    case $rach2_debugger in
    gdb)
        set -- "$GDB" -nx -batch "$rach2_dir/rach2.elf" -x "@CONNECT@$OUT/connect" \
            -x "$OUT/$rach2_cell.gdb" -x "$OUT/shell.gdb" -- "$@"
        ;;
    lldb)
        set -- sh -c "$LLDB_KGDB" sh "$LLDB" "$rach2_dir/rach2.elf" "@CONNECT@$OUT/connect" \
            "$OUT/$rach2_cell.lldb" "$OUT/shell.lldb" -- "$@"
        ;;
    esac
    python3 -I test/console.py "$OUT/$rach2_cell.console" $RACH2_TIMEOUT "$@" \
        > "$OUT/$rach2_cell.raw" 2>&1
}

# normalize CELL: CELL.raw into CELL.out, with the scratch folder as TMP,
# the paths from the project's folder, and as words what changes from run
# to run: the TCP port, the PID of the process of qemu-alm, the threads of
# kgdb, which are the kernel's PIDs and depend on when the debugger came,
# without GDB's notes of new threads, and the address of the user's file
# name that a kernel opens, on a stack that Linux places at random
normalize()
{
    sed -e '/^\[New Thread [0-9]* (id [0-9]*)\]$/d' \
        -e '/^\[Switching to thread [0-9]* (Thread [0-9]*)\]$/d' \
        -e "s|$OUT|TMP|g" -e "s|$socket_path|TMP/socket|g" -e "s|$PROJECT/||g" \
        -e 's/127\.0\.0\.1:[0-9][0-9]*/127.0.0.1:PORT/g' \
        -e 's/\([Pp]rocess\) [0-9][0-9]*/\1 N/g' \
        -e 's/\([Tt]hread #*\)[0-9][0-9]*/\1N/g' \
        -e 's/filename=0x[0-9a-f]*/filename=0x.../g' \
        -e 's/filename=[0-9][0-9]*,/filename=N,/g' \
        "$OUT/$1.raw" > "$OUT/$1.out"
}

# part NAME FILE: the lines of the part NAME of a session's output, from
# its marker to the next; `connect` is what comes before the first marker
part()
{
    awk -v name="$1" 'BEGIN { part = "connect" }
        /^(\(lldb\) # )?== [a-z0-9\/]+$/ { part = $NF; next }
        part == name { print }' "$2"
}

# cell DEBUGGER SERVER PROGRAM: runs the session of the cell, compares it
# with its expected file and prints its row of the table
cell()
{
    cell_name=$1-$2-$3
    cell_expect=$HERE/$cell_name.expect
    case $2/$3 in
    kgdb/*) cell_end=kgdb ;;
    qemu/linux-*) cell_end=alone ;;
    qemu-alm/*) cell_end=exit ;;
    *) cell_end=park ;;
    esac
    case $3 in
    linux-*)
        cell_script=kernel
        cell_target=$KGDB/build/${3#linux-}/vmlinux
        ;;
    musl-*)
        cell_script=program
        cell_target=$OUT/$3
        ;;
    *)
        cell_script=program
        cell_target=$OUT/$3.elf
        ;;
    esac
    : > "$OUT/$cell_name.raw"
    cell_status=1
    if [ $2 = kgdb ]; then
        kgdb $1 $cell_name ${3#linux-}
        cell_status=$?
    elif [ ${3%-*} = rach2 ]; then
        rach2 $1 $2 $cell_name ${3#rach2-}
        cell_status=$?
    elif serve $2 $3 $cell_name > "$OUT/$cell_name.raw" 2>&1; then
        debug $1 $cell_name "$cell_target" $cell_script $cell_end
        cell_status=$?
    fi
    stop
    normalize $cell_name
    [ -f "$cell_expect" ] || cell_expect=/dev/null
    cell_row=$(printf '%-9s%-10s%-13s' $1 $2 $3)
    for op in $PARTS; do
        part $op "$cell_expect" > "$OUT/expect.part"
        part $op "$OUT/$cell_name.out" > "$OUT/out.part"
        if ! cmp -s "$OUT/expect.part" "$OUT/out.part"; then
            cell_mark=DIFF
        else
            case " $UNSUPPORTED " in
            *" $2:$op "*) cell_mark=n/a ;;
            *) cell_mark=ok ;;
            esac
        fi
        cell_row="$cell_row$(printf '%-8s' $cell_mark)"
    done
    if [ $cell_status -eq 0 ] && cmp -s "$cell_expect" "$OUT/$cell_name.out"; then
        echo "${cell_row}passed"
        return 0
    fi
    echo "${cell_row}FAILED"
    failed=1
    {
        if [ $cell_status -ne 0 ]; then
            echo "FAILED: $cell_name, the session ended with $cell_status"
        else
            echo "FAILED: $cell_name, the output differs from $cell_expect"
        fi
        diff "$cell_expect" "$OUT/$cell_name.out" | head -40
    } >> "$OUT/report"
}

printf '%-9s%-10s%-13s' debugger server program
printf '%-8s' $PARTS
echo result
for debugger in gdb lldb; do
    for program in clang gcc; do
        cell $debugger asc_gdb $program
    done
    for program in clang gcc linux-clang linux-gcc; do
        cell $debugger qemu $program
    done
    for program in linux-clang linux-gcc; do
        cell $debugger kgdb $program
    done
    if [ -n "$QEMU_ALM" ]; then cell $debugger qemu-alm musl-clang; fi
done

# 4. Rach2's debug server, with the parts of its session
PARTS=$RACH2_PARTS
echo
printf '%-9s%-10s%-13s' debugger server program
printf '%-8s' $PARTS
echo result
for debugger in gdb lldb; do
    for place in asc_gdb qemu; do
        for program in rach2-clang rach2-gcc; do
            cell $debugger $place $program
        done
    done
done
[ ! -f "$OUT/report" ] || cat "$OUT/report"

# 5. The walk
check="GDB unwinds at every instruction of outer, middle and inner at -O2"
if serve asc_gdb clang walk > "$OUT/walk.raw" 2>&1; then
    debug gdb walk "$OUT/clang.elf" walk park
    walk_status=$?
    stop
    normalize walk
    if [ $walk_status -ne 0 ]; then
        tail -20 "$OUT/walk.out"
        fail "$check (GDB exited with $walk_status)"
    elif cmp -s $HERE/walk.expect "$OUT/walk.out"; then
        pass "$check"
    else
        diff $HERE/walk.expect "$OUT/walk.out" | head -40
        fail "$check (the output differs from $HERE/walk.expect)"
    fi
else
    stop
    cat "$OUT/walk.raw"
    fail "$check (asc_gdb)"
fi

if [ $failed -ne 0 ]; then
    exit 1
fi
echo "matrix: every cell and the walk passed"

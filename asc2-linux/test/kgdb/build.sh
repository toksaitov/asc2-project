#!/bin/sh
#
# build.sh: builds the MMU kernel with kgdb and the boot disk that
# `run.sh` starts it from.
#
# Usage: sh test/kgdb/build.sh [CC=clang|gcc]
#
# The tree is copied and patched as `make tree` does for every kernel, and
# configured as `alm_defconfig` with `kgdb.config` and debug information on
# top. The initramfs is the BusyBox root with the programs of this folder and
# `/kgdb-init`, which the command line names. The kernel waits for GDB on
# ttyS0 before it starts init. The output goes to `build/CC` of this folder:
# `vmlinux` with its symbols, `Image` and `disk.img`. The same disk boots the
# board from the flash of its bridge, so the script refuses a disk of more
# sectors than the board has for it, `BOARD_SECS` of asc2-tests/linux-mmu.

set -e

CC=clang
for arg in "$@"; do
	case $arg in
	CC=clang|CC=gcc) CC=${arg#CC=} ;;
	*) echo "Invalid argument: '$arg'" >&2; exit 1 ;;
	esac
done

HERE=$(cd "$(dirname "$0")" && pwd)
LINUX_DIR=$(cd "$HERE/../.." && pwd)
SRC=$LINUX_DIR/build/linux-6.18.65
LLVM=$(cd "$LINUX_DIR/../asc2-llvm/build/bin" && pwd)/
SYSROOT=$LINUX_DIR/../asc2-musl/build/sysroot
UAPI=$LINUX_DIR/rootfs/build/uapi
OUT=$HERE/build/$CC
JOBS=${JOBS:-12}
CMDLINE="kgdboc=ttyS0,115200 kgdbwait rdinit=/kgdb-init"
SECTOR=4096
BOARD_SECS=920

make -s -C "$LINUX_DIR" tree TOOLCHAIN=$CC
make -s -C "$LINUX_DIR/rootfs" all
make -s -C "$LINUX_DIR/boot" all
KTOOLS=$(make -s --no-print-directory -C "$LINUX_DIR" ktools TOOLCHAIN=$CC)
mkdir -p "$OUT/kernel"

# The test programs, built and linked as BusyBox is.
MUSL_CC="${LLVM}clang --target=alm -fhosted -nostdinc -isystem $SYSROOT/include
	-isystem $UAPI/include -isystem ${LLVM}../lib/clang/23/include
	-D__linux__ -D__unix__ -O2 -Wl,--image-base=0x00400000
	$SYSROOT/lib/crt1.o $SYSROOT/lib/crti.o -L$SYSROOT/lib"
MUSL_LIBS="-lc $SYSROOT/lib/crtn.o"
for prog in open int3 invalid; do
	$MUSL_CC -g -o "$OUT/$prog" "$HERE/$prog.c" $MUSL_LIBS
done

LIST=$OUT/initramfs.list
cp "$LINUX_DIR/rootfs/build/initramfs.list" "$LIST"
cat >> "$LIST" <<END
file /kgdb-init $HERE/init.sh 755 0 0
dir /kgdb 755 0 0
file /kgdb/name $HERE/name 644 0 0
file /kgdb/open $OUT/open 755 0 0
file /kgdb/int3 $OUT/int3 755 0 0
file /kgdb/invalid $OUT/invalid 755 0 0
END

KMAKE="make -C $SRC ARCH=alm $KTOOLS O=$OUT/kernel"
$KMAKE -s alm_defconfig kgdb.config
"$SRC/scripts/config" --file "$OUT/kernel/.config" \
	--set-str INITRAMFS_SOURCE "$LIST"
$KMAKE -s olddefconfig
$KMAKE -s -j"$JOBS" Image vmlinux

cp "$OUT/kernel/vmlinux" "$OUT/vmlinux"
cp "$OUT/kernel/arch/alm/boot/Image" "$OUT/Image"
rm -f "$OUT/disk.img"
sh "$LINUX_DIR/boot/mkdisk.sh" "$OUT/Image" 0x00030000 0x00030000 \
	"$CMDLINE" "$OUT/disk.img"
secs=$(($(wc -c < "$OUT/disk.img") / SECTOR))
if [ $secs -gt $BOARD_SECS ]; then
	rm -f "$OUT/disk.img"
	echo "Invalid disk: $secs sectors of 4 KB, more than the $BOARD_SECS of the board" >&2
	exit 1
fi
echo "Built $OUT/vmlinux and $OUT/disk.img, $secs sectors of 4 KB"

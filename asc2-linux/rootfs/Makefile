# Builds the root file system of Linux on Alm with the MMU: BusyBox, linked
# statically with the musl of `asc2-musl`, which it builds first, and the
# files of `etc/`, which mirrors the paths of the root. BusyBox's release is
# kept as its original archive, outside the repository. The build checks the
# archive by its SHA-256 and by the signature of its maintainer, unpacks it,
# configures it from `../user/busybox.config` and builds it with the clang of
# `asc2-llvm`.
# The same tree in `build/root` gives two images:
#
#     build/initramfs.list the list of the kernel's initramfs, in the format
#                          of `usr/gen_init_cpio`, for INITRAMFS_SOURCE
#     build/rootfs.ext2    an ext2 file system for the bridge's disk, which
#                          `mkpart.sh` puts on a disk of `boot/mkdisk.sh`

FOLDER_VARIABLES=BUILD DIST LINUX_SRC LLVM MUSL OUT ROOT SRC SYSROOT UAPI
include ../../folders.mk

VERSION=1.38.0
TARBALL=busybox-$(VERSION).tar.bz2
SHA256=34f9ea6ff8636f2c9241153b9114eefa9e65674a45318ae1ef95bb5f31c53bb2
URL=https://busybox.net/downloads/$(TARBALL)

# The key that signs BusyBox's releases, `vda_pubkey.gpg` of busybox.net,
# and its fingerprint, which the signature must name.
KEY=busybox.pub
FINGERPRINT=C9E9416F76E610DBD09D040F47B70C55ACC9965B

BUILD=$(abspath build)
SRC=$(BUILD)/busybox-$(VERSION)
OUT=$(BUILD)/busybox
ROOT=$(BUILD)/root
CONFIG=../user/busybox.config

# The recipes take BUILD and the paths of the clone as single words, so a
# space would split them, and an empty BUILD would put the tree at /root,
# which the tree's recipe removes: both are refused before anything runs.
# Each is counted alone, so that an empty one and a split one do not make
# up the count together, and BUILD must have no space around it.
ifneq ($(words $(BUILD))$(words $(abspath ../..)),11)
$(error BUILD is empty or has a space, or the path of the clone has a space: nothing was done)
endif
ifneq "$(BUILD)" "$(strip $(BUILD))"
$(error BUILD has a space around it, which would split the paths of the recipes: nothing was done)
endif

# The build downloads the archive from busybox.net into `build/dist`;
# `make DIST=directory`, or DIST in the environment, takes it from a
# directory that holds it already.
DIST?=$(BUILD)/dist

LLVM=$(abspath ../../asc2-llvm/build/bin)
MUSL=$(abspath ../../asc2-musl)
SYSROOT=$(MUSL)/build/sysroot
LINUX_SRC=$(abspath ..)/build/linux-6.18.65
UAPI=$(BUILD)/uapi

# The size of the ext2 image, which holds the root and room for files.
EXT2_SIZE=8M

# BusyBox's own Makefile, with its output in `build/busybox`. musl's headers
# and the kernel's UAPI headers replace the host's, and the program is
# linked as the programs of `asc2-musl`'s tests are: musl's start files
# around `libc.a`, at 0x00400000.
BB_MAKE=$(MAKE) -C $(SRC) O=$(OUT) HOSTCC=gcc \
	CC='$(LLVM)/clang --target=alm' AR=$(LLVM)/llvm-ar NM=$(LLVM)/llvm-nm \
	STRIP=$(LLVM)/llvm-strip OBJCOPY=$(LLVM)/llvm-objcopy OBJDUMP=$(LLVM)/llvm-objdump \
	CONFIG_EXTRA_CFLAGS='-fhosted -nostdinc -isystem $(SYSROOT)/include -isystem $(UAPI)/include -D__linux__ -D__unix__' \
	CFLAGS_busybox='-Wl,--image-base=0x00400000 $(SYSROOT)/lib/crt1.o $(SYSROOT)/lib/crti.o -L$(SYSROOT)/lib' \
	CONFIG_EXTRA_LDLIBS='"c :crtn.o"'

OURS=$(shell find etc bin -type f)

.PHONY: all
all: $(BUILD)/initramfs.list $(BUILD)/rootfs.ext2

$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	curl -fL -o $@.part $(URL)
	mv $@.part $@

$(DIST)/$(TARBALL).sig:
	mkdir -p $(DIST)
	curl -fL -o $@.part $(URL).sig
	mv $@.part $@

# The marker file is newer than the archive when the tree is unpacked. gpgv
# checks the signature against a keyring of the one key and starts no agent.
$(SRC)/.unpacked: $(DIST)/$(TARBALL) $(DIST)/$(TARBALL).sig $(KEY)
	rm -rf "$(SRC)" "$(BUILD)/gnupg"
	mkdir -p $(BUILD)/gnupg
	chmod 700 $(BUILD)/gnupg
	(shasum -a 256 $(DIST)/$(TARBALL) 2> /dev/null || sha256sum $(DIST)/$(TARBALL)) | grep -q '^$(SHA256) '
	gpg --homedir $(BUILD)/gnupg --batch --dearmor < $(KEY) > $(BUILD)/gnupg/busybox.gpg
	gpgv --homedir $(BUILD)/gnupg --keyring $(BUILD)/gnupg/busybox.gpg --status-fd 1 \
		$(DIST)/$(TARBALL).sig $(DIST)/$(TARBALL) 2> /dev/null | \
		grep -q '^\[GNUPG:\] VALIDSIG $(FINGERPRINT) '
	tar -xjf $(DIST)/$(TARBALL) -C $(BUILD)
	touch $@

# The configuration is `make allnoconfig` with the lines of the fragment in
# place of its own, and `make oldconfig` takes the default of every option
# that the fragment brings in. Every line of the fragment must hold after;
# the marker is written only then, so a build after a failed check makes the
# configuration again. A deleted `.config` makes it again too: the rule of
# `.config` has no recipe, so make counts a missing file as changed.
$(OUT)/.configured: $(SRC)/.unpacked $(CONFIG) $(OUT)/.config
	mkdir -p $(OUT)
	$(BB_MAKE) allnoconfig > /dev/null
	sed -n -e 's/^\(CONFIG_[A-Z0-9_]*\)=.*/\1/p' -e 's/^# \(CONFIG_[A-Z0-9_]*\) is not set$$/\1/p' \
		$(CONFIG) > $(OUT)/fragment.names
	grep -v -w -F -f $(OUT)/fragment.names $(OUT)/.config > $(OUT)/.config.merged
	grep '^CONFIG_\|^# CONFIG_' $(CONFIG) >> $(OUT)/.config.merged
	mv $(OUT)/.config.merged $(OUT)/.config
	yes '' | $(BB_MAKE) oldconfig > /dev/null
	@grep '^CONFIG_\|^# CONFIG_' $(CONFIG) | while read -r line; do \
		grep -q -x -F "$$line" $(OUT)/.config || \
			{ echo "Failed to configure BusyBox: '$$line' does not hold"; exit 1; }; \
	done
	touch $@

$(OUT)/.config:

# The kernel's tree, whose marker is newer than every file of the port once
# the tree has them. Only the kernel's Makefile knows those files, so make
# always asks it, and then reads the time of the marker.
$(LINUX_SRC)/.copied: FORCE
	$(MAKE) -C .. tree

.PHONY: FORCE
FORCE:

# The kernel's headers for programs, which BusyBox includes beside musl's.
# They are installed again into an empty directory whenever the kernel's
# tree changes, so a header that the port no longer has is gone.
$(UAPI)/.installed: $(LINUX_SRC)/.copied
	rm -rf "$(UAPI)" "$(BUILD)/uapi-build"
	$(MAKE) -C $(LINUX_SRC) ARCH=alm HOSTCC=gcc O=$(BUILD)/uapi-build \
		INSTALL_HDR_PATH=$(UAPI) headers_install > /dev/null
	touch $@

# musl's Makefile and BusyBox's own know what is out of date; musl is built
# first, with the same clang. BusyBox's Makefile does not know musl's files,
# so a sysroot newer than the program makes it build every object again.
.PHONY: $(OUT)/busybox
$(OUT)/busybox: $(OUT)/.configured $(UAPI)/.installed
	$(MAKE) -C $(MUSL) LLVM=$(LLVM)
	if [ -f $@ ] && [ -n "$$(find $(SYSROOT) -newer $@ | head -n 1)" ]; then \
		$(BB_MAKE) clean > /dev/null; \
	fi
	$(BB_MAKE) busybox busybox.links

# The root: BusyBox and a link to it for each program, the files of `etc/`,
# the empty directories that `etc/init.d/rcS` mounts on, `/tmp` and `/root`,
# and `/init`, which the kernel runs from an initramfs and which BusyBox
# runs as `init`. The images take each mode from the tree, so the modes are
# set here, as a system has them, and not left to the umask of the build:
# 755 for the directories and programs, 644 for the other files, 700 for
# `/root`, and 1777 for `/tmp`. A directory takes the setgid bit of its
# parent, and GNU chmod keeps it under these modes, so the special bits are
# cleared first.
$(BUILD)/root.made: $(OUT)/busybox $(OURS)
	rm -rf "$(ROOT)"
	$(BB_MAKE) CONFIG_PREFIX=$(ROOT) install > /dev/null
	cp -R etc $(ROOT)/
	cp bin/take $(ROOT)/bin/
	mkdir -p $(ROOT)/dev $(ROOT)/proc $(ROOT)/sys $(ROOT)/mnt $(ROOT)/tmp $(ROOT)/root
	chmod -R a-st $(ROOT)
	chmod -R u=rwX,go=rX $(ROOT)
	chmod 755 $(ROOT)/etc/init.d/rcS $(ROOT)/bin/take
	chmod 700 $(ROOT)/root
	chmod 1777 $(ROOT)/tmp
	ln -s bin/busybox $(ROOT)/init
	touch $@

$(BUILD)/initramfs.list: $(BUILD)/root.made mklist.sh
	sh mklist.sh $(ROOT) > $@

# Every file of the image belongs to root: under fakeroot, mke2fs sees uid
# and gid 0. The blocks are of 4 KB, the size of the disk's sectors.
$(BUILD)/rootfs.ext2: $(BUILD)/root.made
	rm -f $@
	fakeroot mke2fs -q -t ext2 -b 4096 -d $(ROOT) $@ $(EXT2_SIZE)

.PHONY: clean
clean:
	rm -rf "$(BUILD)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

# Under the GNU General Public License v2 or later, as QEMU is.
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds QEMU for Alm, the instruction set of the Almurut II SoC: the
# machine `qemu-system-alm -M asc2` and, on Linux, the user mode `qemu-alm`,
# which runs a Linux program of Alm on the kernel of the host. The QEMU
# release is taken as its original archive. The build checks it, unpacks
# it, changes it with `alm-qemu.patch` (the lists that all targets share,
# a RAM size that `-m` gives exactly to the machine that asks for it, which
# QEMU would round to 8 KB, whether a debugger is attached, the mark of a
# debugger's access to physical memory and the refusal of its write to a
# ROM, and the stack, the code pages and the thread pointer of the user
# mode), copies
# the files of Alm into the tree, and compiles it into `build/obj`. The
# programs are left in `build/obj`; `make install PREFIX=directory` puts
# them, with the files they read, in the prefix. The SDK links its host
# libraries statically. With BUILD_DEPS=yes, the tree build loads glib and
# pixman from the absolute path of its build/deps directory.

FOLDER_VARIABLES=BUILD DEPS DIST OBJ PREFIX SRC
include ../folders.mk

VERSION=11.1.4
TARBALL=qemu-$(VERSION).tar.xz
SHA256=2ec793f6eb71425797906837e05f7539df2ba580810d5bcfcbb06f2dc9b07458
URL=https://download.qemu.org/$(TARBALL)

BUILD=build
# The removals take BUILD as one name: an empty BUILD would put them at the
# root, and `clean` would remove /tmp, so BUILD must be one word with no
# space around it.
ifneq ($(words $(BUILD)),1)
$(error BUILD is empty or has a space: nothing was done)
endif
ifneq "$(BUILD)" "$(strip $(BUILD))"
$(error BUILD has a space around it, which would split the paths of the recipes: nothing was done)
endif
SRC=$(BUILD)/qemu-$(VERSION)
OBJ=$(BUILD)/obj
PREFIX=$(BUILD)/install
JOBS=4

# ccache keeps the object files, so a second build of the same sources
# only links. configure names the compiler to meson itself, so it is given
# ccache as part of the compiler. Its cache is where CCACHE_DIR in the
# environment says, or ccache's own directory. Without ccache every file
# is compiled.
CCACHE=$(shell command -v ccache 2> /dev/null)

# The archive is 140 MB and is not kept in the repository. It is
# downloaded into `build/dist`; `make DIST=directory`, or DIST in the
# environment, takes it from a directory that holds it already.
DIST?=$(BUILD)/dist

# The files of Alm, kept here and copied over the unpacked tree. gdb-xml/
# goes to gdbstub/gdb-xml/ of the tree, where QEMU keeps the descriptions
# of every target.
OWN=configs hw include linux-user target
OWN_FILES=$(shell find $(OWN) gdb-xml -type f)

# The user mode turns the system calls of the program into those of the
# host's kernel, so it is built on Linux alone.
ifeq ($(shell uname -s),Linux)
TARGETS=alm-softmmu,alm-linux-user
PROGRAMS=qemu-system-alm qemu-alm
else
TARGETS=alm-softmmu
PROGRAMS=qemu-system-alm$(if $(filter Windows_NT,$(OS)),.exe)
endif

# HOST_FLAGS are the options that a package of the SDK adds for its host.
CONFIGURE_FLAGS=--target-list=$(TARGETS) \
                --disable-docs \
                --disable-werror \
                $(if $(CCACHE),--cc="ccache cc") \
                $(HOST_FLAGS)
HOST_FLAGS=

.PHONY: all
all: $(OBJ)/.built

include deps.mk

$(OBJ)/.built: $(OBJ)/build.ninja $(OWN_FILES)
	$(MAKE) copy
	ninja -C $(OBJ) -j $(JOBS) $(PROGRAMS)
	touch $@

# The programs, and the keyboard layouts that `-k` names, as QEMU's own
# install lays them out: a program finds `share/qemu` from the place of its
# own file in `bin`. The machine of Alm reads no other file of QEMU.
.PHONY: install
install: $(OBJ)/.built
	mkdir -p $(PREFIX)/bin $(PREFIX)/share/qemu/keymaps
	cd $(OBJ) && cp $(PROGRAMS) $(abspath $(PREFIX))/bin/
	cp $(SRC)/pc-bios/keymaps/* $(PREFIX)/share/qemu/keymaps/
	rm -f $(PREFIX)/share/qemu/keymaps/meson.build

# A new tree or a change of this file, which holds the options of
# configure, configures QEMU again in an empty build/obj.
$(OBJ)/build.ninja: $(SRC)/.patched Makefile $(DEPS_BUILT)
	$(MAKE) copy
	rm -rf "$(OBJ)"
	mkdir -p $(OBJ)
	cd $(OBJ) && $(CONFIGURE_ENV) $(abspath $(SRC))/configure $(CONFIGURE_FLAGS)

# check FILE SUM: the shell command that succeeds when FILE has the
# SHA-256 SUM
check=(shasum -a 256 $(1) 2> /dev/null || sha256sum $(1)) | grep -q '^$(2) '

# download URL SUM: the commands of a rule that downloads URL into its
# target. The archive is downloaded under a name of this run alone and
# takes its own name only once its SHA-256 is SUM, so that neither a
# broken download nor another clone downloading into the same DIST leaves
# a bad archive under the name.
download=mkdir -p $(DIST); \
	part=$@.$$$$.part; \
	if curl -f -L -o $$part $(1) && $(call check,$$part,$(2)); then \
	    mv $$part $@; \
	else \
	    rm -f $$part; \
	    echo "Failed to download $(1) with its SHA-256" >&2; exit 1; \
	fi

$(DIST)/$(TARBALL):
	$(call download,$(URL),$(SHA256))

# Native Windows links cannot refer to an absent file. These folders of
# firmware sources and test tools hold such links, and the build reads
# none of them.
ifeq ($(OS),Windows_NT)
UNPACK_FLAGS=--exclude=roms/edk2 --exclude=roms/skiboot --exclude=roms/u-boot \
             --exclude=roms/u-boot-sam460ex --exclude=tests/lcitool
endif

# The archive is checked, then unpacked and patched beside the old tree,
# which is replaced only when the new one is whole: a bad archive or patch
# leaves the old tree as it was. `tar -m` gives every file the time of the
# unpacking, so that the build compiles them all again.
$(SRC)/.patched: $(DIST)/$(TARBALL) alm-qemu.patch windows-arm64.patch
	$(call check,$(DIST)/$(TARBALL),$(SHA256)) || \
	    { echo "Invalid SHA-256 of $(DIST)/$(TARBALL)" >&2; exit 1; }
	rm -rf "$(SRC).new"
	mkdir -p $(SRC).new
	tar -xJmf $(DIST)/$(TARBALL) -C $(SRC).new --strip-components=1 $(UNPACK_FLAGS)
	patch -s -d $(SRC).new -p1 < alm-qemu.patch
	patch -s -d $(SRC).new -p1 < windows-arm64.patch
	rm -rf "$(SRC)"
	mv $(SRC).new $(SRC)
	touch $@

# The files of Alm are copied into the unpacked tree before each build; a
# change is made here, never in `build/`. `cp -p` keeps their times, so
# ninja compiles only what changed.
.PHONY: copy
copy: $(SRC)/.patched
	rm -rf "$(SRC)/target/alm" "$(SRC)/hw/alm" "$(SRC)/linux-user/alm"
	cp -pR $(OWN) $(SRC)/
	cp -p gdb-xml/alm-*.xml $(SRC)/gdbstub/gdb-xml/

# The tests of the Alm port, which name each required check.
.PHONY: check
check: $(OBJ)/.built
	$(MAKE) -C test

# The archives in build/dist stay, so that the next build need not
# download them again.
.PHONY: clean
clean:
	rm -rf "$(SRC)" "$(SRC).new" "$(OBJ)" "$(DEPS)" "$(BUILD)/tmp" "$(BUILD)/dot" "$(BUILD)/install"

# A removal above puts SRC, OBJ before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(SRC)),1)
$(error SRC is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(SRC)" "$(strip $(SRC))"
$(error SRC has a space around it, which a removal would split: nothing was done)
endif
ifneq ($(words $(OBJ)),1)
$(error OBJ is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(OBJ)" "$(strip $(OBJ))"
$(error OBJ has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

# Under the GNU General Public License, version 3 or later, as GDB is.
# See COPYING3 for the license.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the debugger GDB for Alm, the instruction set of the Almurut II
# SoC. The GDB release is taken as its original archive. The build checks
# it, unpacks it, changes the files that all targets share with
# `alm-gdb.patch`, copies the files of Alm from `bfd/`, `opcodes/`,
# `include/` and `gdb/` into the tree, and compiles it into `build/obj`.
# The debugger is installed as `build/bin/alm-elf-gdb`.

FOLDER_VARIABLES=BUILD DIST OBJ SRC VERSION
include ../folders.mk

VERSION=18.1
TARBALL=gdb-$(VERSION).tar.xz
SHA256=cd9fc3fe2b47743840e42c1592d3d87f8302eb18639c0b8b4ba0898002e2348f
URL=https://ftp.gnu.org/gnu/gdb/$(TARBALL)
# ftpmirror.gnu.org sends a request on to a mirror of GNU; it is tried when
# ftp.gnu.org gives nothing
MIRROR=https://ftpmirror.gnu.org/gnu/gdb/$(TARBALL)

BUILD=build
SRC=$(BUILD)/gdb-$(VERSION)
OBJ=$(BUILD)/obj
JOBS=4

# The archive is 25 MB and is not kept in the repository. It is downloaded
# into `build/dist`; `make DIST=directory`, or DIST in the environment,
# takes it from a directory that holds it already.
DIST?=$(BUILD)/dist
# The recipes take these paths unquoted, so each must be one word, not empty,
# with no space in it or around it: the build stops before anything is done
define ONE_PATH_GUARD
ifneq ($$(words $$($(1))),1)
$$(error $(1) is empty or has a space, which the recipes would split: nothing was done)
endif
ifneq "$$($(1))" "$$(strip $$($(1)))"
$$(error $(1) has a space around it, which the recipes would split: nothing was done)
endif
endef
$(foreach path,CURDIR BUILD DIST SRC OBJ,$(eval $(call ONE_PATH_GUARD,$(path))))

# ccache keeps the object files, so a second build of the same sources only
# links. Its cache is where CCACHE_DIR in the environment says, or ccache's
# own directory. Without ccache every file is compiled.
CCACHE=$(shell command -v ccache 2> /dev/null)
HOST_CC=$(if $(CCACHE),ccache )$(CC)
HOST_CXX=$(if $(CCACHE),ccache )$(CXX)

# Alm is the only target, and the debugger the only program: the simulator,
# the server, the assembler, the linker and the binary tools of the tree are
# left out, since the emulator and LLVM are those of Alm. Python, Guile and
# the translations are no part of a debugger for the course. A warning of a
# newer compiler does not stop the build. HOST_FLAGS are the options that a
# package of the SDK adds for its host.
CONFIGURE_FLAGS=--target=alm-elf \
                --prefix=$(CURDIR)/$(BUILD) \
                --disable-sim \
                --disable-gdbserver \
                --disable-binutils \
                --disable-gas \
                --disable-ld \
                --disable-gprof \
                --disable-gprofng \
                --disable-nls \
                --disable-werror \
                --without-python \
                --without-guile \
                $(HOST_FLAGS)
HOST_FLAGS=

.PHONY: all
all: $(OBJ)/Makefile
	$(MAKE) -C $(OBJ) -j $(JOBS) all-gdb
	$(MAKE) -C $(OBJ) install-gdb

$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	curl -f -L -o $@.part $(URL) || curl -f -L -o $@.part $(MIRROR)
	mv $@.part $@

# The marker file is newer than the archive and the patch when the tree is
# unpacked and patched. `tar -m` gives every file the time of the unpacking,
# so that make configures and compiles the whole tree again after a change
# of the patch. The archive is checked first, so a bad one leaves the
# previous tree in place. The patch changes `configure` and `bfd-in2.h` with
# the files they are made from, since the tree regenerates them only in
# maintainer mode.
$(SRC)/.patched: $(DIST)/$(TARBALL) alm-gdb.patch
	(shasum -a 256 $(DIST)/$(TARBALL) 2> /dev/null || sha256sum $(DIST)/$(TARBALL)) | grep -q '^$(SHA256) '
	rm -rf "$(SRC)"
	mkdir -p $(BUILD)
	tar -xJmf $(DIST)/$(TARBALL) -C $(BUILD)
	patch -s -d $(SRC) -p1 < alm-gdb.patch
	touch $@

# The files of Alm are copied on every run with their times, so make
# compiles only the ones that have changed.
.PHONY: copy
copy: $(SRC)/.patched
	cp -pR bfd opcodes include gdb $(SRC)

# A change of this file configures the build again, since the options of
# `configure` are here, and so does a tree unpacked again.
$(OBJ)/Makefile: Makefile $(SRC)/.patched | copy
	rm -rf "$(OBJ)"
	mkdir -p $(OBJ)
	cd $(OBJ) && ../gdb-$(VERSION)/configure $(CONFIGURE_FLAGS) CC="$(HOST_CC)" CXX="$(HOST_CXX)"

# The C files of the target description's features, from which GDB builds
# its registers for a server that sends no description, are made from the
# copies in `gdb/features/` by the debugger itself, as GDB's own
# `gdb/features/Makefile` makes them: each feature is wrapped in a target of
# its own and printed by `maint print c-tdesc -single-feature`. Run
# `make features` after `../asc2-tools/gdbstub/copy-xml.sh gdb` has changed
# a copy, then `make` again.
FEATURES=alm-core alm-sys alm-dot

.PHONY: features
features: all
	for feature in $(FEATURES); do \
	    { echo '<?xml version="1.0"?>'; \
	      echo '<!DOCTYPE target SYSTEM "gdb-target.dtd">'; \
	      echo '<target>'; \
	      echo "  <xi:include href=\"$$feature.xml\"/>"; \
	      echo '</target>'; } > gdb/features/$$feature.xml.tmp; \
	    (cd gdb/features && $(CURDIR)/$(BUILD)/bin/alm-elf-gdb -nx -q -batch \
	        -ex "maint print c-tdesc -single-feature $$feature.xml.tmp") > gdb/features/$$feature.c.tmp; \
	    status=$$?; \
	    rm -f gdb/features/$$feature.xml.tmp; \
	    [ $$status -eq 0 ] || { rm -f gdb/features/$$feature.c.tmp; exit 1; }; \
	    mv gdb/features/$$feature.c.tmp gdb/features/$$feature.c; \
	done

.PHONY: clean
clean:
	rm -rf "$(BUILD)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

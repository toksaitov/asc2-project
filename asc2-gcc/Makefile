# Under the GNU General Public License v3 or later, as GCC is; see COPYING3.
# The runtime library of GCC is under the GCC Runtime Library Exception; see
# COPYING.RUNTIME. SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds GCC for Alm, the instruction set of the Almurut II SoC, as the
# cross compiler `alm-elf-gcc`. The GCC release is taken as its original
# archive. The build checks it, unpacks it, changes the files that all
# targets share with `alm-gcc.patch`, copies the files of the Alm target
# from `gcc/` and `libgcc/` into the tree, and compiles the compiler and
# its runtime library, libgcc, into `build/obj`. `make install` puts both
# into `build/install`.
#
# GCC writes assembly, and the assembler, the linker and the archiver of
# Alm are those of `../asc2-llvm`, which must be built first. The program of
# `alm-elf-tool.c` gives them the names of the GNU tools that GCC calls, in
# the folder where an installed GCC looks for its tools. libgcc takes its
# division, its 64-bit helpers and its functions of memory from the runtime
# library of clang in `../asc2-llvm/lib`, so that code of both compilers
# gives the same results.

FOLDER_VARIABLES=BUILD DIST LIB OBJ PREFIX SRC VERSION
include ../folders.mk

VERSION=16.2.0
TARBALL=gcc-$(VERSION).tar.xz
SHA256=e6738e29597f733270731aa90600f37ffdc045079dfc27ec7e8192cc81085c3e
URL=https://ftp.gnu.org/gnu/gcc/gcc-$(VERSION)/$(TARBALL)
# ftpmirror.gnu.org sends a request on to a mirror of GNU; it is tried when
# ftp.gnu.org gives nothing
MIRROR=https://ftpmirror.gnu.org/gnu/gcc/gcc-$(VERSION)/$(TARBALL)

BUILD=build
SRC=$(BUILD)/gcc-$(VERSION)
OBJ=$(BUILD)/obj
PREFIX=$(abspath $(BUILD)/install)
# abspath works on words: a BUILD or a clone with a space in its path would
# make another prefix, and the install would go somewhere else. An empty
# BUILD would put the build at the root, and `clean` would remove /tmp
# Each name is counted alone, so that an empty one and a split one do not
# make up the count together, and BUILD must have no space around it.
ifneq ($(words $(BUILD))$(words $(PREFIX)),11)
$(error BUILD is empty or has a space, or the path of the clone has a space, which abspath takes as two names: nothing was done)
endif
ifneq "$(BUILD)" "$(strip $(BUILD))"
$(error BUILD has a space around it, which would split the paths of the recipes: nothing was done)
endif
JOBS=4

# The files of the runtime library of clang that libgcc compiles; see
# `libgcc/config/alm/t-alm`.
LIB=../asc2-llvm/lib
LIB_FILES=$(addprefix $(LIB)/,division.c llong.c memcpy.c memmove.c memset.c memcmp.c)

# The tools: one program under the six names, in the folder of the prefix
# where GCC looks for `as` and `ld` when it compiles and links. LLVM_BIN is
# the path from that folder to the programs of LLVM. The SDK sets it for
# the layout of the finished package.
TOOLS=$(PREFIX)/alm-elf/bin
LLVM_BIN=$(shell python3 -c 'import os; print(os.path.relpath("../asc2-llvm/build/bin", "$(TOOLS)"))')
TOOL_EXT=$(if $(filter Windows_NT,$(OS)),.exe)
TOOL_ALIASES=$(addprefix $(TOOLS)/,$(addsuffix $(TOOL_EXT),ld ar ranlib nm objdump))

# The assembler behind `as`. libgcc's objects hold the call frame
# information it writes, so a new one makes them again.
CLANG=../asc2-llvm/build/bin/clang

# The archive is 110 MB and is not kept in the repository. It is
# downloaded into `build/dist`; `make DIST=directory`, or DIST in the
# environment, takes it from a directory that holds it already.
DIST?=$(BUILD)/dist

# ccache keeps the object files of GCC, so a second build of the same
# sources only links. Its cache is where CCACHE_DIR in the environment says,
# or ccache's own directory. Without ccache every file is compiled.
CCACHE=$(shell command -v ccache 2> /dev/null)
HOST_CC=$(if $(CCACHE),ccache )gcc
HOST_CXX=$(if $(CCACHE),ccache )g++

# The compiler of C alone, with no C library and no headers of one: the
# program brings its own, as the tests in `asc2-tests` do. The libraries of
# GCC that need an operating system are left out, and so are the messages
# in other languages. The build is told where each tool is; the compiler it
# makes keeps no path and looks for them from its own place, so the prefix
# may be moved. HOST_FLAGS are the options that a package of the SDK adds
# for its host.
CONFIGURE_FLAGS=--target=alm-elf \
                --prefix=$(PREFIX) \
                --enable-languages=c \
                --without-headers \
                --disable-nls \
                --disable-shared \
                --disable-threads \
                --disable-libssp \
                --disable-libquadmath \
                --disable-libgomp \
                --disable-libatomic \
                AS_FOR_TARGET=$(TOOLS)/as \
                LD_FOR_TARGET=$(TOOLS)/ld \
                AR_FOR_TARGET=$(TOOLS)/ar \
                RANLIB_FOR_TARGET=$(TOOLS)/ranlib \
                NM_FOR_TARGET=$(TOOLS)/nm \
                OBJDUMP_FOR_TARGET=$(TOOLS)/objdump \
                $(HOST_FLAGS)
HOST_FLAGS=

.PHONY: all
all: install

.PHONY: install
install: $(OBJ)/.built
	$(MAKE) -C $(OBJ) install-gcc install-target-libgcc

$(OBJ)/.built: $(OBJ)/Makefile $(shell find gcc libgcc -type f) $(LIB_FILES) $(CLANG)
	$(MAKE) copy
	$(MAKE) -C $(OBJ) -j $(JOBS) all-gcc
	# libgcc's objects do not depend on the compiler and the assembler
	# that made them, so they are made again by the new ones
	rm -rf "$(OBJ)/alm-elf/libgcc"
	$(MAKE) -C $(OBJ) -j $(JOBS) all-target-libgcc
	touch $@

# One program under each name of a tool: the other names are links to `as`.
$(TOOLS)/as$(TOOL_EXT): alm-elf-tool.c ../asc2-emulated/program_dir.h ../asc2-emulated/win_process.h Makefile
	mkdir -p $(TOOLS)
	$(HOST_CC) -O2 -std=c11 -Wall -Wextra -Werror -DLLVM_BIN='"$(LLVM_BIN)"' -o $@ alm-elf-tool.c

$(TOOL_ALIASES): $(TOOLS)/as$(TOOL_EXT)
ifeq ($(OS),Windows_NT)
	cp $< $@
else
	ln -sf as $@
endif

.PHONY: helpers
helpers: $(TOOLS)/as$(TOOL_EXT) $(TOOL_ALIASES)

# A new tree, a change of this file, which holds the options of configure,
# or of the tools, which configure tries, configures GCC again in an empty
# build/obj, so that no cache of configure outlives what it read. On
# Windows the tree is named by a path from build/obj: the native programs
# that the build runs there, such as gengtype, read the paths that
# configure writes, and cannot open a path of MSYS2 such as /d/a.
ifeq ($(OS),Windows_NT)
CONFIGURE=$(shell realpath -m --relative-to=$(OBJ) $(SRC))/configure
else
CONFIGURE=$(abspath $(SRC))/configure
endif

$(OBJ)/Makefile: $(SRC)/.patched Makefile $(TOOLS)/as$(TOOL_EXT) $(TOOL_ALIASES)
	$(MAKE) copy
	rm -rf "$(OBJ)"
	mkdir -p $(OBJ)
	cd $(OBJ) && CC="$(HOST_CC)" CXX="$(HOST_CXX)" $(CONFIGURE) $(CONFIGURE_FLAGS)

# check FILE: the shell command that succeeds when FILE has the SHA-256 of
# the release
check=(shasum -a 256 $(1) 2> /dev/null || sha256sum $(1)) | grep -q '^$(SHA256) '

# The archive is downloaded under a name of this run alone and takes its
# own name only once its SHA-256 is right, so that neither a broken
# download nor another clone downloading into the same DIST leaves a bad
# archive under the name.
$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	part=$@.$$$$.part; \
	if { curl -f -L -o $$part $(URL) || curl -f -L -o $$part $(MIRROR); } && \
	    $(call check,$$part); then \
	    mv $$part $@; \
	else \
	    rm -f $$part; \
	    echo "Failed to download $(URL) with its SHA-256" >&2; exit 1; \
	fi

# The archive is checked, then unpacked and patched beside the old tree,
# which is replaced only when the new one is whole: a bad archive or patch
# leaves the old tree as it was. `tar -m` gives every file the time of the
# unpacking, so that the build compiles them all again.
$(SRC)/.patched: $(DIST)/$(TARBALL) alm-gcc.patch
	$(call check,$(DIST)/$(TARBALL)) || \
	    { echo "Invalid SHA-256 of $(DIST)/$(TARBALL)" >&2; exit 1; }
	rm -rf "$(SRC).new"
	mkdir -p $(SRC).new
	tar -xJmf $(DIST)/$(TARBALL) -C $(SRC).new --strip-components=1
	patch -s -d $(SRC).new -p1 < alm-gcc.patch
	rm -rf "$(SRC)"
	mv $(SRC).new $(SRC)
	touch $@

# The files of the Alm target are kept here and copied into the unpacked
# tree before each build, with the files of the runtime library of clang
# that libgcc compiles; a change is made here or in `$(LIB)`, never in
# `build/`.
.PHONY: copy
copy: $(SRC)/.patched
	rm -rf "$(SRC)/gcc/config/alm" "$(SRC)/libgcc/config/alm"
	cp -pR gcc/config/alm $(SRC)/gcc/config/alm
	cp -pR libgcc/config/alm $(SRC)/libgcc/config/alm
	cp -p $(LIB_FILES) $(SRC)/libgcc/config/alm

# The archive in build/dist stays, so that the next build need not
# download it again.
.PHONY: clean
clean:
	rm -rf "$(SRC)" "$(SRC).new" "$(OBJ)" "$(PREFIX)" "$(BUILD)/tmp"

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

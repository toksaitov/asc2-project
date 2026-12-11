# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# Builds clang, the tools of LLVM and the linker `ld.lld` for Alm, the
# instruction set of the Almurut II SoC. The LLVM release is taken as its
# original archive. The build checks it, unpacks it, changes the files that
# all targets share with `alm-llvm.patch`, copies the files of the Alm target
# from `llvm/`, `clang/`, `lld/` and `lldb/` into the tree, and compiles it
# with CMake and Ninja into `build/`. Then the new clang compiles the runtime
# library. `make lldb` builds the debugger LLDB into `build-lldb/`, and
# `make PROJECTS='clang;lld;lldb'` builds it in `build/` with the rest.

FOLDER_VARIABLES=BUILD DIST LLDB_BUILD RT_BUILD RT_SRC SRC VERSION
include ../folders.mk

VERSION=23.1.6
TARBALL=llvm-project-$(VERSION).src.tar.xz
SHA256=d3b86ab29cfb4445a6652e5c2642ccc75e04e38084dde3701d323320f35a31da
URL=https://github.com/llvm/llvm-project/releases/download/llvmorg-$(VERSION)/$(TARBALL)

BUILD=build
SRC=$(BUILD)/llvm-project-$(VERSION).src
JOBS=4

# The archive is 180 MB and is not kept in the repository. It is
# downloaded into `build/dist`; `make DIST=directory`, or DIST in the
# environment, takes it from a directory that holds it already.
DIST?=$(BUILD)/dist

# Native Windows links cannot refer to an absent file. These ten upstream
# test and utility links precede their targets or have no target in the release.
ifeq ($(OS),Windows_NT)
WINDOWS_LINKS=clang/test/Driver/Inputs/basic_cross_linux_tree/usr/bin/i386-unknown-linux-gnu-ld \
              clang/test/Driver/Inputs/basic_cross_linux_tree/usr/bin/x86_64-unknown-linux-gnu-ld \
              clang/test/Driver/Inputs/basic_cross_linux_tree/usr/i386-unknown-linux-gnu/bin/ld \
              clang/test/Driver/Inputs/basic_cross_linux_tree/usr/x86_64-unknown-linux-gnu/bin/ld \
              clang/test/Driver/Inputs/multilib_32bit_linux_tree/usr/bin/as \
              clang/test/Driver/Inputs/multilib_64bit_linux_tree/usr/bin/as \
              clang/test/Driver/Inputs/multilib_64bit_linux_tree/usr/bin/ld \
              llvm/utils/mlgo-utils/combine_training_corpus.py \
              llvm/utils/mlgo-utils/extract_ir.py \
              llvm/utils/mlgo-utils/make_corpus.py
UNPACK_ENV=MSYS="$(strip $(filter-out winsymlinks:%,$(MSYS)) winsymlinks:nativestrict)"
UNPACK_FLAGS=$(addprefix --exclude=llvm-project-$(VERSION).src/,$(WINDOWS_LINKS))
endif

# ccache keeps the object files of LLVM, so a second build of the same
# sources only links. Its cache is where CCACHE_DIR in the environment says,
# or ccache's own directory. Without ccache every file is compiled.
CCACHE=$(shell command -v ccache 2> /dev/null)
CCACHE_FLAGS=$(if $(CCACHE),-DLLVM_CCACHE_BUILD=ON)

# The build links with `ld.lld` of this computer when it has one: it is
# several times faster than the linker of GNU.
LLD=$(shell command -v ld.lld 2> /dev/null)
LLD_FLAGS=$(if $(LLD),-DLLVM_USE_LINKER=lld)

# Alm is the only target, and the one that the tools take when none is named.
# Assertions stay on: a new backend breaks LLVM's rules often, and an
# assertion names the rule. The unpacked tree lies inside this repository,
# whose revision is not LLVM's and stays out of the programs.
#
# The rest keeps the build short. LLVM and clang are linked once, into the
# libraries `libLLVM` and `libclang-cpp` that the programs share, so a change
# of the target links LLVM once and not into every program; two links run at
# a time. The tests, benchmarks and examples of LLVM, its bindings for other
# languages, the static analyzer of clang (a sixth of its files) and its
# rewriter of Objective-C are no part of a C compiler and are left out.
CMAKE_FLAGS=-G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DLLVM_ENABLE_ASSERTIONS=ON \
            -DLLVM_TARGETS_TO_BUILD= \
            -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=Alm \
            -DLLVM_DEFAULT_TARGET_TRIPLE=alm \
            -DLLVM_ENABLE_PROJECTS="$(PROJECTS)" \
            -DLLVM_APPEND_VC_REV=OFF \
            -DLLVM_LINK_LLVM_DYLIB=ON \
            -DCLANG_LINK_CLANG_DYLIB=ON \
            -DLLVM_PARALLEL_LINK_JOBS=2 \
            -DLLVM_INCLUDE_TESTS=OFF \
            -DLLVM_INCLUDE_BENCHMARKS=OFF \
            -DLLVM_INCLUDE_EXAMPLES=OFF \
            -DLLVM_ENABLE_BINDINGS=OFF \
            -DCLANG_ENABLE_STATIC_ANALYZER=OFF \
            -DCLANG_ENABLE_OBJC_REWRITER=OFF \
            $(CCACHE_FLAGS) $(LLD_FLAGS) $(HOST_FLAGS) \
            $(if $(findstring lldb,$(PROJECTS)),$(LLDB_FLAGS))
PROJECTS=clang;lld

# The options that a package of the SDK adds for its host: where the
# libraries of the host are and which of them LLVM takes. The tree gives
# none, and CMake takes what the computer has.
HOST_FLAGS=

# The compiler, the linker and the tools that a build of the Linux kernel
# with `LLVM=1` calls, then the tools of the tests and the reader of DWARF,
# and `llvm-ranlib`, which the build of libgcc in `../asc2-gcc` calls.
# `ld.lld` is a name of `lld`, `llvm-readelf` of `llvm-readobj`,
# `llvm-strip` of `llvm-objcopy` and `llvm-ranlib` of `llvm-ar`.
TOOLS=clang lld llvm-ar llvm-nm llvm-objcopy llvm-objdump llvm-readelf llvm-strip \
      llc llvm-mc FileCheck not llvm-dwarfdump llvm-ranlib

# LLDB is built in a folder of its own with the compiler's options and
# `lldb` among the projects, so that the compiler's `build/` keeps its
# configuration. Python, Lua and libedit are left out; libxml2 stays, since
# LLDB reads the registers from the description that a debug server sends.
# A build from nothing that wants the debugger, such as a package of the
# SDK, names `lldb` among the projects itself: `build/` then holds LLDB
# with the tools, and LLVM is compiled once.
# The tree is reached through a link in `build-lldb/`, so that the paths of
# the sources relative to the build folder are those of `build/`, and
# ccache, which keeps paths relative to its base_dir, gives the objects of
# LLVM and clang that the compiler's build has made.
LLDB_BUILD=build-lldb
LLDB_FLAGS=-DLLDB_ENABLE_PYTHON=OFF \
           -DLLDB_ENABLE_LUA=OFF \
           -DLLDB_ENABLE_LIBEDIT=OFF \
           -DLLDB_ENABLE_LIBXML2=ON \
           -DLLDB_INCLUDE_TESTS=OFF

# The runtime library: the functions that the code generator calls for what
# the machine has no instruction for. The files of `lib/` divide, multiply
# and shift 64-bit numbers and copy memory. The floating-point functions are
# those of compiler-rt, the runtime library of LLVM, compiled from the
# unpacked tree; `__SOFTFP__` selects their variants that use no
# floating-point operation themselves. `mulsc3` to `divdc3` multiply and
# divide complex numbers of `float` and `double` with the rules of Annex G
# of C for infinities and NaNs. `fp_mode` is the rounding mode that the
# functions ask for, and the last four count bits for them.
#
# The new clang compiles the library. Each function or small group of
# functions is an object file of its own in it, and the linker takes only
# those that a program needs. The library has the name and the place that
# the driver of clang gives to `ld.lld`.
RT=$(BUILD)/lib/clang/$(firstword $(subst ., ,$(VERSION)))/lib/alm/libclang_rt.builtins.a
RT_BUILD=$(BUILD)/runtime
RT_SRC=$(SRC)/compiler-rt/lib/builtins
RT_CC=$(BUILD)/bin/clang --target=alm -O2 -ffreestanding -D__SOFTFP__
RT_OWN=division llong memcpy memmove memset memcmp atomic
RT_FLOAT=addsf3 adddf3 subsf3 subdf3 mulsf3 muldf3 divsf3 divdf3 negsf2 negdf2 \
         comparesf2 comparedf2 extendsfdf2 truncdfsf2 \
         fixsfsi fixdfsi fixsfdi fixdfdi fixunssfsi fixunsdfsi fixunssfdi fixunsdfdi \
         floatsisf floatsidf floatdisf floatdidf floatunsisf floatunsidf floatundisf floatundidf \
         mulsc3 muldc3 divsc3 divdc3 \
         fp_mode clzsi2 clzdi2 popcountsi2 popcountdi2
RT_OBJS=$(addprefix $(RT_BUILD)/,$(addsuffix .o,$(RT_OWN) $(RT_FLOAT)))

.PHONY: all
all: runtime

.PHONY: tools
tools: $(BUILD)/build.ninja
	ninja -C $(BUILD) -j $(JOBS) $(TOOLS) $(if $(findstring lldb,$(PROJECTS)),lldb)

# LLDB itself: the program `lldb` and its library `liblldb`.
.PHONY: lldb
lldb: $(LLDB_BUILD)/build.ninja
	ninja -C $(LLDB_BUILD) -j $(JOBS) lldb

# The runtime library is built by a second `make`, which reads the times of
# the new compiler after Ninja has written it.
.PHONY: runtime
runtime: tools
	$(MAKE) $(RT)

# The code generator is in `libLLVM`, which CMake names `libLLVM.so` or
# `libLLVM.dylib`. Ninja links clang again after each change of it, so the
# time of clang covers the code generator, and a change of either compiles
# the library again. On Windows the file of clang is `clang.exe`.
CLANG_FILE=$(BUILD)/bin/clang$(if $(filter Windows_NT,$(OS)),.exe)

$(RT_BUILD)/%.o: lib/%.c $(CLANG_FILE)
	mkdir -p $(RT_BUILD)
	$(RT_CC) -c -o $@ $<

$(RT_BUILD)/%.o: $(RT_SRC)/%.c $(CLANG_FILE)
	mkdir -p $(RT_BUILD)
	$(RT_CC) -c -o $@ $<

$(RT): $(RT_OBJS)
	mkdir -p $(dir $@)
	rm -f $@
	$(BUILD)/bin/llvm-ar rcs $@ $(RT_OBJS)

$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	curl -f -L -o $@.part $(URL)
	mv $@.part $@

# The marker file is newer than the archive and the patch when the tree is
# unpacked and patched. `tar -m` gives every file the time of the unpacking,
# so that Ninja compiles the whole tree again after a change of the patch.
$(SRC)/.patched: $(DIST)/$(TARBALL) alm-llvm.patch
	rm -rf "$(SRC)"
	mkdir -p $(BUILD)
	(shasum -a 256 $(DIST)/$(TARBALL) 2> /dev/null || sha256sum $(DIST)/$(TARBALL)) | grep -q '^$(SHA256) '
	$(UNPACK_ENV) tar -xJmf $(DIST)/$(TARBALL) -C $(BUILD) $(UNPACK_FLAGS)
	patch -s -d $(SRC) -p1 < alm-llvm.patch
	touch $@

# The files of the Alm target are copied on every run with their times, so
# Ninja compiles only the ones that have changed. The directory of the target
# is ours alone and is copied anew, so a file removed here is removed there.
.PHONY: copy
copy: $(SRC)/.patched
	rm -rf "$(SRC)/llvm/lib/Target/Alm" "$(SRC)/lldb/source/Plugins/ABI/Alm" \
	    "$(SRC)/lldb/source/Plugins/UnwindAssembly/Alm"
	cp -pR llvm clang lld lldb $(SRC)

# A change of this file configures the build again, since the options of
# CMake are here.
$(BUILD)/build.ninja: Makefile | copy
	cmake -S $(SRC)/llvm -B $(BUILD) $(CMAKE_FLAGS)

$(LLDB_BUILD)/build.ninja: PROJECTS=clang;lld;lldb
$(LLDB_BUILD)/build.ninja: Makefile | copy
	mkdir -p $(LLDB_BUILD)
	$(UNPACK_ENV) ln -sfn ../$(SRC) $(LLDB_BUILD)/$(notdir $(SRC))
	cmake -S $(LLDB_BUILD)/$(notdir $(SRC))/llvm -B $(LLDB_BUILD) $(CMAKE_FLAGS)

.PHONY: clean
clean:
	rm -rf "$(BUILD)" "$(LLDB_BUILD)"

# A removal above puts SRC before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(SRC)),1)
$(error SRC is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(SRC)" "$(strip $(SRC))"
$(error SRC has a space around it, which a removal would split: nothing was done)
endif

# The removals above put BUILD before a "/" (through SRC): an empty one would make
# them paths from the root, and a space would split them, so it must be one word
# with no space around it
ifneq ($(words $(BUILD)),1)
$(error BUILD is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD)" "$(strip $(BUILD))"
$(error BUILD has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

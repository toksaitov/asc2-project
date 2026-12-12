# Builds a package of the SDK for this host: one folder with every program
# of the platform built, which works from wherever it is put. Each part is
# built by the Makefile of its component and installed into `build/parts`
# as the piece of the folder that it gives: `make llvm`, `make gcc`,
# `make gdb`, `make qemu` and `make tools` for the programs of the host,
# and `make alm` for what is the same on every host. `make` collects the
# parts into `build/asc2-sdk` and gives each public program its name in
# `bin/`; `make audit` checks what the programs ask of the host, and
# `make archive` packs the folder. `Guide.md` goes into the package as
# its `Readme.md` and tells how a package is used.

FOLDER_VARIABLES=BUILD DIST
include ../folders.mk

BUILD=build
JOBS=4

# The archives of the libraries are downloaded into `build/dist`;
# `make DIST=directory`, or DIST in the environment, takes them from a
# directory that holds them already.
DIST?=$(BUILD)/dist

# The host of the package, as the name of its archive spells it
SYSTEM=$(patsubst Darwin,macos,$(patsubst Linux,linux,$(shell uname -s)))
MACHINE=$(patsubst aarch64,arm64,$(shell uname -m))
ifeq ($(OS),Windows_NT)
SYSTEM=windows
MACHINE=$(if $(filter CLANGARM64,$(MSYSTEM)),arm64,x86_64)
EXE=.exe
endif
HOST=$(SYSTEM)-$(MACHINE)

# The version of the package and the commit that it is built from. The
# workflow names both; a build by hand is `dev`.
VERSION=dev
COMMIT=$(shell git rev-parse HEAD 2> /dev/null)

override LIBS=$(abspath $(BUILD)/libs)
override PARTS=$(BUILD)/parts
override SDK=$(BUILD)/asc2-sdk

# The compiler of the small programs of the host: with optimization, which
# the tree's own builds leave out, and with the headers of the libraries.
# The symbols of a program are removed once it is in its part.
HOST_CC=$(CC) -O2 -I$(LIBS)/include
STRIP=strip

# These are package settings. The components own their VERSION, BUILD and
# target compiler. Pass each component its options on its own command line.
llvm gcc gdb qemu tools runtime alm boards: override MAKEOVERRIDES =
.DEFAULT_GOAL := all

.PHONY: all build-parts
all:
	python3 package.py build "$(abspath $(BUILD))" "$(MAKE_COMMAND)" DIST="$(abspath $(DIST))" \
	    CHIP_DIR="$(abspath $(CHIP_DIR))" HOST="$(HOST)" VERSION="$(VERSION)" COMMIT="$(COMMIT)" JOBS="$(JOBS)"

build-parts:
	$(MAKE) llvm
	$(MAKE) gcc gdb qemu tools runtime
	$(MAKE) alm
	$(MAKE) boards
	python3 sources.py "$(HOST)" "$(abspath $(BUILD))" "$(abspath $(DIST))"
	$(MAKE) collect
	$(MAKE) archive

# The settings of the parts that the workflow keeps from run to run, a line
# each: a part's cache is named by its line, and a change to it builds the
# part again.
.PHONY: settings
settings:
	@echo 'llvm $(LLVM_FLAGS) $(LLVM_COMPONENTS)'
	@echo 'gcc $(GCC_FLAGS) $(GCC_FILES) $(GCC_PROGRAMS)'
	@echo 'gdb $(GDB_FLAGS)'
	@echo 'qemu $(QEMU_ENV) $(QEMU_FLAGS) $(QEMU_PROGRAMS)'

# The libraries of the host that the programs are linked with, and GNU
# Make: `libs.sh` builds them once, as static libraries, and says what each
# is for.
include ../asc2-qemu/libraries.mk
export GLIB_URL GLIB_SHA256 PIXMAN_URL PIXMAN_SHA256
.PHONY: libs
libs: $(LIBS)/.built

$(LIBS)/.built: libs.sh ../asc2-qemu/libraries.mk
	rm -rf "$(LIBS)"
	sh libs.sh $(LIBS) $(abspath $(DIST)) $(JOBS)
	touch $@

# LLVM: clang, the linker, the tools and LLDB, all in the `build/` of the
# component, with the runtime library of clang. CMake looks for libraries
# where `libs.sh` has put them: zlib, and for LLDB libxml2 and curses. On
# Windows, whose PDCurses lacks what LLDB asks of curses, LLDB has none. The
# C++ library goes into the programs, and nothing else of the host is
# taken. One file of LLDB includes `zlib.h` and names no folder for it, so
# the compiler is told the folder through its environment. The programs
# and libraries that a package holds are installed one component after
# another, as LLVM's own install lays them out.
LLVM=../asc2-llvm
LLVM_FLAGS=-DCMAKE_PREFIX_PATH=$(LIBS) \
           -DLLVM_STATIC_LINK_CXX_STDLIB=$(if $(filter linux,$(SYSTEM)),ON,OFF) \
           -DLLVM_ENABLE_ZLIB=FORCE_ON \
           -DLLVM_ENABLE_ZSTD=OFF \
           -DLLVM_ENABLE_LIBXML2=OFF \
           -DLLVM_ENABLE_LIBEDIT=OFF \
           -DLLVM_ENABLE_LIBPFM=OFF \
           -DLLDB_ENABLE_CURSES=$(if $(filter windows,$(SYSTEM)),OFF,ON) \
           -DLLDB_ENABLE_LZMA=OFF $(LLVM_HOST_FLAGS)
LLVM_COMPONENTS=LLVM clang-cpp liblldb clang clang-resource-headers lld ld.lld lldb \
                llvm-ar llvm-ranlib llvm-nm llvm-objcopy llvm-strip llvm-objdump \
                llvm-readobj llvm-readelf llc llvm-mc llvm-dwarfdump

.PHONY: llvm
llvm: $(LIBS)/.built
	CPLUS_INCLUDE_PATH=$(LIBS)/include \
	    $(MAKE) -C $(LLVM) runtime JOBS=$(JOBS) PROJECTS='clang;lld;lldb' HOST_FLAGS='$(LLVM_FLAGS)'
	rm -rf "$(PARTS)/llvm"
	for component in $(LLVM_COMPONENTS); do \
	    cmake --install $(LLVM)/build --prefix $(PARTS)/llvm/lib/llvm \
	        --component $$component --strip > /dev/null || exit 1; \
	done

# GCC, as its own install lays it out: the driver, the compiler proper and
# the program that starts the linker, the headers of the compiler, and the
# six tools under the names GCC calls. The tools are compiled again for
# the package, where LLVM is three folders up from them, in `lib/llvm`.
# libgcc is of the Alm side, below.
GCC=../asc2-gcc
GCC_VERSION=$(shell sed -n 's/^VERSION=//p' $(GCC)/Makefile)
GCC_FLAGS=--with-gmp=$(LIBS) --with-mpfr=$(LIBS) --with-mpc=$(LIBS) \
          --without-isl --without-zstd --disable-plugin
GCC_FILES=bin/alm-elf-gcc$(EXE) \
          libexec/gcc/alm-elf/$(GCC_VERSION)/cc1$(EXE) \
          libexec/gcc/alm-elf/$(GCC_VERSION)/collect2$(EXE) \
          lib/gcc/alm-elf/$(GCC_VERSION)/include \
          lib/gcc/alm-elf/$(GCC_VERSION)/include-fixed
GCC_PROGRAMS=bin/alm-elf-gcc$(EXE) libexec/gcc/alm-elf/$(GCC_VERSION)/cc1$(EXE) \
             libexec/gcc/alm-elf/$(GCC_VERSION)/collect2$(EXE) alm-elf/bin/as$(EXE)

.PHONY: gcc
gcc: $(LIBS)/.built
	$(MAKE) -C $(GCC) HOST_CC="$(CC)" HOST_CXX="$(CXX)" JOBS=$(JOBS) HOST_FLAGS='$(GCC_FLAGS)'
	rm -rf "$(PARTS)/gcc"
	for file in $(GCC_FILES); do \
	    mkdir -p $(PARTS)/gcc/lib/gcc/$$(dirname $$file) && \
	    cp -R $(GCC)/build/install/$$file $(PARTS)/gcc/lib/gcc/$$file || exit 1; \
	done
	$(MAKE) -C $(GCC) helpers \
	    PREFIX=$(abspath $(PARTS)/gcc/lib/gcc) LLVM_BIN=../../../llvm/bin HOST_CC="$(CC)"
	cd $(PARTS)/gcc/lib/gcc && $(STRIP) $(GCC_PROGRAMS)

# GDB: the debugger and the folder of data that it finds from its own
# place. Its curses, expat, GMP and MPFR are the static libraries, and so
# is its C++ library; the compression libraries that it would take from
# the host when the host has them are left out.
GDB=../asc2-gdb
GDB_FLAGS=--with-gmp=$(LIBS) --with-mpfr=$(LIBS) \
          --with-libgmp-prefix=$(LIBS) --with-libmpfr-prefix=$(LIBS) \
          --with-expat --with-libexpat-prefix=$(LIBS) \
          --enable-tui --with-static-standard-libraries \
          --without-zstd --without-lzma --without-xxhash \
          --without-debuginfod --without-babeltrace \
          --disable-source-highlight \
          CPPFLAGS=-I$(LIBS)/include LDFLAGS=-L$(LIBS)/lib

.PHONY: gdb
gdb: $(LIBS)/.built
	$(MAKE) -C $(GDB) HOST_CC="$(CC)" HOST_CXX="$(CXX)" JOBS=$(JOBS) HOST_FLAGS='$(GDB_FLAGS)'
	rm -rf "$(PARTS)/gdb"
	mkdir -p $(PARTS)/gdb/lib/gdb/bin $(PARTS)/gdb/lib/gdb/share
	cp $(GDB)/build/bin/alm-elf-gdb$(EXE) $(PARTS)/gdb/lib/gdb/bin/
	cp -R $(GDB)/build/share/gdb $(PARTS)/gdb/lib/gdb/share/gdb
	$(STRIP) $(PARTS)/gdb/lib/gdb/bin/alm-elf-gdb$(EXE)

# QEMU: the machine and, on Linux, the user mode. Only what the machine of
# Alm uses is turned on: the code generator, the screen as pixels and its
# VNC server. The machine has no device tree, and configure downloads
# nothing. glib and pixman are the static libraries, which the pkg-config
# of `libs.sh` names with the libraries they need in turn.
QEMU=../asc2-qemu
QEMU_FLAGS=--without-default-features --enable-tcg --enable-pixman --enable-vnc \
           --disable-fdt --disable-download \
           --disable-tools --disable-guest-agent --disable-install-blobs \
           $(QEMU_FLAGS_$(SYSTEM))
QEMU_PROGRAMS=qemu-system-alm$(EXE) $(if $(filter linux,$(SYSTEM)),qemu-alm)

# The user mode passes the advices of `madvise` to the kernel of the host
# and names four that the headers of the oldest Linux of a package lack.
# They get the numbers that every Linux gives them; a kernel that does not
# know an advice refuses it, and the program sees the error.
QEMU_FLAGS_linux=--extra-cflags="-DMADV_COLD=20 -DMADV_PAGEOUT=21 -DMADV_POPULATE_READ=22 -DMADV_POPULATE_WRITE=23"

# QEMU on Windows puts its programs in the prefix itself and its files in
# `share`; the package keeps the layout of the other systems, `bin` and
# `share/qemu`, where a program finds the keyboard layouts that `-k` names.
# A program looks for its files beside itself only when its directories
# begin with the prefix and a separator. The default prefix of Windows,
# `c:/`, ends in its separator, and the program looked in `c:/share/qemu`;
# a prefix without one is never looked in.
QEMU_FLAGS_windows=--prefix=c:/qemu --bindir=bin --with-suffix=qemu

QEMU_ENV=PKG_CONFIG_PATH=$(LIBS)/lib/pkgconfig PKG_CONFIG=$(LIBS)/bin/pkg-config-static
ifeq ($(SYSTEM),macos)
GDB_FLAGS:=$(filter-out --with-static-standard-libraries,$(GDB_FLAGS))
endif
ifeq ($(SYSTEM),windows)
LLVM_HOST_FLAGS=-DCMAKE_PREFIX_PATH=$(MINGW_PREFIX) -DLLVM_ENABLE_ASSERTIONS=OFF
# MSYS2 builds PDCurses with forced UTF-8, which names its functions apart,
# and its plain library is the port for a window: the emulator takes the
# console port's.
CURSES=-lpdcurses_wincon -lwinmm
HOST_CC+=-DPDC_FORCE_UTF8 -I$(MINGW_PREFIX)/include/pdcurses
# The UTF-8 manifest of GCC on Windows is joined to the compiler with
# `ld -r`, which the linker of LLVM has not.
GCC_FLAGS=--without-isl --without-zstd --disable-plugin --disable-win32-utf8-manifest
GDB_FLAGS=--with-expat --disable-tui --without-debuginfod --disable-source-highlight --without-babeltrace
QEMU_ENV=PKG_CONFIG_PATH=$(MINGW_PREFIX)/lib/pkgconfig
endif
.PHONY: qemu
qemu: $(LIBS)/.built
	$(QEMU_ENV) \
	    $(MAKE) -C $(QEMU) install JOBS=$(JOBS) HOST_FLAGS='$(QEMU_FLAGS)' \
	    PREFIX=$(abspath $(PARTS)/qemu/lib/qemu)
	cd $(PARTS)/qemu/lib/qemu/bin && $(STRIP) $(QEMU_PROGRAMS)

# The platform's own tools, each built by its component, with the register
# descriptions that the debug server reads from its own folder; the `mkfs`
# of xv6, with the options of its component alone, under a name that says
# whose it is; TinyCC with its
# headers; and GNU Make, which `libs.sh` has built.
TOOLS=../asc2-assembler/asa ../asc2-emulated/asc ../asc2-tools/reftrace/asc_reftrace \
      ../asc2-tools/gdbstub/asc_gdb ../asc2-tools/elf2fw/asc_elf2fw ../asc2-tools/krffs/asc_krffs \
      ../asc2-linux/tools/elf2flt/alm-elf2flt ../asc2-tests/chip/build/sim/asc_sim
CURSES?=-L$(LIBS)/lib -lncurses
# The simulator links its C++ runtime in on Linux, and on Windows reserves
# the 8 MB of stack that Linux and macOS give a program, not the 1 MB of
# Windows.
SIM_LDFLAGS=$(if $(filter linux,$(SYSTEM)),-static-libgcc -static-libstdc++)$(if $(filter windows,$(SYSTEM)),-Wl$(comma)--stack$(comma)8388608)
comma=,
CHIP_DIR?=../../ttsky26e-almurut2
CHIP_ARGS=$(if $(CHIP_DIR),CHIP_DIR=$(abspath $(CHIP_DIR)))

.PHONY: tools runtime boards
tools: $(LIBS)/.built
	$(MAKE) -C ../asc2-assembler CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-emulated asc CC='$(HOST_CC)' LDLIBS='$(CURSES)'
	$(MAKE) -C ../asc2-tools/reftrace asc_reftrace CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-tools/gdbstub asc_gdb CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-tools/elf2fw asc_elf2fw CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-tools/krffs CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-linux/tools/elf2flt CC='$(HOST_CC)'
	$(MAKE) -C ../asc2-tests/chip build/sim/asc_sim $(CHIP_ARGS) SIM_LDFLAGS="$(SIM_LDFLAGS)"
	$(MAKE) -C ../asc2-xv6 build/mkfs CC='$(CC)'
	$(MAKE) -C ../asc2-tcc CC='$(HOST_CC)'
	mkdir -p $(PARTS)/tools/lib/asc2 $(PARTS)/tools/lib/tcc $(PARTS)/tools/lib/make
	cp $(addsuffix $(EXE),$(TOOLS)) ../asc2-tools/gdbstub/*.xml $(PARTS)/tools/lib/asc2/
	cp ../asc2-xv6/build/mkfs$(EXE) $(PARTS)/tools/lib/asc2/xv6-mkfs$(EXE)
	cp -R ../asc2-tcc/build/tcc$(EXE) ../asc2-tcc/build/include $(PARTS)/tools/lib/tcc/
	cp $(LIBS)/bin/make$(EXE) $(PARTS)/tools/lib/make/
	$(STRIP) $(addprefix $(PARTS)/tools/lib/asc2/,$(addsuffix $(EXE),$(notdir $(TOOLS)) xv6-mkfs))

runtime: $(LIBS)/.built
	python3 runtime.py "$(abspath $(BUILD))" "$(HOST)"

boards:
	python3 boards.py "$(abspath $(BUILD))" "$(abspath $(CHIP_DIR))"

# The Alm side: what a program for Alm is linked with and the systems that
# boot, the same bytes in the package of every host. The tools that the
# parts above have left in the tree build it: the runtime library of each
# compiler, into the place where its compiler looks for it; for the bare
# machine the start file and the console routine of the C tests, as
# objects and as text, with the linker script of a firmware image; for
# Rach2 the three objects of every program, their header and the linker
# script of a program; for Linux the headers and the library of musl with
# the headers of the kernel; and Rach2, xv6 and Linux with their disks.
override ALM=$(PARTS)/alm
LLVM_MAJOR=$(shell sed -n 's/^VERSION=\([0-9]*\).*/\1/p' $(LLVM)/Makefile)
BUILTINS=lib/clang/$(LLVM_MAJOR)/lib/alm/libclang_rt.builtins.a
LIBGCC=lib/gcc/alm-elf/$(GCC_VERSION)/libgcc.a

.PHONY: alm
alm:
	$(MAKE) -C ../asc2-rach2
	$(MAKE) -C ../asc2-xv6
	$(MAKE) -C ../asc2-musl
	$(MAKE) -C ../asc2-linux busybox-disk
	rm -rf "$(ALM)"
	mkdir -p $(ALM)/alm/bare $(ALM)/alm/rach2 $(ALM)/alm/linux \
	    $(ALM)/images/rach2 $(ALM)/images/xv6 $(ALM)/images/linux \
	    $(ALM)/lib/llvm/$(dir $(BUILTINS)) $(ALM)/lib/gcc/$(dir $(LIBGCC)) $(ALM)/lib/tcc
	cp $(LLVM)/build/$(BUILTINS) $(ALM)/lib/llvm/$(BUILTINS)
	cp $(GCC)/build/install/$(LIBGCC) $(ALM)/lib/gcc/$(LIBGCC)
	cp ../asc2-tcc/build/libtcc1.a $(ALM)/lib/tcc/
	../asc2-assembler/asa -c ../asc2-tests/c/start.s $(ALM)/alm/bare/start.o
	../asc2-assembler/asa -c ../asc2-tests/c/console.s $(ALM)/alm/bare/console.o
	cp ../asc2-tests/c/start.s ../asc2-tests/c/console.s $(LLVM)/test/link/firmware.ld \
	    $(ALM)/alm/bare/
	cp $(addprefix ../asc2-rach2/build/user/,crt0.o text.o syscalls.o) \
	    ../asc2-rach2/user/user.h $(LLVM)/test/link/program.ld $(ALM)/alm/rach2/
	cp -R ../asc2-musl/build/sysroot/include ../asc2-musl/build/sysroot/lib $(ALM)/alm/linux/
	cp -R ../asc2-linux/rootfs/build/uapi/include/. $(ALM)/alm/linux/include/
	cp ../asc2-rach2/build/rach2.bin ../asc2-rach2/build/system.img $(ALM)/images/rach2/
	cp ../asc2-xv6/build/xv6.bin ../asc2-xv6/build/fs.img $(ALM)/images/xv6/
	cp ../asc2-linux/boot/build/loader.bin $(ALM)/images/linux/
	cp ../asc2-linux/build/busybox.img $(ALM)/images/linux/disk.img
	$(MAKE) -C ../asc2-tests/linux-mmu board-disk
	mkdir -p $(ALM)/boards/linux
	cp ../asc2-tests/linux-mmu/build/board-disk.img $(ALM)/boards/linux/disk.img
	cp ../asc2-linux/boot/build/loader.bin $(ALM)/boards/linux/

# Collection uses completed parts, including the same target images on all hosts.
.PHONY: collect audit archive
collect:
	python3 package.py collect "$(abspath $(BUILD))" "$(HOST)" "$(VERSION)" "$(COMMIT)"

audit:
	python3 audit.py "$(abspath $(SDK))" "$(HOST)"

archive: audit
	python3 package.py archive "$(abspath $(BUILD))" "$(HOST)" "$(VERSION)" "$(COMMIT)"

.PHONY: clean
clean:
	rm -rf "$(LIBS)" "$(PARTS)" "$(SDK)"

$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

# Builds musl, the C library of Linux on Alm, for programs linked statically.
# The library's release is kept as its original archive, outside the
# repository. The build checks the archive by its SHA-256 and by the
# signature of musl's authors, unpacks it, copies the files of `musl/`, which
# mirrors musl's paths, into the tree, and builds the library with the clang
# of `asc2-llvm`. The result is a root for the compiler in `build/sysroot`:
# the headers in `include/`, `libc.a` and the start files in `lib/`.

FOLDER_VARIABLES=BUILD DIST LINUX LINUX_SRC LLVM RUN RUN_OUT SRC SYSROOT \
  TEST_BUILD
include ../folders.mk

VERSION=1.2.6
TARBALL=musl-$(VERSION).tar.gz
SHA256=d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a
URL=https://musl.libc.org/releases/$(TARBALL)

# The key that signs musl's releases, `musl.pub` of musl.libc.org, and its
# fingerprint, which the signature must name.
KEY=musl.pub
FINGERPRINT=836489290BB6B70F99FFDA0556BCDB593020450F

BUILD=$(abspath build)
SRC=$(BUILD)/musl-$(VERSION)
SYSROOT=$(BUILD)/sysroot

# The build downloads the archive from musl.libc.org into `build/dist`;
# `make DIST=directory`, or DIST in the environment, takes it from a
# directory that holds it already.
DIST?=$(BUILD)/dist

LLVM=$(abspath ../asc2-llvm/build/bin)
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
$(foreach path,CURDIR BUILD DIST SRC SYSROOT LLVM,$(eval $(call ONE_PATH_GUARD,$(path))))
CC=$(LLVM)/clang --target=alm

# musl's own Makefile with what its configure would write, which does not
# know Alm. Only the static library and the start files of a static program
# are built: no libc.so, no dynamic linker and no musl-gcc.
MUSL_MAKE=$(MAKE) -C $(SRC) ARCH=alm prefix=$(SYSROOT) \
	CC='$(CC)' AR=$(LLVM)/llvm-ar RANLIB='$(LLVM)/llvm-ar s' \
	CFLAGS_AUTO='-Os -pipe -ffunction-sections -fdata-sections' \
	SHARED_LIBS= TOOL_LIBS= ALL_TOOLS= \
	CRT_LIBS='lib/crt1.o lib/crti.o lib/crtn.o'

OURS=$(shell find musl -type f)

.PHONY: all
all: $(SYSROOT)/lib/libc.a

$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	curl -fL -o $@.part $(URL)
	mv $@.part $@

$(DIST)/$(TARBALL).asc:
	mkdir -p $(DIST)
	curl -fL -o $@.part $(URL).asc
	mv $@.part $@

# The marker file is newer than the archive when the tree is unpacked. gpgv
# checks the signature against a keyring of the one key and starts no agent.
$(SRC)/.unpacked: $(DIST)/$(TARBALL) $(DIST)/$(TARBALL).asc $(KEY)
	rm -rf "$(SRC)" "$(BUILD)/gnupg"
	mkdir -p $(BUILD)/gnupg
	chmod 700 $(BUILD)/gnupg
	(shasum -a 256 $(DIST)/$(TARBALL) 2> /dev/null || sha256sum $(DIST)/$(TARBALL)) | grep -q '^$(SHA256) '
	gpg --homedir $(BUILD)/gnupg --batch --dearmor < $(KEY) > $(BUILD)/gnupg/musl.gpg
	gpgv --homedir $(BUILD)/gnupg --keyring $(BUILD)/gnupg/musl.gpg --status-fd 1 \
		$(DIST)/$(TARBALL).asc $(DIST)/$(TARBALL) 2> /dev/null | \
		grep -q '^\[GNUPG:\] VALIDSIG $(FINGERPRINT) '
	tar -xzf $(DIST)/$(TARBALL) -C $(BUILD)
	touch $@

# The marker file is newer than every file of `musl/` when the tree holds
# them all.
$(SRC)/.copied: $(SRC)/.unpacked $(OURS)
	cp -R musl/. $(SRC)/
	touch $@

# The unpacked tree with our files, and nothing built.
.PHONY: tree
tree: $(SRC)/.copied

# The headers need no compiler: musl makes bits/alltypes.h and bits/syscall.h
# from our .in files with sed.
.PHONY: headers
headers: $(SRC)/.copied
	$(MUSL_MAKE) install-headers

# musl's own Makefile knows what is out of date.
.PHONY: $(SYSROOT)/lib/libc.a
$(SYSROOT)/lib/libc.a: $(SRC)/.copied
	$(MUSL_MAKE) install-headers install-libs

# The assembly of the port, assembled with `asa` until clang's assembler can
# take it: `asa` knows no `.type` and no `.hidden`, so those lines go first.
ASA=../asc2-assembler/asa
ASM=$(shell find musl -name '*.s')

.PHONY: asm-check
asm-check:
	@$(MAKE) -s -C ../asc2-assembler all
	@mkdir -p $(BUILD)/asm-check
	@for file in $(ASM); do \
		name=$$(echo $$file | tr / _); \
		grep -v '^\.type\|^\.hidden' $$file > $(BUILD)/asm-check/$$name || exit 1; \
		$(ASA) -c $(BUILD)/asm-check/$$name $(BUILD)/asm-check/$$name.o || \
			{ echo "FAILED: $$file"; exit 1; }; \
	done
	@echo "asm check: $(words $(ASM)) files assembled, 0 FAILED"

# The programs of `test/`. Each is built for the computer that runs the
# build and its output must equal `test/NAME.expect`; the same programs
# built for Alm against `build/sysroot` must print the same.
TESTS=hello printf malloc qsort setjmp string div64 double
TEST_BUILD=$(BUILD)/test
HOSTCC=cc
# printf.c cuts strings with snprintf on purpose.
HOST_CFLAGS=-std=c99 -D_GNU_SOURCE -O2 -fsigned-char -Wno-format-truncation

.PHONY: test-host
test-host:
	@mkdir -p $(TEST_BUILD)/host
	@for test in $(TESTS); do \
		$(HOSTCC) $(HOST_CFLAGS) -o $(TEST_BUILD)/host/$$test test/$$test.c -lm || exit 1; \
		$(TEST_BUILD)/host/$$test > $(TEST_BUILD)/host/$$test.out || \
			{ echo "FAILED: $$test (status $$?)"; exit 1; }; \
		cmp -s test/$$test.expect $(TEST_BUILD)/host/$$test.out || \
			{ echo "FAILED: $$test (the output differs from test/$$test.expect)"; exit 1; }; \
	done
	@echo "host test: $(words $(TESTS)) programs, 0 FAILED"

# Static ELF programs for Alm, linked at 0x00400000, for the kernel's
# initramfs. RTLIB is the runtime library of asc2-llvm, with the soft float
# and the 64-bit division, which `make RTLIB=PATH test-build` names.
RTLIB=
TEST_CFLAGS=-std=c99 -D_GNU_SOURCE -O2 -nostdinc -isystem $(SYSROOT)/include
TEST_LIBS=$(SYSROOT)/lib/crt1.o $(SYSROOT)/lib/crti.o -L$(SYSROOT)/lib -lc \
	$(RTLIB) $(SYSROOT)/lib/crtn.o

.PHONY: test-build
test-build: $(SYSROOT)/lib/libc.a
	@test -n "$(RTLIB)" || { echo "Failed to build the tests: RTLIB names no runtime library"; exit 1; }
	@mkdir -p $(TEST_BUILD)/alm
	@for test in $(TESTS); do \
		$(CC) $(TEST_CFLAGS) -c -o $(TEST_BUILD)/alm/$$test.o test/$$test.c || exit 1; \
		$(LLVM)/ld.lld -static --image-base=0x00400000 -o $(TEST_BUILD)/alm/$$test \
			$(TEST_BUILD)/alm/$$test.o $(TEST_LIBS) || exit 1; \
	done
	@echo "test build: $(words $(TESTS)) programs built for Alm"


# The run of those programs under Linux on Alm, with the MMU: the kernel of
# `alm_defconfig` of asc2-linux, built here with an initramfs of the programs
# and of `test/run/init.c`, which runs each of them between two marker lines
# and halts the machine. It boots on the machine with 8 MB of RAM as the
# `mmu-boot-check` of asc2-linux does, and what each program prints between
# its markers must equal `test/NAME.expect`, with status 0.
LINUX=../asc2-linux
LINUX_SRC=$(abspath $(LINUX))/build/linux-6.18.65
KMAKE=$(MAKE) -C $(LINUX_SRC) ARCH=alm LLVM=$(LLVM)/ HOSTCC=gcc HOSTCXX=g++ HOSTLD=ld HOSTAR=ar
RUN=$(TEST_BUILD)/run
RUN_OUT=$(BUILD)/kernel
RUN_IMAGE=$(RUN_OUT)/arch/alm/boot/Image
RUN_ADDR=0x00001000
RUN_UNTIL=reboot: System halted
RUN_BAD=Bad page|BUG|Oops|Unable to handle|Kernel panic
RUN_MAX_RETIRED=8000000000
REFTRACE_8M=../asc2-tools/reftrace/asc_reftrace_8m

.PHONY: test-run
test-run: test-build
	@mkdir -p $(RUN)
	$(CC) $(TEST_CFLAGS) -c -o $(RUN)/init.o test/run/init.c
	$(LLVM)/ld.lld -static --image-base=0x00400000 -o $(RUN)/init $(RUN)/init.o $(TEST_LIBS)
	sed -e 's|@BIN@|$(TEST_BUILD)/alm|' -e 's|@RUN@|$(RUN)|' test/run/initramfs.list > $(RUN)/initramfs.list
	$(MAKE) -C $(LINUX) LLVM=$(LLVM)/ tree
	test -f $(RUN_OUT)/.config || $(KMAKE) O=$(RUN_OUT) alm_defconfig
	$(LINUX_SRC)/scripts/config --file $(RUN_OUT)/.config --set-str INITRAMFS_SOURCE $(RUN)/initramfs.list
	$(KMAKE) O=$(RUN_OUT) olddefconfig
	$(KMAKE) O=$(RUN_OUT) Image
	@$(MAKE) -s -C $(LINUX)/boot all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@sh $(LINUX)/boot/mkdisk.sh $(RUN_IMAGE) $(RUN_ADDR) $(RUN_ADDR) "quiet" $(RUN)/disk.img
	@$(REFTRACE_8M) -q -c -n $(RUN_MAX_RETIRED) -u "$(RUN_UNTIL)" -d $(RUN)/disk.img -o $(RUN)/console.txt $(LINUX)/boot/build/loader.bin > $(RUN)/count.txt; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		tail -20 $(RUN)/console.txt; \
		echo "FAILED: test run (status $$status, no '$(RUN_UNTIL)' on the console)"; \
		exit 1; \
	fi
	@if grep -E -q '$(RUN_BAD)' $(RUN)/console.txt; then \
		echo "FAILED: test run (the kernel has reported a fault of its own)"; \
		exit 1; \
	fi
	@tr -d '\r' < $(RUN)/console.txt > $(RUN)/console.out
	@for test in $(TESTS); do \
		sed -n "/^musl: begin $$test$$/,/^musl: end $$test /p" $(RUN)/console.out | \
			sed '1d;$$d' > $(RUN)/$$test.out; \
		grep -q "^musl: end $$test 0$$" $(RUN)/console.out || \
			{ echo "FAILED: $$test (no end with status 0)"; exit 1; }; \
		cmp -s test/$$test.expect $(RUN)/$$test.out || \
			{ echo "FAILED: $$test (the output differs from test/$$test.expect)"; exit 1; }; \
	done
	@echo "test run: $(words $(TESTS)) programs under Linux, 0 FAILED, after $$(sed -n 's/^retired //p' $(RUN)/count.txt) instructions"

.PHONY: clean
clean:
	rm -rf "$(BUILD)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

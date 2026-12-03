FOLDER_VARIABLES=BUILD_DIR
include ../../folders.mk

ASA=../../asc2-assembler/asa
REFTRACE=../../asc2-tools/reftrace/asc_reftrace_8m
REFTRACE_192K=../../asc2-tools/reftrace/asc_reftrace
# The 8 MB machine whose RP2040 reaches only its own 192 KB at the bottom of
# RAM by the disk: the 8 MB build of the Tang Nano 20K
REFTRACE_TANG=../../asc2-tools/reftrace/asc_reftrace_tang
REFTRACE_FLAGS=-q -r
BUILD_DIR=build

# The payload of `make check`: where it is loaded, its entry, which is the
# label `start` of `payload.s`, and the command line that it must print
PAYLOAD_LOAD=0x00001000
PAYLOAD_ENTRY=0x00001008
PAYLOAD_CMDLINE=console=tty0 root=/dev/ram0 init=/init

# A second place for the payload: the last page of a machine with 192 KB of
# RAM, where only its first sector fits
HIGH_LOAD=0x0002f000
HIGH_ENTRY=0x0002f008

# A load address that puts the end of the payload, not of its last sector,
# at the end of the 8 MB of RAM
END_LOAD=$(shell printf '0x%08x' $$(((0x800000 - $$(wc -c < $(BUILD_DIR)/payload.bin)) / 4 * 4)))

# The size of a third disk in KB: the 12 KB of the payload and 4 KB left for a file system
ROOMY_KB=20

.PHONY: all
all: $(BUILD_DIR)/loader.bin

$(ASA): ../../asc2-assembler/asa.c ../../asc2-emulated/asc.h
	$(MAKE) -C ../../asc2-assembler all

.PHONY: reftrace
reftrace:
	$(MAKE) -C ../../asc2-tools/reftrace all

$(BUILD_DIR)/loader.bin: loader.s $(ASA)
	mkdir -p $(BUILD_DIR)
	$(ASA) loader.s $@

# The assembler writes a firmware image: a header of 12 bytes, then the code.
# The payload is the code alone, as a kernel is the bytes that go into RAM.
$(BUILD_DIR)/payload.bin: payload.s $(ASA)
	mkdir -p $(BUILD_DIR)
	$(ASA) payload.s $(BUILD_DIR)/payload.fw
	tail -c +13 $(BUILD_DIR)/payload.fw > $@

$(BUILD_DIR)/disk.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(PAYLOAD_LOAD) $(PAYLOAD_ENTRY) "$(PAYLOAD_CMDLINE)" $@

$(BUILD_DIR)/high.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(HIGH_LOAD) $(HIGH_ENTRY) "$(PAYLOAD_CMDLINE)" $@

$(BUILD_DIR)/roomy.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(PAYLOAD_LOAD) $(PAYLOAD_ENTRY) "$(PAYLOAD_CMDLINE)" $@ $(ROOMY_KB)

# The loader must refuse to start anything: with the options $(4), which
# name the disk, it parks the CPU with the number $(2) in `r0` and with the
# line $(3) on the console. $(1) names the case, and $(5) the runner if it
# is not the one with 8 MB of RAM.
define REFUSE
	$(or $(5),$(REFTRACE)) $(REFTRACE_FLAGS) $(4) -o $(BUILD_DIR)/$(1).out $(BUILD_DIR)/loader.bin 2> $(BUILD_DIR)/$(1).log; \
	status=$$?; \
	if [ $$status -ne 1 ] || ! grep -q 'the failure code $(2) ' $(BUILD_DIR)/$(1).log || \
	   [ "$$(cat $(BUILD_DIR)/$(1).out)" != "loader: $(3)" ]; then \
		echo "FAILED: $(1) (status $$status, the console shows '$$(cat $(BUILD_DIR)/$(1).out)', expected the number $(2) and 'loader: $(3)')"; \
		exit 1; \
	fi; \
	echo "passed: $(1) (the loader stops with $(2), $(3))"
endef

# Makes the disk $(1) from the disk of the payload, with the bytes $(3)
# in the place of the ones from the byte $(2) on.
define PATCH
	cp $(BUILD_DIR)/disk.img $(BUILD_DIR)/$(1).img; \
	printf '$(3)' | dd of=$(BUILD_DIR)/$(1).img bs=1 seek=$(2) conv=notrunc 2> /dev/null
endef

# `mkdisk.sh` must refuse the kernel $(2) with the load address $(3), the
# entry $(4), the command line $(5), and the size of the disk $(6) if there
# is one, and write no disk. $(1) names the case.
define REFUSE_DISK
	if sh mkdisk.sh $(2) $(3) $(4) "$(5)" $(BUILD_DIR)/refused.img $(6) 2> $(BUILD_DIR)/refused.log || [ -e $(BUILD_DIR)/refused.img ]; then \
		echo "FAILED: mkdisk.sh has made a disk with $(1)"; \
		exit 1; \
	fi; \
	echo "passed: mkdisk.sh refuses $(1)"
endef

# Starts the payload from the disk $(1).img with the loader $(2), if it is
# not loader.bin: the console must show the line of the loader, the amount
# of RAM, and the command line, as `payload.expect` has them. The RP2040
# must refuse none of the loader's disk commands, which the bridge counts as
# errors: in the log of the bus, a refused command is a read of the disk
# status that gives 0x2.
define START
	$(REFTRACE) $(REFTRACE_FLAGS) -c -d $(BUILD_DIR)/$(1).img -o $(BUILD_DIR)/$(1).out -b $(BUILD_DIR)/$(1).bus $(or $(2),$(BUILD_DIR)/loader.bin) \
	  > $(BUILD_DIR)/$(1).count 2> $(BUILD_DIR)/$(1).log; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		cat $(BUILD_DIR)/$(1).log; \
		echo "FAILED: $(1) (status $$status)"; \
		exit 1; \
	fi; \
	if ! cmp -s payload.expect $(BUILD_DIR)/$(1).out; then \
		echo "FAILED: $(1) (the console output differs from payload.expect)"; \
		echo "Compare payload.expect and $(BUILD_DIR)/$(1).out"; \
		exit 1; \
	fi; \
	refused=$$(grep -c '^read,k,4,00ff002c,00000002,' $(BUILD_DIR)/$(1).bus); \
	if [ "$$refused" -ne 0 ]; then \
		echo "FAILED: $(1) (the RP2040 has refused $$refused disk commands of the loader)"; \
		exit 1; \
	fi; \
	echo "passed: $(1) (the payload starts from the disk and prints its RAM size and command line, $$(cat $(BUILD_DIR)/$(1).count), no disk command refused)"
endef

# The loader checks a sector at its place, after the copy from the page at
# 0x1000, so a word that the copy reads wrong makes it read and copy the
# sector again. The loader flip.bin of this check is loader.bin with a write
# of $(1) to the RP2040's flip register (`asc2-emulated/asc.h`, RP_FLIP_ADDR)
# at its start: the value of the $(1)-th bus access after that write gets
# bit 0 flipped, as a broken wire would flip it.
define FLIP_LOADER
	awk -v n=$(1) '{ print } $$0 == "    li 0x80ff0000 r3" && !put { print "    li " n " r0"; print "    sr r0 0x84(r3)"; put = 1 }' loader.s > $(BUILD_DIR)/flip.s && \
	$(ASA) $(BUILD_DIR)/flip.s $(BUILD_DIR)/flip.bin > /dev/null
endef

# The word of the flip: the last word of the payload, which the payload
# checks, at the start of its third sector. The disk of `high` puts that
# sector past the 192 KB that the RP2040 reaches, so it comes through the
# page at 0x1000, and the copy's read of the word is the last read of
# 0x1000 before the first write to the word's place.
FLIP_PLACE=$(shell printf '%08x' $$(($(HIGH_LOAD) + 0x2000)))

# Starts the payload from its disk, from a disk that puts it elsewhere in
# RAM, and from one with a sector left after it for a file system, which
# must have the size that was asked for. Then the loader gets disks that it
# must refuse: none, the disk of the payload with another magic number, with
# a load address in the page 0, with an entry before the payload and one
# after it, and with its last sector cut off; and, on a machine with 192 KB
# of RAM, the second disk, whose payload ends past that RAM. `mkdisk.sh`
# must refuse the same addresses, a payload that ends at the end of RAM but
# whose last sector does not, an address that is no number, a decimal
# address with a leading zero, which the shell would read as octal, a load
# address of more than 32 bits, whose sum with the size would wrap, a
# command line that does not fit, a disk that is smaller than the payload
# or no whole number of sectors, a disk image that is the payload itself,
# which it must leave as it was, and a disk image that is a directory, in
# which it must write nothing. The last two run in scratch under
# $(BUILD_DIR)/tmp, which goes on every exit. Last, the payload must start
# from the disk of `high` with a bit flipped on the copy of its word at
# FLIP_PLACE: a run of flip.bin that flips nothing finds the number of that
# read in its log of the bus, and in a second run the copy writes a wrong
# word there, and then the loader reads and copies the sector again.
.PHONY: check
check: all reftrace $(BUILD_DIR)/disk.img $(BUILD_DIR)/high.img $(BUILD_DIR)/roomy.img
	@$(call START,disk)
	@$(call START,high)
	@$(call START,roomy); \
	if [ "$$(wc -c < $(BUILD_DIR)/roomy.img)" -ne $$(($(ROOMY_KB) * 1024)) ]; then \
		echo "FAILED: roomy (the disk has $$(wc -c < $(BUILD_DIR)/roomy.img) bytes and not $(ROOMY_KB) KB)"; \
		exit 1; \
	fi
	@$(call REFUSE,no_disk,1,the disk cannot be read,)
	@$(call PATCH,no_magic,1024,B); \
	$(call REFUSE,no_magic,2,no kernel on the disk,-d $(BUILD_DIR)/no_magic.img)
	@$(call PATCH,low_load,1028,\000\010\000\000); \
	$(call REFUSE,low_load,2,no kernel on the disk,-d $(BUILD_DIR)/low_load.img)
	@$(call PATCH,low_entry,1036,\374\017\000\000); \
	$(call REFUSE,low_entry,2,no kernel on the disk,-d $(BUILD_DIR)/low_entry.img)
	@$(call PATCH,high_entry,1036,\004\060\000\000); \
	$(call REFUSE,high_entry,2,no kernel on the disk,-d $(BUILD_DIR)/high_entry.img)
	@dd if=$(BUILD_DIR)/disk.img of=$(BUILD_DIR)/cut.img bs=4096 count=3 2> /dev/null; \
	$(call REFUSE,cut,3,the kernel cannot be read into RAM,-d $(BUILD_DIR)/cut.img)
	@$(call REFUSE,past_ram,3,the kernel cannot be read into RAM,-d $(BUILD_DIR)/high.img,$(REFTRACE_192K))
	@rm -f $(BUILD_DIR)/refused.img; \
	$(call REFUSE_DISK,a load address below 0x1000,$(BUILD_DIR)/payload.bin,0x00000800,0x00000808,); \
	$(call REFUSE_DISK,a kernel past the end of RAM,$(BUILD_DIR)/payload.bin,0x007fe000,0x007fe008,); \
	$(call REFUSE_DISK,a last sector past the end of RAM,$(BUILD_DIR)/payload.bin,$(END_LOAD),$(END_LOAD),); \
	$(call REFUSE_DISK,an entry before the kernel,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),0x00000ffc,); \
	$(call REFUSE_DISK,an entry after the kernel,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),0x00003004,); \
	$(call REFUSE_DISK,an address that is no number,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),load,); \
	$(call REFUSE_DISK,a decimal address with a leading zero,$(BUILD_DIR)/payload.bin,010000,010010,); \
	$(call REFUSE_DISK,a load address of more than 32 bits,$(BUILD_DIR)/payload.bin,0x7fffffffffffd000,0x7fffffffffffd000,); \
	$(call REFUSE_DISK,a command line of 2032 bytes,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),$(PAYLOAD_ENTRY),$$(printf '%02032d' 0)); \
	$(call REFUSE_DISK,a size smaller than the kernel,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),$(PAYLOAD_ENTRY),,12); \
	$(call REFUSE_DISK,a size of no whole sectors,$(BUILD_DIR)/payload.bin,$(PAYLOAD_LOAD),$(PAYLOAD_ENTRY),,18)
	@mkdir -p $(BUILD_DIR)/tmp && tmp=$$(mktemp -d $(BUILD_DIR)/tmp/check.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	cp $(BUILD_DIR)/payload.bin $$tmp/same.bin; \
	if sh mkdisk.sh $$tmp/same.bin $(PAYLOAD_LOAD) $(PAYLOAD_ENTRY) "" $$tmp/same.bin 2> $$tmp/refused.log || \
	   ! cmp -s $(BUILD_DIR)/payload.bin $$tmp/same.bin || [ "$$(ls -A $$tmp | tr '\n' ' ')" != "refused.log same.bin " ]; then \
		echo "FAILED: mkdisk.sh has written over its kernel or beside it: $$(ls -A $$tmp | tr '\n' ' ')"; \
		exit 1; \
	fi; \
	echo "passed: mkdisk.sh refuses a disk image that is the kernel"; \
	mkdir $$tmp/disk; \
	if sh mkdisk.sh $(BUILD_DIR)/payload.bin $(PAYLOAD_LOAD) $(PAYLOAD_ENTRY) "" $$tmp/disk 2> $$tmp/refused.log || \
	   [ -n "$$(ls -A $$tmp/disk)" ] || [ "$$(ls -A $$tmp | tr '\n' ' ')" != "disk refused.log same.bin " ]; then \
		echo "FAILED: mkdisk.sh has written in or beside a directory: $$(ls -A $$tmp $$tmp/disk | tr '\n' ' ')"; \
		exit 1; \
	fi; \
	echo "passed: mkdisk.sh refuses a disk image that is a directory"
	@cp $(BUILD_DIR)/high.img $(BUILD_DIR)/flip.img; \
	$(call FLIP_LOADER,0) || exit 1; \
	$(REFTRACE) $(REFTRACE_FLAGS) -d $(BUILD_DIR)/flip.img -o $(BUILD_DIR)/flip.out -b $(BUILD_DIR)/flip.bus $(BUILD_DIR)/flip.bin 2> $(BUILD_DIR)/flip.log || \
		{ echo "FAILED: flip (the loader that flips nothing has not started the payload)"; exit 1; }; \
	n=$$(awk -F, '$$1 == "write" && $$4 == "00ff0084" { flip = NR } $$1 == "read" && $$4 == "00001000" { read = NR } $$1 == "write" && $$4 == "$(FLIP_PLACE)" { print read - flip; exit }' $(BUILD_DIR)/flip.bus); \
	$(call FLIP_LOADER,$$(printf '0x%x' $$n)) || exit 1; \
	$(call START,flip,$(BUILD_DIR)/flip.bin); \
	set -- $$(grep '^write,k,4,$(FLIP_PLACE),' $(BUILD_DIR)/flip.bus | cut -d, -f5); \
	if [ $$# -ne 2 ] || [ "$$1" = "$$2" ]; then \
		echo "FAILED: flip (the words written to $(FLIP_PLACE) are '$$*', and not a wrong one and then a right one)"; \
		exit 1; \
	fi; \
	echo "passed: flip (the copy's read of the access $$n has written $$1 to $(FLIP_PLACE), and the loader has read the sector again and written $$2)"

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# On the machine of the 8 MB build of the Tang Nano 20K the loader must put
# the sectors that lie above the RP2040's 192 KB through its page at 0x1000:
# the payload starts from a disk that loads it at 1 MB, all of it above, from
# one that loads it at 0x30000, the first page above and the place of the
# kernel, and from one that loads it at 0x2e000, where its last sector is
# above and the two before are not.
TANG_HIGH_LOAD=0x00100000
TANG_HIGH_ENTRY=0x00100008
TANG_KERNEL_LOAD=0x00030000
TANG_KERNEL_ENTRY=0x00030008
TANG_EDGE_LOAD=0x0002e000
TANG_EDGE_ENTRY=0x0002e008

$(BUILD_DIR)/tang_high.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(TANG_HIGH_LOAD) $(TANG_HIGH_ENTRY) "$(PAYLOAD_CMDLINE)" $@

$(BUILD_DIR)/tang_kernel.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(TANG_KERNEL_LOAD) $(TANG_KERNEL_ENTRY) "$(PAYLOAD_CMDLINE)" $@

$(BUILD_DIR)/tang_edge.img: $(BUILD_DIR)/payload.bin mkdisk.sh
	sh mkdisk.sh $(BUILD_DIR)/payload.bin $(TANG_EDGE_LOAD) $(TANG_EDGE_ENTRY) "$(PAYLOAD_CMDLINE)" $@

.PHONY: check-tang
check-tang: all $(BUILD_DIR)/disk.img $(BUILD_DIR)/tang_high.img $(BUILD_DIR)/tang_kernel.img $(BUILD_DIR)/tang_edge.img
	$(MAKE) -C ../../asc2-tools/reftrace asc_reftrace_tang
	@$(MAKE) --no-print-directory REFTRACE=$(REFTRACE_TANG) start-tang-disk start-tang-tang_high start-tang-tang_kernel start-tang-tang_edge

start-tang-%:
	@$(call START,$*)

# A removal above puts BUILD_DIR before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

FOLDER_VARIABLES=BUILD_DIR CHIP_DIR ROOT WIRES_OBJ
include ../../../folders.mk

CC=gcc
# `-Wno-type-limits`: RAM starts at the address 0, and GCC 15 warns where `asc.h` compares an unsigned address with `RAM_BASE`
CCFLAGS=-std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Wno-type-limits
# The devices as an RP2350 has them, with the stage of pictures in the FPGA's memory
CCFLAGS+=-DBRIDGE_PAIRED
BUILD_DIR=build

# The chip's info.yaml, from a clone of its repository beside this one (`../../../chip.mk`)
ROOT=../../..
# ROOT names the file read here, and CHIP_DIR and CHIP_INFO the chip and the
# info.yaml that file reads at once, so all three are checked before they are
# used, whatever the command line gave (the check above leaves a value with a
# "$" to the end)
$(call FOLDER_CHECK,ROOT)
include $(ROOT)/chip.mk
$(call FOLDER_CHECK,CHIP_DIR)
$(call FOLDER_CHECK,CHIP_INFO)

# The memory and the devices of the bridge against the emulator's. This
# needs no Pico and no SDK. A copy in which the rest of the keyboard player
# does not grow with a slower chip clock must fail the test.
.PHONY: all
all: pins $(BUILD_DIR)/devices_test psram console wires host load stage monitor
	$(BUILD_DIR)/devices_test
	$(CC) $(CCFLAGS) -DRP_KBD_GAP_CLOCKS=0 -o $(BUILD_DIR)/mutant_gap_test devices_test.c ../mem_array.c
	! $(BUILD_DIR)/mutant_gap_test > $(BUILD_DIR)/mutant_gap.run 2>&1
	grep -q 'the rest of the keyboard player' $(BUILD_DIR)/mutant_gap.run
	@echo "devices_test: the planted fault (a rest of 2 ms at every clock) was noticed"

# The bound of the load at reset in `bridge.c`, which needs the Pico SDK:
# the lines that set it go into `load_end.h`, and the test is built with
# the 8 MB mode, with the RAM that an RP2040 keeps beside the FPGA, and
# without the mode. The live load and the kept image must both compare an
# image's data with the bound. A copy of `bridge.c` whose 8 MB mode bounds
# the load by the bridge's RAM must fail the test.
LOAD_LINES='/^\#define (IMAGE_DATA_ADDR|PAIRED_LOW) / { print } /^\/\/ The end of the RAM that an image/ { on = 1 } on { print } on && /^\#endif/ { on = 0 }'
.PHONY: load
load: $(BUILD_DIR)/load_test $(BUILD_DIR)/load_window_test $(BUILD_DIR)/load_alone_test
	$(BUILD_DIR)/load_test
	$(BUILD_DIR)/load_window_test
	$(BUILD_DIR)/load_alone_test
	awk '/^static void monitor_load\(/,/^}/' ../bridge.c | grep -q 'data_sec_size > LOAD_END - IMAGE_DATA_ADDR'
	awk '/^static const kept_note_t \*kept_find\(/,/^}/' ../bridge.c | grep -q 'data_size > LOAD_END - IMAGE_DATA_ADDR'
	@echo "load_test: the live load and the kept image both take the bound"
	@mkdir -p $(BUILD_DIR)/load_ram
	sed -e 's/^#define LOAD_END         PAIRED_LOW$$/#define LOAD_END         mem_size()/' ../bridge.c | awk $(LOAD_LINES) ../paired.h - > $(BUILD_DIR)/load_ram/load_end.h
	! cmp -s $(BUILD_DIR)/load/load_end.h $(BUILD_DIR)/load_ram/load_end.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/load_ram -I.. -o $(BUILD_DIR)/load_ram/load_test load_test.c ../mem_array.c
	! $(BUILD_DIR)/load_ram/load_test > $(BUILD_DIR)/load_ram/run 2>&1
	grep -q 'one byte past the bound, was loaded' $(BUILD_DIR)/load_ram/run
	@echo "load_test: the planted fault (the 8 MB mode bounds the load by the bridge's RAM) was noticed"

# The picture stage and the sums of a sector across the window, against a
# model of the FPGA and of the flash. The test is built again against a
# copy of a header with a fault planted, in a folder of its own that comes
# first on the include path, and must fail: a picture stage of 258 words,
# one that takes any picture's number, a read whose wrong sum is taken, a
# write through the copy stage that is not checked, a write whose given sum
# is not checked or one with no sum that is refused, and a failed order
# that frees the stage a time after its posting, not after its cancel.
.PHONY: stage
stage: $(BUILD_DIR)/stage_test
	$(BUILD_DIR)/stage_test
	@mkdir -p $(BUILD_DIR)/words $(BUILD_DIR)/number $(BUILD_DIR)/read_sum $(BUILD_DIR)/write_sum $(BUILD_DIR)/late
	sed -e 's/^#define PIC_WORDS_MAX      (1 + /#define PIC_WORDS_MAX      (2 + /' ../devices.h > $(BUILD_DIR)/words/devices.h
	! cmp -s ../devices.h $(BUILD_DIR)/words/devices.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/words -I.. -o $(BUILD_DIR)/words/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/words/stage_test > $(BUILD_DIR)/words/run 2>&1
	grep -q 'the picture stage took words 256 and 257' $(BUILD_DIR)/words/run
	@echo "stage_test: the planted fault (a stage of 258 words) was noticed"
	sed -e 's/ || number != bridge.pic_number || (off & 3)/ || (off \& 3)/' ../paired.h > $(BUILD_DIR)/number/paired.h
	! cmp -s ../paired.h $(BUILD_DIR)/number/paired.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/number -I.. -o $(BUILD_DIR)/number/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/number/stage_test > $(BUILD_DIR)/number/run 2>&1
	grep -q 'the picture stage took word 0 under another number' $(BUILD_DIR)/number/run
	@echo "stage_test: the planted fault (a stage that takes any number) was noticed"
	sed -e 's/b->disk_sum_bad = true;/b->disk_sum_bad = false;/' ../devices.h > $(BUILD_DIR)/read_sum/devices.h
	! cmp -s ../devices.h $(BUILD_DIR)/read_sum/devices.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/read_sum -I.. -o $(BUILD_DIR)/read_sum/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/read_sum/stage_test > $(BUILD_DIR)/read_sum/run 2>&1
	grep -q "the read's sum was judged wrongly" $(BUILD_DIR)/read_sum/run
	@echo "stage_test: the planted fault (a wrong sum after a read is taken) was noticed"
	sed -e 's/bridge_disk_sum((const uint8_t \*) stage) != bridge.disk_sum/false/' ../disk.h > $(BUILD_DIR)/write_sum/disk.h
	! cmp -s ../disk.h $(BUILD_DIR)/write_sum/disk.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/write_sum -I.. -o $(BUILD_DIR)/write_sum/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/write_sum/stage_test > $(BUILD_DIR)/write_sum/run 2>&1
	grep -q 'a write with a flipped word was not refused' $(BUILD_DIR)/write_sum/run
	@echo "stage_test: the planted fault (a write through the stage with no check of its sum) was noticed"
	mkdir -p $(BUILD_DIR)/sum_given_off $(BUILD_DIR)/sum_given_on
	sed -e 's/b->disk_write_checked = b->disk_sum_given;/b->disk_write_checked = false;/' ../devices.h > $(BUILD_DIR)/sum_given_off/devices.h
	! cmp -s ../devices.h $(BUILD_DIR)/sum_given_off/devices.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/sum_given_off -I.. -o $(BUILD_DIR)/sum_given_off/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/sum_given_off/stage_test > $(BUILD_DIR)/sum_given_off/run 2>&1
	grep -q 'a write with a flipped word was not refused' $(BUILD_DIR)/sum_given_off/run
	@echo "stage_test: the planted fault (a write whose sum was given taken unchecked) was noticed"
	sed -e 's/b->disk_write_checked = b->disk_sum_given;/b->disk_write_checked = true;/' ../devices.h > $(BUILD_DIR)/sum_given_on/devices.h
	! cmp -s ../devices.h $(BUILD_DIR)/sum_given_on/devices.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/sum_given_on -I.. -o $(BUILD_DIR)/sum_given_on/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/sum_given_on/stage_test > $(BUILD_DIR)/sum_given_on/run 2>&1
	grep -q 'a write with no sum did not write the sector' $(BUILD_DIR)/sum_given_on/run
	@echo "stage_test: the planted fault (a write with no sum refused) was noticed"
	sed -e 's/} else if (order_is_late()) {/} else if (timer_hw->timerawl - ord_time < ord_wait_us + ORDER_LATE_US) {/' ../disk.h > $(BUILD_DIR)/late/disk.h
	! cmp -s ../disk.h $(BUILD_DIR)/late/disk.h
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/late -I.. -o $(BUILD_DIR)/late/stage_test stage_test.c ../mem_array.c
	! $(BUILD_DIR)/late/stage_test > $(BUILD_DIR)/late/run 2>&1
	grep -q 'the command ended while a block could still land in the stage' $(BUILD_DIR)/late/run
	@echo "stage_test: the planted fault (a failed order that frees the stage by its posting's time) was noticed"

# The console path in the raw mode that the monitor's `raw` switches on:
# every byte value both ways, unchanged. A copy of `console.h` in which the
# raw mode still turns a carriage return into a line feed must fail the test.
.PHONY: console
console: $(BUILD_DIR)/console_test
	$(BUILD_DIR)/console_test
	@mkdir -p $(BUILD_DIR)/mutant_console
	sed -e 's/^    if (is_raw) {$$/    if (is_raw \&\& c != 0x0d) {/' ../console.h > $(BUILD_DIR)/mutant_console/console.h
	! cmp -s ../console.h $(BUILD_DIR)/mutant_console/console.h
	sed -e 's|"../console.h"|"mutant_console/console.h"|' -e 's|"../devices.h"|"../../devices.h"|' console_test.c > $(BUILD_DIR)/mutant_console_test.c
	$(CC) $(CCFLAGS) -o $(BUILD_DIR)/mutant_console_test $(BUILD_DIR)/mutant_console_test.c ../mem_array.c
	! $(BUILD_DIR)/mutant_console_test > $(BUILD_DIR)/mutant_console.run 2>&1
	grep -q 'byte 0x0d: a typed byte reaches the CPU changed' $(BUILD_DIR)/mutant_console.run
	@echo "console_test: the planted fault (a carriage return turned into a line feed in the raw mode) was noticed"

# The terminal of ../../host/bridge.py on a pseudo-terminal in place of the
# port: what the bridge sends as the port opens must reach `term`. A copy of
# bridge.py that sets the port raw with the default TCSAFLUSH, which drops
# those bytes, must fail the test.
# Then the steps of `bridge.py check --steps` against a stand-in for the
# bridge, on three machines: they must count the requests of the CPU alone,
# not the transactions of the FPGA of the 8 MB build. A copy that counts the
# pairing write, and one that counts nothing while the CPU is held, must fail.
.PHONY: host
host:
	python3 -I ../../host/term_test.py ../../host/bridge.py
	@mkdir -p $(BUILD_DIR)/mutant_host
	sed -e 's/tty.setraw(self.fd, termios.TCSANOW)/tty.setraw(self.fd)/' ../../host/bridge.py > $(BUILD_DIR)/mutant_host/bridge.py
	! cmp -s ../../host/bridge.py $(BUILD_DIR)/mutant_host/bridge.py
	! python3 -I ../../host/term_test.py $(BUILD_DIR)/mutant_host/bridge.py > $(BUILD_DIR)/mutant_host.run 2>&1
	grep -q 'term lost the line sent as the port opened' $(BUILD_DIR)/mutant_host.run
	@echo "term_test: the planted fault (the port set raw with TCSAFLUSH) was noticed"
	python3 -I ../../host/steps_test.py ../../host/bridge.py $(BUILD_DIR)
	sed -e 's/^    count = int(answer.split()\[2\]) + .*$$/    return int(numbers_of(bridge.must("stat")[1])["requests"])/' ../../host/bridge.py > $(BUILD_DIR)/mutant_host/bridge.py
	! cmp -s ../../host/bridge.py $(BUILD_DIR)/mutant_host/bridge.py
	! python3 -I ../../host/steps_test.py $(BUILD_DIR)/mutant_host/bridge.py $(BUILD_DIR) > $(BUILD_DIR)/mutant_steps.run 2>&1
	grep -q 'bridge of v1, no fault: the steps returned .the CPU has sent 1 requests' $(BUILD_DIR)/mutant_steps.run
	@echo "steps_test: the planted fault (the FPGA's pairing write counted as a request of the CPU) was noticed"
	sed -e 's/^    if requests != 0:$$/    if requests < 0:/' ../../host/bridge.py > $(BUILD_DIR)/mutant_host/bridge.py
	! cmp -s ../../host/bridge.py $(BUILD_DIR)/mutant_host/bridge.py
	! python3 -I ../../host/steps_test.py $(BUILD_DIR)/mutant_host/bridge.py $(BUILD_DIR) > $(BUILD_DIR)/mutant_held.run 2>&1
	grep -q 'a fetch while held: the steps returned' $(BUILD_DIR)/mutant_held.run
	@echo "steps_test: the planted fault (no count of the requests while the CPU is held) was noticed"

# The monitor's authorization to poke above the window (`devices.h`), and
# the places in `bridge.c` that lower STOP, which must each take it back.
# A copy of `bridge.c` whose `go` keeps the authorization must fail the test.
.PHONY: monitor
monitor: $(BUILD_DIR)/monitor_test
	$(BUILD_DIR)/monitor_test ../bridge.c
	@mkdir -p $(BUILD_DIR)/monitor_go
	sed -e '/strcmp(line, "go") == 0/,/ok go/{' -e '/bridge_monitor_resume(/d' -e '}' ../bridge.c > $(BUILD_DIR)/monitor_go/bridge.c
	! cmp -s ../bridge.c $(BUILD_DIR)/monitor_go/bridge.c
	! $(BUILD_DIR)/monitor_test $(BUILD_DIR)/monitor_go/bridge.c > $(BUILD_DIR)/monitor_go/run 2>&1
	grep -q 'in monitor_command, with no call of bridge_monitor_resume' $(BUILD_DIR)/monitor_go/run
	@echo "monitor_test: the planted fault (a go that keeps the authorization) was noticed"
	$(call HALT_ACK,../bridge.c)
	@mkdir -p $(BUILD_DIR)/halt_ack
	awk '{ print } $$0 == "    gpio_set_pulls(PIN_ACK, false, true);" { print "    gpio_set_dir(PIN_ACK, GPIO_OUT);" }' ../bridge.c > $(BUILD_DIR)/halt_ack/bridge.c
	! cmp -s ../bridge.c $(BUILD_DIR)/halt_ack/bridge.c
	! $(call HALT_ACK,$(BUILD_DIR)/halt_ack/bridge.c)
	grep -v '^    gpio_init(PIN_ACK);$$' ../bridge.c > $(BUILD_DIR)/halt_ack/no_init.c
	! cmp -s ../bridge.c $(BUILD_DIR)/halt_ack/no_init.c
	! $(call HALT_ACK,$(BUILD_DIR)/halt_ack/no_init.c)
	@echo "monitor_test: chip_halt pulls ACK low and never drives it, and a planted drive was noticed"

# Holds when every line of chip_halt in the file $(1) that names PIN_ACK
# only makes it an input or pulls it low, and both are there: the input takes
# ACK back from the PIO, which drives it while the server runs
HALT_ACK=awk '/^static void chip_halt\(/,/^}/' $(1) | awk '/PIN_ACK/ && $$0 != "    gpio_init(PIN_ACK);" && $$0 != "    gpio_set_pulls(PIN_ACK, false, true);" { bad = 1 } $$0 == "    gpio_init(PIN_ACK);" { input = 1 } $$0 == "    gpio_set_pulls(PIN_ACK, false, true);" { pulled = 1 } END { exit bad || !input || !pulled }'

# The probe and the test at start of the PSRAM back end, on a model of the
# PSRAM, in one run for each case
.PHONY: psram
psram: $(BUILD_DIR)/psram_test
	for c in 8m 2m small none stuck; do $(BUILD_DIR)/psram_test $$c || exit 1; done

# The handshake program of the bridge on a model of a PIO state machine,
# against pulses on REQ. It needs the assembler of the Pico SDK, which a
# build of the firmware leaves in `../build/pioasm/` (the Readme beside
# this folder tells how to build). A copy of the program with one look at
# REQ in place of three must fail the test.
PIOASM=../build/pioasm/pioasm
.PHONY: pio
pio:
	@test -x $(PIOASM) || { echo "$(PIOASM) is missing; build the firmware first, or name the assembler with PIOASM=<path>"; exit 1; }
	@mkdir -p $(BUILD_DIR)
	$(PIOASM) -o hex ../rpbus.pio > $(BUILD_DIR)/rpbus.hex
	python3 -I pio_test.py $(BUILD_DIR)/rpbus.hex
	sed -e 's/^\.define LOOKS_MORE 2 /.define LOOKS_MORE 0 /' ../rpbus.pio > $(BUILD_DIR)/mutant_rpbus.pio
	grep -q '^\.define LOOKS_MORE 0 ' $(BUILD_DIR)/mutant_rpbus.pio
	$(PIOASM) -o hex $(BUILD_DIR)/mutant_rpbus.pio > $(BUILD_DIR)/mutant_rpbus.hex
	! python3 -I pio_test.py $(BUILD_DIR)/mutant_rpbus.hex > $(BUILD_DIR)/mutant_rpbus.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant_rpbus.run | head -3
	@echo "pio: the planted fault was noticed"

# The test of the wires at power-on (`../wires.h`) on the chip itself in
# Verilator, held in reset, with one planted fault in each run, for the pins
# of each board. Two copies of the test must fail: one with no pull-up before
# the bridge drives a wire, which drives against a wire held low, and one
# that drives the other wires instead of pulling them, which drives D0
# against D1 when the two are joined.
VERILATOR=verilator
VERILATOR_ROOT=$(shell $(VERILATOR) --getenv VERILATOR_ROOT)
WIRES_OBJ=$(BUILD_DIR)/wires-obj
# The headers of Verilator and of the model are system headers here, so that -Wextra judges the test alone
WIRES_CXX=g++ -std=c++14 -faligned-new -O2 -Wall -Wextra -Werror -I.. -isystem $(WIRES_OBJ) -isystem $(VERILATOR_ROOT)/include -isystem $(VERILATOR_ROOT)/include/vltstd
WIRES_LIBS=$(WIRES_OBJ)/libVchip.a $(WIRES_OBJ)/libverilated.a -pthread
ifneq ($(shell uname -s),Darwin)
WIRES_LIBS+=-latomic
else
# Verilator declares the legacy time callback weak. Darwin needs the same
# allowance here as in Verilator's own link recipe.
WIRES_LIBS+=-Wl,-U,__Z13sc_time_stampv
endif
.PHONY: wires
wires: $(WIRES_OBJ)/libVchip.a
	$(WIRES_CXX) -o $(BUILD_DIR)/wires_test_pico wires_test.cpp $(WIRES_LIBS)
	$(WIRES_CXX) -DWAVESHARE_RP2350_TINY -o $(BUILD_DIR)/wires_test_waveshare wires_test.cpp $(WIRES_LIBS)
	$(WIRES_CXX) -DTT_DEMOBOARD_V3=1 -o $(BUILD_DIR)/wires_test_demoboard wires_test.cpp $(WIRES_LIBS)
	$(BUILD_DIR)/wires_test_pico
	$(BUILD_DIR)/wires_test_waveshare
	$(BUILD_DIR)/wires_test_demoboard
	@mkdir -p $(BUILD_DIR)/mutant_wires
	sed -e 's/bool is_up = step == 0;/bool is_up = step == 2;/' ../wires.h > $(BUILD_DIR)/mutant_wires/wires.h
	! cmp -s ../wires.h $(BUILD_DIR)/mutant_wires/wires.h
	$(WIRES_CXX) -DWIRES_FILE='"$(BUILD_DIR)/mutant_wires/wires.h"' -o $(BUILD_DIR)/mutant_wires_test wires_test.cpp $(WIRES_LIBS)
	! $(BUILD_DIR)/mutant_wires_test > $(BUILD_DIR)/mutant_wires.run 2>&1
	grep -q 'D0 held low: the test drives D0 1 against a level' $(BUILD_DIR)/mutant_wires.run
	@echo "wires_test: the planted fault (no pull-up before the bridge drives) was noticed"
	sed -e 's/wire_pull(wires\[i\].pin, !level);/wire_drive(wires[i].pin, !level);/' ../wires.h > $(BUILD_DIR)/mutant_wires/wires.h
	! cmp -s ../wires.h $(BUILD_DIR)/mutant_wires/wires.h
	$(WIRES_CXX) -DWIRES_FILE='"$(BUILD_DIR)/mutant_wires/wires.h"' -o $(BUILD_DIR)/mutant_wires_test wires_test.cpp $(WIRES_LIBS)
	! $(BUILD_DIR)/mutant_wires_test > $(BUILD_DIR)/mutant_wires.run 2>&1
	grep -q 'D0 joined to D1: the test drives' $(BUILD_DIR)/mutant_wires.run
	@echo "wires_test: the planted fault (the other wires driven, not pulled, beside the driven one) was noticed"

$(WIRES_OBJ)/libVchip.a: $(CHIP_SRCS) $(CHIP_INFO)
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --cc --build -j 4 -Wall --top-module tt_um_toksaitov_almurut2 --prefix Vchip --Mdir $(WIRES_OBJ) $(CHIP_SRCS) \
	  > $(BUILD_DIR)/wires-obj.log 2>&1 || { tail -20 $(BUILD_DIR)/wires-obj.log; exit 1; }

# The pins of the demo board of Tiny Tapeout, against the chip's `info.yaml`
# and the netlists of the board
.PHONY: pins
pins:
	$(CHIP_CHECK)
	python3 -I pins_test.py $(CHIP_INFO)

$(BUILD_DIR)/devices_test: devices_test.c ../devices.h ../mem.h ../mem_array.c ../../../asc2-emulated/asc.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CCFLAGS) -o $@ devices_test.c ../mem_array.c

$(BUILD_DIR)/load/load_end.h: ../bridge.c ../paired.h
	@mkdir -p $(BUILD_DIR)/load
	awk $(LOAD_LINES) ../paired.h ../bridge.c > $@
	grep -q '^#define LOAD_END ' $@

$(BUILD_DIR)/load_test: load_test.c $(BUILD_DIR)/load/load_end.h ../devices.h ../mem.h ../mem_array.c
	$(CC) $(CCFLAGS) -I$(BUILD_DIR)/load -I.. -o $@ load_test.c ../mem_array.c

$(BUILD_DIR)/load_window_test: load_test.c $(BUILD_DIR)/load/load_end.h ../devices.h ../mem.h ../mem_array.c
	$(CC) $(CCFLAGS) -DBRIDGE_WINDOW=0x2C000 -I$(BUILD_DIR)/load -I.. -o $@ load_test.c ../mem_array.c

$(BUILD_DIR)/load_alone_test: load_test.c $(BUILD_DIR)/load/load_end.h ../devices.h ../mem.h ../mem_array.c
	$(CC) $(filter-out -DBRIDGE_PAIRED,$(CCFLAGS)) -I$(BUILD_DIR)/load -I.. -o $@ load_test.c ../mem_array.c

$(BUILD_DIR)/stage_test: stage_test.c ../devices.h ../paired.h ../disk.h ../mem.h ../mem_array.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CCFLAGS) -I.. -o $@ stage_test.c ../mem_array.c

$(BUILD_DIR)/monitor_test: monitor_test.c ../devices.h ../mem.h ../mem_array.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CCFLAGS) -I.. -o $@ monitor_test.c ../mem_array.c

$(BUILD_DIR)/console_test: console_test.c ../console.h ../devices.h ../mem.h ../mem_array.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CCFLAGS) -o $@ console_test.c ../mem_array.c

$(BUILD_DIR)/psram_test: psram_test.c psram_model.c psram_model.h ../mem.h ../mem_psram.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CCFLAGS) -o $@ psram_test.c psram_model.c ../mem_psram.c

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))

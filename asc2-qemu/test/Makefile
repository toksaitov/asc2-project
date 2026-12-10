# The checks of the Alm port of QEMU, one target each. `make check` in
# asc2-qemu builds QEMU first and runs them all; machine.sh says what each
# check of the machine proves, asm.sh what a group of asm.list does, and
# mmu/run.sh what the programs of mmu/ do, and user/user.sh what each check
# of the user mode proves. `make os` runs os.sh, which is not a part of
# `make check`: it runs the operating systems for minutes.
#
# SPDX-License-Identifier: GPL-2.0-or-later

CHECKS=image dirty-ram ram-size bad-image debug bound until end-file hlt-irq hlt-key last-step freeze-props max-event kbd-pause smoke linux-mmu gdb-xml asm-list asm-user asm-system asm-accelerator asm-devices mmu dot $(if $(filter Linux,$(shell uname -s)),user) trace-check

.PHONY: all asa reftrace trace os $(CHECKS)
all: $(CHECKS)

# The assembler's own Makefile decides whether asa is out of date.
asa:
	$(MAKE) -C ../../asc2-assembler

reftrace:
	$(MAKE) -C ../../asc2-tools/reftrace asc_reftrace

image dirty-ram ram-size bad-image debug freeze-props kbd-pause smoke: asa
	sh machine.sh $@

# These compare a run with that of asc_reftrace.
bound until end-file hlt-irq hlt-key last-step max-event: asa reftrace
	sh machine.sh $@

# The stand-in firmware of the memory code of the Linux port, built and
# checked in asc_reftrace_8m by `make mmu-check` of asc2-linux.
linux-mmu:
	$(MAKE) -C ../../asc2-linux mmu-check
	sh machine.sh linux-mmu

# The descriptions of the registers in gdb-xml/ are copies of those of
# asc2-tools/gdbstub, the debugger's own.
gdb-xml:
	sh ../../asc2-tools/gdbstub/copy-xml.sh --check qemu

# asm.sh and trace.sh refuse a manifest with a group that they do not know,
# and a group asked for that is empty or has no programs, before they run
# any program.
asm-list:
	sh asm-list.sh

# The programs of the user group of asm.list, each in normal and in lockstep
# mode, against asc_reftrace.
asm-user: asa reftrace
	sh asm.sh user

# The programs of the system group: exceptions, `int`, `iret`, the modes,
# paging and the TLB.
asm-system: asa reftrace
	sh asm.sh system

# The programs of the accelerator group: the array of the dot products and
# `dot4`, through the helpers of dot_helper.c.
asm-accelerator: asa reftrace
	sh asm.sh accelerator

# The programs of the devices group: the timer, the keyboard, the console,
# the disk, the screen and the button of the bridge, with their interrupts.
asm-devices: asa reftrace
	sh asm.sh devices

# The programs of mmu/, which check QEMU's translations against the TLB, and
# the reads of memory through QEMU's gdbstub.
mmu: asa reftrace
	sh mmu/run.sh

# The helpers of the dot-product unit against asc.h, a host program that
# needs no build of QEMU.
dot:
	$(MAKE) -C dot

# The checks of the user mode, qemu-alm, but the session of the kernel.
user:
	$(MAKE) -C user

# Self-checks of the pipe trace comparer, `-M asc2,trace=PATH`, and smoke.s.
trace-check: asa reftrace
	sh trace/check.sh
	sh trace.sh smoke

# Full retirement-trace comparison against asc_reftrace over pipes.
trace: asa reftrace
	sh trace.sh

# The sessions of the operating systems of ../../asc2-tests and the programs
# of its network in lockstep, and the table of their times in normal mode and
# in asc_reftrace. Each make below knows what it has built; os.sh makes the
# disk of linux-mmu in its scratch. `make os SUITES=xv6` runs one suite.
SUITES=

os:
	$(MAKE) -C ../../asc2-tests rach2 nn-images
	$(MAKE) -C ../../asc2-tests/linux $(abspath ../../asc2-tests/linux/build)/disk.img
	$(MAKE) -C ../../asc2-xv6 all
	$(MAKE) -C ../../asc2-tools/krffs all
	$(MAKE) -C ../../asc2-tools/reftrace asc_reftrace_8m
	sh os.sh $(SUITES)

# SPDX-License-Identifier: GPL-2.0

always-$(KBUILD_BUILTIN) := vmlinux.lds

obj-y := head.o entry.o setup.o traps.o irq.o time.o process.o signal.o \
	 ptrace.o syscall_table.o early_printk.o array.o

obj-$(CONFIG_KGDB) += kgdb.o kgdb-xml.o

# The target description that kgdb sends GDB: kgdb-xml.S includes the
# files of gdb-xml/, which asc2-tools/gdbstub/copy-xml.sh keeps current.
AFLAGS_kgdb-xml.o += -I$(src)
$(obj)/kgdb-xml.o: $(src)/gdb-xml/target.xml $(src)/gdb-xml/alm-core.xml \
		   $(src)/gdb-xml/alm-sys.xml $(src)/gdb-xml/alm-dot.xml

# The instructions that test/kgdb/run.sh steps through.
obj-$(CONFIG_KGDB) += kgdb-steps.o

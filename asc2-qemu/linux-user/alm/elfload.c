/*
 * The ELF loader's questions about an Alm program. Alm has one CPU model,
 * `asc2`, the CPU of the Almurut II SoC, which `target/alm/cpu.c`
 * registers.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu.h"
#include "loader.h"
#include "target_elf.h"

const char *get_elf_cpu_model(uint32_t eflags)
{
    return "asc2";
}

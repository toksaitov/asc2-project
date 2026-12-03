# The Alm CPU: the translator, the helpers and the gdbstub, for both the
# machine and user mode; the address translation for the machine only.
#
# SPDX-License-Identifier: GPL-2.0-or-later

gen = decodetree.process('insn.decode')

alm_ss = ss.source_set()
alm_ss.add(gen)
alm_ss.add(files(
  'cpu.c',
  'dot_helper.c',
  'excp_helper.c',
  'gdbstub.c',
  'op_helper.c',
  'retire_trace.c',
  'sys_helper.c',
  'translate.c',
))

alm_system_ss = ss.source_set()
alm_system_ss.add(files(
  'mmu_helper.c',
))

target_arch += {'alm': alm_ss}
target_system_arch += {'alm': alm_system_ss}

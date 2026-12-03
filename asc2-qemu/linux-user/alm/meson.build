# The user-mode emulation of Alm: the header of the syscall numbers, made
# from syscall.tbl.
#
# SPDX-License-Identifier: GPL-2.0-or-later

syscall_nr_generators += {
  'alm': generator(sh,
                   arguments: [ meson.current_source_dir() / 'syscallhdr.sh', '@INPUT@', '@OUTPUT@', '@EXTRA_ARGS@' ],
                   output: '@BASENAME@_nr.h')
}

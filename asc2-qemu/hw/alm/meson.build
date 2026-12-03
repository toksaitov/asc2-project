# The ASC2 machine: the Almurut II SoC with its memory and devices.
#
# SPDX-License-Identifier: GPL-2.0-or-later

alm_ss = ss.source_set()
alm_ss.add(when: 'CONFIG_ASC2', if_true: files('asc2.c'))

hw_arch += {'alm': alm_ss}

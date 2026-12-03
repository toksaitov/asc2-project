# The padding of the joint test: 144 KB of code between the halves of GCC
# and clang, more than the 128 KB that a call by name reaches, and little
# enough that the image fits the 256 KB of the boot ROM.
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
    .section .text
pad:
    .space 0x24000

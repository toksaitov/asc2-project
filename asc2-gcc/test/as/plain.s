# Assembly that GCC passes to the assembler as it is.
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

.section .text
.globl plain
plain:
    li 0x2a r0
    ret

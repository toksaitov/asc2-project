# Assembly that GCC runs through the preprocessor first.
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

#define ANSWER 0x2b

.section .text
.globl macro
macro:
    li ANSWER r0
    ret

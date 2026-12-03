# Assembly whose body is in a file of an include directory, which as.sh
# names with -I.
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

.section .text
.globl included
included:
.include "body.s"
    ret

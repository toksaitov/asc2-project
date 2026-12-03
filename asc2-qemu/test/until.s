# The image of the check `until` of machine.sh: it prints "ok" on the
# console and then counts in `r2` for ever. With `until=ok` the run must end
# with 0 when the store of the "k" retires, with that store's row in the
# end file, as `asc_reftrace -u ok` ends it; a run that went on would have
# another count in `r2`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80ff0000 r3
    li 0x6f r1
    sr r1 0x14(r3)
    li 0x6b r1
    sr r1 0x14(r3)
    li 0x0 r2
_count:
    add 0x1 r2
    jmp _count

# QEMU's translations and the TLB: a ninth page takes the place of the first.
#
# QEMU keeps translations of its own, far more than the 8 of the CPU's TLB.
# They may hold only what the TLB holds: a page that the TLB has lost must
# be read through the page table again, as the CPU reads it. The test
# points nine pages at nine physical pages, reads eight of them, points all
# nine at another page, and reads the ninth, which takes the place of the
# first in the TLB. The first page then reads through its new entry, in
# kernel mode and in user mode, and again through its old entry once the
# TLB has lost the new one: QEMU keeps the translations of each mode apart.
#
# The code in user mode is fetched through the TLB too, from the page of
# the boot ROM that holds it, and its entry takes a place of its own. The
# comments give the entries of the TLB as e0-e7.
#
# The pages of the test:
#
#     0x10000 the top page table; its second entry names the second table
#             of the data, its third the second table of the code
#     0x11000 the second page table of the data
#     0x12000 the second page table of the code
#     0x20000 the physical pages of the virtual pages 0x400000-0x408000,
#     -0x28000 which begin with the words 0x100-0x108
#     0x29000 the page that all nine name later, which begins with 0x999
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80030000 sp

    # Every exception fails the test, but `int`, which returns to kernel
    # mode.
    li 0x80000000 r0
    li fail r1
    li 0x6 r2
_vector_next:
    sr r1 0(r0)
    add 0x4 r0
    sub 0x1 r2
    jne _vector_next
    li on_int r1
    sr r1 0(r0)

    li 0x80010000 r0
    call clear_page
    li 0x80011000 r0
    call clear_page
    li 0x80012000 r0
    call clear_page
    li 0x80010000 r0
    li 0x00011007 r1
    sr r1 4(r0)
    li 0x00012007 r1
    sr r1 8(r0)
    call map_nine

    # The page of the code in user mode, read only, at its physical address.
    li user_read r0
    li 0x7ffff000 r1
    and r1 r0
    mov r0 r1
    shr 0xa r1
    and 0xffc r1
    li 0x80012000 r2
    add r1 r2
    or 0x5 r0
    sr r0 0(r2)

    li 0x80020000 r0
    li 0x100 r1
_mark_next:
    sr r1 0(r0)
    add 0x1000 r0
    add 0x1 r1
    cmp 0x109 r1
    jne _mark_next
    li 0x80029000 r0
    li 0x999 r1
    sr r1 0(r0)

    li 0x00010000 r0
    mov r0 cr3
    li 0x1 r0
    mov r0 cr0

    # Eight reads fill the TLB: e0-e7 hold the pages 0-7.
    li 0x1 r7
    li 0x0 r2
    li 0x7 r3
    call expect_old

    # The eight translations hide the change of the table.
    li 0x2 r7
    call map_nine_to_x
    li 0x0 r2
    li 0x7 r3
    call expect_old

    # The ninth page takes the place of the first in e0.
    li 0x3 r7
    li 0x8 r0
    call read_page
    cmp 0x999 r0
    jne fail

    # The first page reads through its new entry in user mode. The code
    # takes e1 from the page 1, and the page 0 takes e2 from the page 2.
    li 0x4 r7
    li 0x0 r0
    call read_page_user
    cmp 0x999 r0
    jne fail

    # The pages 3-7 keep their old translations.
    li 0x5 r7
    li 0x3 r2
    li 0x7 r3
    call expect_old

    # The page 1 reads through its new entry, in e3; the page 0 is still in
    # e2; and the page 2 reads through its new entry in user mode, in e4.
    li 0x6 r7
    li 0x1 r0
    call read_page
    cmp 0x999 r0
    jne fail
    li 0x0 r0
    call read_page
    cmp 0x999 r0
    jne fail
    li 0x2 r0
    call read_page_user
    cmp 0x999 r0
    jne fail

    # Back to the first table. The pages 3-8 read through it, and take e5-e7
    # and e0-e2: the page 0 has left the TLB, in both modes. Its read in user
    # mode reads its old physical page.
    li 0x7 r7
    call map_nine
    li 0x3 r2
    li 0x8 r3
    call expect_old
    li 0x0 r0
    call read_page_user
    cmp 0x100 r0
    jne fail

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

# Fills the page at the address in `r0` with zeros.
clear_page:
    mov r0 r1
    add 0x1000 r1
    li 0x0 r2
_clear_page_next:
    sr r2 0(r0)
    add 0x4 r0
    cmp r1 r0
    jne _clear_page_next
    ret

# Points the nine pages at the physical pages 0x20000-0x28000, for user
# mode too. The entry of the page 0x400000 is the first of the second table.
map_nine:
    li 0x80011000 r0
    li 0x00020007 r1
    li 0x9 r2
_map_nine_next:
    sr r1 0(r0)
    add 0x4 r0
    add 0x1000 r1
    sub 0x1 r2
    jne _map_nine_next
    ret

# Points all nine pages at the physical page 0x29000.
map_nine_to_x:
    li 0x80011000 r0
    li 0x00029007 r1
    li 0x9 r2
_map_nine_to_x_next:
    sr r1 0(r0)
    add 0x4 r0
    sub 0x1 r2
    jne _map_nine_to_x_next
    ret

# Returns the first word of the page whose number (0-8) is in `r0`.
read_page:
    shl 0xc r0
    li 0x00400000 r1
    add r1 r0
    lr 0(r0) r0
    ret

# The same read in user mode: `iret` enters the code below with U set, and
# its `int` comes back to `on_int` in kernel mode, which frees the trap
# record again.
read_page_user:
    shl 0xc r0
    li 0x00400000 r1
    add r1 r0
    li user_read r1
    li 0x7fffffff r2
    and r2 r1
    mov r1 cr1
    li 0x20 r1
    mov r1 cr4
    iret
user_read:
    lr 0(r0) r0
    int 0x1
on_int:
    li 0x1 r1
    mov r1 cr0
    ret

# Fails the test unless the pages from the number in `r2` to the number in
# `r3` still read as the physical pages of `map_nine`.
expect_old:
    push lr
_expect_old_next:
    mov r2 r0
    call read_page
    mov r2 r1
    add 0x100 r1
    cmp r1 r0
    jne fail
    add 0x1 r2
    cmp r3 r2
    jle _expect_old_next
    pop lr
    ret

# QEMU's translations and the TLB: data takes the place of the code's page.
#
# The CPU translates the address of every fetch. When a load refills the
# TLB over the entry of the page that the code runs from, the next fetch
# misses and refills it again, over another entry. QEMU translates a block
# of instructions once, so it must end the block after such a load, or it
# would run on and keep the entry that the CPU gives up. The refill is the
# chip's own here: the S bit of `cr0` is clear.
#
# The code runs from the virtual page 0x410000, copied to the physical page
# 0x2a000. The comments give the entries of the TLB as e0-e7.
#
# The pages of the test:
#
#     0x10000 the top page table; its second entry names the second table
#     0x11000 the second page table
#     0x20000 the physical pages of the virtual pages 0x400000-0x408000,
#     -0x28000 which begin with the words 0x100-0x108
#     0x29000 the page that a changed entry names, which begins with 0x999
#     0x2a000 the physical page of the code, at 0x410000
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80030000 sp

    # Every exception fails the test.
    li 0x80000000 r0
    li fail r1
    li 0x8 r2
_vector_next:
    sr r1 0(r0)
    add 0x4 r0
    sub 0x1 r2
    jne _vector_next

    li 0x80010000 r0
    call clear_page
    li 0x80011000 r0
    call clear_page
    li 0x80010000 r0
    li 0x00011003 r1
    sr r1 4(r0)
    li 0x80011040 r0
    li 0x0002a003 r1
    sr r1 0(r0)

    li 0x80029000 r0
    li 0x999 r1
    sr r1 0(r0)

    li 0x00010000 r0
    mov r0 cr3
    li 0x1 r0
    mov r0 cr0

    # Eight loads in one run of instructions. The fetch of the first takes
    # e0 for the code, and the pages 0-6 take e1-e7. The page 7 takes e0,
    # so the next fetch takes e1 from the page 0. The page 0 is then read
    # through its changed entry.
    li 0x1 r7
    call map_nine
    li straight r1
    li straight_end r3
    call copy_code
    call flush
    li 0x00400000 r1
    li 0x00029003 r2
    li 0x80011000 r3
    li 0x0 r4
    li 0x00410000 r0
    call r0
    cmp 0x999 r4
    jne fail

    # A loop over the pages 0-7, 27 reads, from the code's page: nine pages
    # take the eight entries in turn, so every read misses. Each read
    # changes the entry of its page, so a later read gives 0x999 when the
    # page has been refilled since, and its old word when it has stayed in
    # the TLB. The sum is the emulator's; a machine that kept the entries
    # of the data and lost the code's would read the old words, 0x1b57.
    li 0x2 r7
    call map_nine
    li loop r1
    li loop_end r3
    call copy_code
    call flush
    li 0x00400000 r1
    li 0x00029003 r2
    li 0x80011000 r3
    li 0x0 r4
    li 0x1b r5
    li 0x0 r6
    li 0x00410000 r0
    call r0
    li 0x0000be77 r0
    cmp r0 r4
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

# Copies the code from the address in `r1` up to the address in `r3` to the
# page of the code, through the kernel window.
copy_code:
    li 0x8002a000 r2
_copy_code_next:
    lr 0(r1) r0
    sr r0 0(r2)
    add 0x4 r1
    add 0x4 r2
    cmp r3 r1
    jne _copy_code_next
    ret

# Makes the CPU forget the translations it remembers.
flush:
    mov cr3 r0
    mov r0 cr3
    ret

# Points the nine pages at the physical pages 0x20000-0x28000 and marks
# each with its word.
map_nine:
    li 0x80011000 r0
    li 0x00020003 r1
    li 0x80020000 r2
    li 0x100 r3
_map_nine_next:
    sr r1 0(r0)
    sr r3 0(r2)
    add 0x4 r0
    add 0x1000 r1
    add 0x1000 r2
    add 0x1 r3
    cmp 0x109 r3
    jne _map_nine_next
    ret

# The code of the first check: `r1` holds 0x400000, `r2` the changed entry
# and `r3` the address of the entry of the page 0.
straight:
    lr 0(r1) r0
    lr 0x1000(r1) r0
    lr 0x2000(r1) r0
    lr 0x3000(r1) r0
    lr 0x4000(r1) r0
    lr 0x5000(r1) r0
    lr 0x6000(r1) r0
    lr 0x7000(r1) r0
    sr r2 0(r3)
    lr 0(r1) r4
    ret
straight_end:

# The code of the second check: `r5` reads from the page in `r6` on, each
# added to `r4`, and each followed by the change of its page's entry.
loop:
    mov r6 r0
    shl 0xc r0
    add r1 r0
    lr 0(r0) r0
    add r0 r4
    mov r6 r0
    shl 0x2 r0
    add r3 r0
    sr r2 0(r0)
    add 0x1 r6
    cmp 0x8 r6
    jne _loop_next
    li 0x0 r6
_loop_next:
    sub 0x1 r5
    jne loop
    ret
loop_end:

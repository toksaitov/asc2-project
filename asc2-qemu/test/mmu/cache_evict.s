# QEMU's translations and the TLB under the instruction cache: data takes
# the place of the code's page while the cache holds the code.
#
# With C of `cr0` set, a fetch of a word that the cache holds asks nothing
# of the TLB. The loop below runs twice from the virtual page 0x410000.
# The first time its words come into the cache, and its loads take the
# entries of the TLB after the code's e0: the read-only page 0x408000 e1,
# the pages 0x400000-0x405000 e2-e7. The second time its eighth load reads
# the page 0x406000, which takes e0, the code's entry. The store after it
# comes from the cache, so the CPU refills nothing and keeps e1, and the
# store, now to the read-only page, is refused by that entry: a page fault
# whose cause in `cr5` holds no level of the page table. Had the fetch of
# the store refilled the code's page, over e1, the store would have found
# the read-only page in the second table, at the level 2.
#
# QEMU keeps the tags of the cache in lockstep mode alone, so mmu/run.sh
# runs this program in lockstep alone.
#
# The pages of the test:
#
#     0x10000 the top page table; its second entry names the second table
#     0x11000 the second page table
#     0x20000 the physical pages of the virtual pages 0x400000-0x406000
#     -0x26000
#     0x28000 the physical page of 0x408000, which is read-only
#     0x2a000 the physical page of the code, at 0x410000
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80030000 sp

    # Every exception fails the test, but the page fault of the store.
    li 0x80000000 r0
    li fail r1
    li 0x8 r2
_vector_next:
    sr r1 0(r0)
    add 0x4 r0
    sub 0x1 r2
    jne _vector_next
    li 0x80000000 r0
    li on_fault r1
    sr r1 12(r0)

    li 0x80010000 r0
    call clear_page
    li 0x80011000 r0
    call clear_page
    li 0x80010000 r0
    li 0x00011003 r1
    sr r1 4(r0)

    # The second table: 0x400000-0x406000 writable, 0x408000 read-only, and
    # the code's page.
    li 0x80011000 r0
    li 0x00020003 r1
    li 0x7 r2
_map_next:
    sr r1 0(r0)
    add 0x4 r0
    add 0x1000 r1
    sub 0x1 r2
    jne _map_next
    li 0x80011000 r0
    li 0x00028001 r1
    sr r1 0x20(r0)
    li 0x0002a003 r1
    sr r1 0x40(r0)

    li loop r1
    li loop_end r3
    call copy_code

    # Paging and the cache on, with the chip's own refill.
    li 0x00010000 r0
    mov r0 cr3
    li 0x11 r0
    mov r0 cr0

    # The second store of the loop faults, and the handler ends the test.
    li 0x1 r7
    li 0x00400000 r1
    li 0x00408000 r2
    mov r1 r3
    li 0x99 r4
    li 0x2 r5
    mov r1 r6
    li 0x00410000 r0
    call r0
    jmp fail

# The page fault of the store, which the entry e1 refused: P and W and the
# vector 3, and the read-only page in `cr2`.
on_fault:
    li 0x2 r7
    mov cr5 r0
    li 0x00030003 r1
    cmp r1 r0
    jne fail
    li 0x3 r7
    mov cr2 r0
    cmp r2 r0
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

# The loop: `r1` holds 0x400000 and `r2` the read-only page, `r5` counts
# the times. The first time `r3`, the page of the store, and `r6`, that of
# the eighth load, are the first page; the second time they are the
# read-only page and the page 0x406000.
loop:
    lr 0(r2) r0
    lr 0(r1) r0
    lr 0x1000(r1) r0
    lr 0x2000(r1) r0
    lr 0x3000(r1) r0
    lr 0x4000(r1) r0
    lr 0x5000(r1) r0
    lr 0(r6) r0
    sr r4 0(r3)
    mov r2 r3
    li 0x00406000 r6
    sub 0x1 r5
    jne loop
    ret
loop_end:

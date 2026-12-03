# QEMU's translations and the TLB: a running page of code takes another
# physical page.
#
# A kernel that changes the mapping of code writes a control register
# before the code runs again: the write empties the TLB and the
# instruction cache, and the next fetch reads the page table. QEMU keeps
# the blocks it has translated, chained one to the next, by their
# physical addresses; after the write it must look them up again from the
# new translation. The cache is on here, as a kernel turns it on.
#
# The code runs from the virtual page 0x410000. It runs a loop of four
# additions, points its own page at another physical page, writes `cr3`
# and goes back to the loop, which now comes from the other page. The two
# copies differ in the amount that the loop adds.
#
# The pages of the test:
#
#     0x10000 the top page table; its second entry names the second table
#     0x11000 the second page table
#     0x2a000 the physical page of the code at first, which adds 0x1
#     0x2b000 the physical page of the code later, which adds 0x100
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

    li code_one r1
    li code_one_end r3
    li 0x8002a000 r2
    call copy_code
    li code_two r1
    li code_two_end r3
    li 0x8002b000 r2
    call copy_code

    # Paging on, with the instruction cache.
    li 0x00010000 r0
    mov r0 cr3
    li 0x11 r0
    mov r0 cr0

    # Four additions from each page.
    li 0x1 r7
    li 0x00010000 r0
    li 0x0002b003 r2
    li 0x80011040 r3
    li 0x0 r4
    li 0x0 r6
    li 0x00410000 r1
    call r1
    cmp 0x404 r4
    jne fail

    # The loop twice again from the second page, around a write to `cr3`
    # that changes nothing. Then a load through `cr7` replaces the entry of
    # the page in place with one that names the first page, and the loop
    # adds from there.
    li 0x2 r7
    li 0x0 r6
    li 0x00410000 r1
    call r1
    cmp 0xc04 r4
    jne fail
    li 0x00410000 r0
    mov r0 cr2
    li 0x0002a003 r0
    mov r0 cr7
    li 0x1 r6
    li 0x00410000 r1
    call r1
    cmp 0xc08 r4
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
# address in `r2`.
copy_code:
    lr 0(r1) r0
    sr r0 0(r2)
    add 0x4 r1
    add 0x4 r2
    cmp r3 r1
    jne copy_code
    ret

# The two copies of the code. `r0` holds the value for `cr3`, `r2` the
# entry that names the second page and `r3` its address; `r6` is 0 on the
# first pass, when the code changes its own page.
code_one:
    li 0x4 r5
_code_one_add:
    add 0x1 r4
    sub 0x1 r5
    jne _code_one_add
    cmp 0x0 r6
    jne _code_one_done
    li 0x1 r6
    sr r2 0(r3)
    mov r0 cr3
    jmp code_one
_code_one_done:
    ret
code_one_end:

code_two:
    li 0x4 r5
_code_two_add:
    add 0x100 r4
    sub 0x1 r5
    jne _code_two_add
    cmp 0x0 r6
    jne _code_two_done
    li 0x1 r6
    sr r2 0(r3)
    mov r0 cr3
    jmp code_two
_code_two_done:
    ret
code_two_end:

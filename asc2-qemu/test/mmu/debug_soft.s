# QEMU's debug reads and the TLB, with the kernel's own refill.
#
# A debugger reads memory at the addresses of the program: through the TLB,
# then through the page table as the chip's lookup reads it, and it loads
# nothing into the TLB. debug.py stops the program at `stop`, reads the
# page 0x401000, which is mapped and not in the TLB, and the address
# 0x402000, which is not mapped, and lets it run on. The program counts
# the misses of its own reads in `r6`: had the debugger's read loaded the
# entry, the read after `stop` would hit.
#
# A debugger reads RAM and the boot ROM alone, never a device, so debug.py
# also reads the registers of the bridge, at the physical 0xff0000, through
# the TLB at 0x404000, through the page table at 0x403000 and through the
# kernel window at 0x80ff0000, and each read must answer an error.
#
# A debugger's write is translated whole before any byte of it is written.
# The page 0x7fe000 maps the second page table, so the last word of that
# page is the entry of the next page, 0x7ff000. debug.py writes 8 bytes at
# 0x7feffc, whose first word remaps 0x7ff000 and whose second word must
# still reach the page that 0x7ff000 named when the write began.
#
# The S bit of `cr0` is set, so a miss raises `TLB_MISS` (vector 4), and the
# handler loads the entry through `cr7`.
#
# The pages of the test:
#
#     0x10000 the top page table; its second entry names the second table
#     0x11000 the second page table, also the physical page of 0x7fe000
#     0x20000 the physical page of 0x400000, which begins with 0x100
#     0x21000 the physical page of 0x401000, which begins with 0x101
#     0x22000 the physical page of 0x7ff000, which begins with 0
#     0x23000 a page that begins with 0, which no entry names
#    0xff0000 the registers of the bridge, the physical page of 0x403000
#             in the second table and of 0x404000 in the TLB
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80030000 sp

    # Every exception fails the test, but the miss.
    li 0x80000000 r0
    li fail r1
    li 0x8 r2
_vector_next:
    sr r1 0(r0)
    add 0x4 r0
    sub 0x1 r2
    jne _vector_next
    li 0x80000000 r0
    li on_miss r1
    sr r1 16(r0)

    li 0x80010000 r0
    call clear_page
    li 0x80011000 r0
    call clear_page
    li 0x80010000 r0
    li 0x00011003 r1
    sr r1 4(r0)
    li 0x80011000 r0
    li 0x00020003 r1
    sr r1 0(r0)
    li 0x00021003 r1
    sr r1 4(r0)
    li 0x00ff0003 r1
    sr r1 12(r0)
    li 0x00011003 r1
    sr r1 0xff8(r0)
    li 0x00022003 r1
    sr r1 0xffc(r0)
    li 0x80020000 r0
    li 0x100 r1
    sr r1 0(r0)
    li 0x80021000 r0
    li 0x101 r1
    sr r1 0(r0)
    li 0x0 r1
    li 0x80022000 r0
    sr r1 0(r0)
    li 0x80023000 r0
    sr r1 0(r0)

    # Paging on, with the refill by the kernel.
    li 0x00010000 r0
    mov r0 cr3
    li 0x3 r0
    mov r0 cr0

    # The first page misses once.
    li 0x1 r7
    li 0x0 r6
    li 0x00400000 r2
    lr 0(r2) r3
    cmp 0x1 r6
    jne fail
    cmp 0x100 r3
    jne fail

    # The kernel loads the bridge's page for 0x404000 with no access to it.
    li 0x00404000 r0
    mov r0 cr2
    li 0x00ff0003 r0
    mov r0 cr7

    # The second page misses once, after the debugger's reads.
    li 0x2 r7
stop:
    lr 0x1000(r2) r4
    lr 0x1000(r2) r5
    cmp 0x2 r6
    jne fail
    cmp 0x101 r4
    jne fail
    cmp 0x101 r5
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

# Loads the entry of the page in `cr2` from the second table, the one table
# of the test, and counts the miss.
on_miss:
    add 0x1 r6
    mov cr2 r0
    shr 0xa r0
    and 0xffc r0
    li 0x80011000 r1
    add r1 r0
    lr 0(r0) r0
    test 0x1 r0
    je fail
    mov r0 cr7
    iret

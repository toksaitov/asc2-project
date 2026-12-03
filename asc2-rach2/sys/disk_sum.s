# uint32_t sum_sector(const void *buf)
#
# Returns the sum of the 1024 words of a sector's buffer, modulo 2^32, which
# `disk.c` checks with the RP2040 after each read and before each write.
#
# Every instruction and every load is a transaction on the bus, and the loop
# in C takes several of each for a word. Here a word takes two instructions,
# a load and an add, and the loop sums eight words at a time.

.global sum_sector

.section .text
sum_sector:
    lr 0(sp) r1
    mov r1 r2
    add 0x1000 r2
    li 0x0 r0
_sum_next:
    lr 0(r1) r3
    add r3 r0
    lr 4(r1) r3
    add r3 r0
    lr 8(r1) r3
    add r3 r0
    lr 12(r1) r3
    add r3 r0
    lr 16(r1) r3
    add r3 r0
    lr 20(r1) r3
    add r3 r0
    lr 24(r1) r3
    add r3 r0
    lr 28(r1) r3
    add r3 r0
    add 0x20 r1
    cmp r2 r1
    jne _sum_next
    ret

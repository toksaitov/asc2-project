# The devices of the RP2040: the sum that checks a sector of the disk.
#
# The CPU reads a buffer of the disk word by word over the bus, so a word
# that a wire of the bus has changed on its way reaches the kernel unseen.
# The sum of a sector checks it from end to end: the sum of its 1024 words,
# modulo 2^32. The registers (see `rp_disk.s` for the others):
#
#     0x80ff0080 disk sum: after a read the CPU writes the sum of the
#                buffer, and the RP2040 compares it with the sum of the
#                sector that it has put there; only the first sum after a
#                read is its check. Before a write the CPU writes the sum
#                of the buffer, and the RP2040 writes the sector only if its
#                RAM has that sum. Reads as the sum that the RP2040 holds
#     0x80ff002c disk status: 0x4 = the sums have differed: the read must
#                be done again, or, with 0x2, the write has written nothing
#
# A test register of the RP2040 changes one bit, as a broken wire would:
#
#     0x80ff0084 a write of n makes the RP2040 flip bit 0 of the value of
#                the n-th access after the write; reads as the number of
#                accesses left
#
# The disk of this test has four sectors. It starts with the bytes
# "ALMURUT2"; all other bytes are zero. The sum of the sector 0 is
# 0x554d4c41 + 0x32545552 = 0x87a1a193.
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.

.section .text
main:
    li 0x80030000 sp
    li 0x80ff0000 r3

    # Read the sector 0. The RP2040 holds its sum, and the same sum from
    # the CPU leaves the status clear.
    li 0x1 r7
    li 0x0 r0
    li 0x00020000 r1
    li 0x1 r2
    call start_disk
    call wait_for_disk
    cmp 0x0 r0
    jne fail
    lr 0x80(r3) r0
    li 0x87a1a193 r2
    cmp r2 r0
    jne fail
    li 0x80020000 r1
    li 0x0 r2
    call sum_sector
    li 0x87a1a193 r2
    cmp r2 r0
    jne fail
    sr r0 0x80(r3)
    lr 0x2c(r3) r0
    cmp 0x0 r0
    jne fail

    # Read it again, and let bit 0 of its first word flip on the way to the
    # CPU: "ALMU" reaches it as "@LMU". The sums differ.
    li 0x2 r7
    li 0x0 r0
    li 0x00020000 r1
    li 0x1 r2
    call start_disk
    call wait_for_disk
    cmp 0x0 r0
    jne fail
    li 0x80020000 r1
    li 0x2 r2
    call sum_sector
    li 0x87a1a192 r2
    cmp r2 r0
    jne fail
    sr r0 0x80(r3)
    lr 0x2c(r3) r0
    cmp 0x4 r0
    jne fail
    # Only the first sum after a read is its check.
    li 0x87a1a193 r0
    sr r0 0x80(r3)
    lr 0x2c(r3) r0
    cmp 0x4 r0
    jne fail
    # The bit has flipped on the bus only: the buffer is right.
    li 0x80020000 r1
    lr 0(r1) r0
    li 0x554d4c41 r2
    cmp r2 r0
    jne fail
    lr 0x84(r3) r0
    cmp 0x0 r0
    jne fail

    # The read done again clears the status, and the right sum keeps it
    # clear.
    li 0x3 r7
    li 0x0 r0
    li 0x00020000 r1
    li 0x1 r2
    call start_disk
    call wait_for_disk
    cmp 0x0 r0
    jne fail
    li 0x80020000 r1
    li 0x0 r2
    call sum_sector
    sr r0 0x80(r3)
    lr 0x2c(r3) r0
    cmp 0x0 r0
    jne fail

    # Fill the buffer at 0x21000 with numbers, whose sum is 0x805fe00, and
    # sum it with bit 0 of its first word flipped on the way to the CPU. The
    # RP2040 refuses to write the sector 2 with that sum, and the sector
    # stays zero.
    li 0x4 r7
    li 0x80021000 r1
    li 0x0 r0
_fill_4:
    mov r0 r2
    mul 0x101 r2
    sr r2 0(r1)
    add 0x4 r1
    add 0x1 r0
    cmp 0x400 r0
    jne _fill_4
    li 0x80021000 r1
    li 0x2 r2
    call sum_sector
    li 0x805fe01 r2
    cmp r2 r0
    jne fail
    sr r0 0x80(r3)
    li 0x2 r0
    li 0x00021000 r1
    li 0x2 r2
    call start_disk
    call wait_for_disk
    cmp 0x6 r0
    jne fail
    call read_sector_2
    cmp 0x0 r0
    jne fail

    # The sum itself may flip on its way to the RP2040; the write is
    # refused all the same. The first access after the order is the fetch
    # of the `sr`, and the second is its write.
    li 0x5 r7
    li 0x80021000 r1
    li 0x0 r2
    call sum_sector
    li 0x2 r2
    sr r2 0x84(r3)
    sr r0 0x80(r3)
    lr 0x80(r3) r2
    li 0x805fe01 r0
    cmp r0 r2
    jne fail
    li 0x2 r0
    li 0x00021000 r1
    li 0x2 r2
    call start_disk
    call wait_for_disk
    cmp 0x6 r0
    jne fail
    call read_sector_2
    cmp 0x0 r0
    jne fail

    # With the right sum the sector is written, and it reads back with
    # that sum.
    li 0x6 r7
    li 0x80021000 r1
    li 0x0 r2
    call sum_sector
    sr r0 0x80(r3)
    li 0x2 r0
    li 0x00021000 r1
    li 0x2 r2
    call start_disk
    call wait_for_disk
    cmp 0x0 r0
    jne fail
    call read_sector_2
    li 0x805fe00 r2
    cmp r2 r0
    jne fail

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

# Starts the command in `r2` on the sector in `r0` with the buffer at the
# physical address in `r1`.
start_disk:
    sr r0 0x20(r3)
    sr r1 0x24(r3)
    sr r2 0x28(r3)
    ret

# Waits until no disk command is running and returns the disk status in `r0`.
wait_for_disk:
    li 0x2710 r1
_wait_for_disk_next:
    lr 0x2c(r3) r0
    test 0x1 r0
    je _wait_for_disk_end
    sub 0x1 r1
    jne _wait_for_disk_next
    jmp fail
_wait_for_disk_end:
    ret

# Reads the sector 2 into the buffer at 0x22000, checks it by its sum, and
# returns the sum in `r0`. A `call` keeps its return address in `lr`, so
# this routine keeps its own on the stack while it calls the others.
read_sector_2:
    push lr
    li 0x2 r0
    li 0x00022000 r1
    li 0x1 r2
    call start_disk
    call wait_for_disk
    cmp 0x0 r0
    jne fail
    li 0x80022000 r1
    li 0x0 r2
    call sum_sector
    sr r0 0x80(r3)
    lr 0x2c(r3) r2
    cmp 0x0 r2
    jne fail
    pop lr
    ret

# Returns in `r0` the sum of the 1024 words of the buffer at `r1`. With 0x2
# in `r2` the RP2040 flips bit 0 of the first word on its way to the CPU:
# the first access after the order is the fetch of the `lr`, and the second
# is its read.
sum_sector:
    li 0x0 r0
    li 0x400 r5
    cmp 0x0 r2
    je _sum_next
    sr r2 0x84(r3)
_sum_next:
    lr 0(r1) r4
    add r4 r0
    add 0x4 r1
    sub 0x1 r5
    jne _sum_next
    ret

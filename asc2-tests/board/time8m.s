# Times on the 8 MB build of the Tang Nano 20K, paired with its bridge: the
# blit of the largest picture, 128 by 64, and the read of a sector of the
# disk, each with the data in the RAM of the bridge, in the SDRAM of the
# FPGA, and across the line between the two.
#
# Paired, the bridge keeps RAM below 0x2C000 and the FPGA the rest. A
# picture that lies in the SDRAM, whole or in part, goes through the picture
# stage of the bridge, and a sector read into the SDRAM through its copy
# stage. Unpaired, neither stage works, and the program fails.
#
# The program reads the clock register, which counts microseconds since the
# reset, before and after each blit and each read, and prints the longest
# and the shortest of 16 for each case in decimal. The time of a blit runs
# from the read of the clock before the write of the blit register to the
# read after it, so it holds the answer to the write and one read of the
# clock; the line of two reads in a row gives that part alone. After the
# blits the frame memory must hold the picture word for word, and each
# sector read is checked by its sum, as a kernel checks it. The sectors
# are the first 16 of the disk, which the program only reads.
#
# `make board-tang-8m` runs it on `asc_reftrace_8m` and on the board. The
# lines are the same with other numbers: the clock of the emulator moves
# 8 us an instruction. The program ends with 0x600d in `r0` when every blit
# and read went well.
#
# The registers of the bridge that it uses (see `../asm/rp_screen.s` and
# `../asm/rp_disk.s`):
#
#     0x80ff000c clock: microseconds since the reset
#     0x80ff0020 disk sector
#     0x80ff0024 disk buffer: the physical address of the buffer
#     0x80ff0028 disk command: 1 = read
#     0x80ff002c disk status: 0x1 = a command is running, 0x2 = the last
#                command has failed, 0x4 = the sums of a sector differ
#     0x80ff0040 screen command: 2 = clear the frame memory
#     0x80ff0050 the physical address of the picture of the next blit
#     0x80ff0054 blit: column in bits 7:0, row in bits 15:8, way in 17:16
#     0x80ff0080 disk sum: the sum of the buffer's words after a read
#     0x80ff1000 the frame memory: 64 rows of 16 bytes
#
# `r3` holds the address of the registers, `r4` the longest time, `r5` the
# shortest, `r6` counts, and `r7` holds the physical address of the
# picture or of the buffer.

.section .data
powers:
    .long 1000000000
    .long 100000000
    .long 10000000
    .long 1000000
    .long 100000
    .long 10000
    .long 1000
    .long 100
    .long 10
    .long 1
text_pair:
    .asciz "time8m: two reads of the clock in a row:"
text_blit_low:
    .asciz "time8m: a blit of 128 x 64 from the RAM of the bridge:"
text_blit_high:
    .asciz "time8m: a blit of 128 x 64 from the SDRAM:"
text_blit_both:
    .asciz "time8m: a blit of 128 x 64 from both:"
text_read_low:
    .asciz "time8m: a sector read into the RAM of the bridge:"
text_read_high:
    .asciz "time8m: a sector read into the SDRAM:"
text_read_both:
    .asciz "time8m: a sector read into both:"
text_longest:
    .asciz " longest "
text_shortest:
    .asciz " us, shortest "
text_us:
    .asciz " us\n"
text_done:
    .asciz "time8m: done\n"
text_failed:
    .asciz "time8m: FAILED\n"

.section .text
main:
    li 0x80030000 sp
    li 0x80ff0000 r3

    # Two reads of the clock in a row
    li 0x10 r6
    li 0x0 r4
    li -1 r5
_pair_next:
    lr 0xc(r3) r2
    lr 0xc(r3) r0
    sub r2 r0
    call keep
    sub 0x1 r6
    jne _pair_next
    li text_pair r2
    call print_times

    # Blits from the RAM of the bridge, from the SDRAM, and from both: the
    # last picture has its size and its first 127 words below 0x2C000.
    li 0x00020000 r7
    li text_blit_low r2
    call time_blit
    li 0x00200000 r7
    li text_blit_high r2
    call time_blit
    li 0x0002be00 r7
    li text_blit_both r2
    call time_blit

    # Reads into the RAM of the bridge, into the SDRAM, and into both: the
    # last buffer has its first half below 0x2C000.
    li 0x00022000 r7
    li text_read_low r2
    call time_read
    li 0x00300000 r7
    li text_read_high r2
    call time_read
    li 0x0002b800 r7
    li text_read_both r2
    call time_read

    li text_done r2
    call print
    cli
    li 0x600d r0
    hlt

fail:
    cli
    li text_failed r2
    call print
    hlt

# Writes a picture of 128 by 64 at the physical address in `r7`, blits it 16
# times at the top left corner with the way "copy", checks the frame memory,
# and prints the line at `r2` with the times.
time_blit:
    push lr
    push r2
    call make_picture
    li 0x2 r0
    sr r0 0x40(r3)
    sr r7 0x50(r3)
    li 0x10 r6
    li 0x0 r4
    li -1 r5
_time_blit_next:
    li 0x30000 r1
    lr 0xc(r3) r2
    sr r1 0x54(r3)
    lr 0xc(r3) r0
    sub r2 r0
    call keep
    sub 0x1 r6
    jne _time_blit_next
    call check_frame
    pop r2
    call print_times
    pop lr
    ret

# Writes the picture at the physical address in `r7`: its size, 128 by 64,
# then its 256 words, each its number times 0x10001 plus the address, so
# that each place has a picture of its own.
make_picture:
    li 0x80000000 r1
    add r7 r1
    li 0x00400080 r0
    sr r0 0(r1)
    li 0x0 r2
_make_picture_next:
    add 0x4 r1
    mov r2 r0
    shl 0x10 r0
    add r2 r0
    add r7 r0
    sr r0 0(r1)
    add 0x1 r2
    cmp 0x100 r2
    jne _make_picture_next
    ret

# Fails unless the frame memory holds the 256 words of the picture at the
# physical address in `r7`, as a blit with the way "copy" at the top left
# corner leaves them.
check_frame:
    push r5
    li 0x80000004 r1
    add r7 r1
    li 0x80ff1000 r2
_check_frame_next:
    lr 0(r1) r0
    lr 0(r2) r5
    cmp r0 r5
    jne fail
    add 0x4 r1
    add 0x4 r2
    li 0x80ff1400 r0
    cmp r0 r2
    jne _check_frame_next
    pop r5
    ret

# Reads the sectors 0 to 15 into the buffer at the physical address in `r7`,
# times each read, checks its sum, and prints the line at `r2` with the
# times.
time_read:
    push lr
    push r2
    li 0x0 r6
    li 0x0 r4
    li -1 r5
_time_read_next:
    lr 0xc(r3) r2
    sr r6 0x20(r3)
    sr r7 0x24(r3)
    li 0x1 r0
    sr r0 0x28(r3)
    li 0x100000 r1
_time_read_wait:
    lr 0x2c(r3) r0
    test 0x1 r0
    je _time_read_end
    sub 0x1 r1
    jne _time_read_wait
    jmp fail
_time_read_end:
    lr 0xc(r3) r1
    cmp 0x0 r0
    jne fail
    mov r1 r0
    sub r2 r0
    call keep
    call check_sum
    add 0x1 r6
    cmp 0x10 r6
    jne _time_read_next
    pop r2
    call print_times
    pop lr
    ret

# Sums the 1024 words of the buffer at the physical address in `r7`, writes
# the sum to the disk's sum register, and fails if the status then says
# that the sums differ.
check_sum:
    push r5
    li 0x80000000 r1
    add r7 r1
    mov r1 r2
    add 0x1000 r2
    li 0x0 r0
_check_sum_next:
    lr 0(r1) r5
    add r5 r0
    add 0x4 r1
    cmp r2 r1
    jne _check_sum_next
    sr r0 0x80(r3)
    lr 0x2c(r3) r0
    test 0x4 r0
    jne fail
    pop r5
    ret

# Keeps the time in `r0` in `r4` if it is the longest so far, and in `r5` if
# it is the shortest.
keep:
    cmp r4 r0
    jbe _keep_shortest
    mov r0 r4
_keep_shortest:
    cmp r5 r0
    jae _keep_end
    mov r0 r5
_keep_end:
    ret

# Prints the line at `r2`, then the longest time in `r4` and the shortest in
# `r5`.
print_times:
    push lr
    call print
    li text_longest r2
    call print
    mov r4 r0
    call print_decimal
    li text_shortest r2
    call print
    mov r5 r0
    call print_decimal
    li text_us r2
    call print
    pop lr
    ret

# Prints the number in `r0` in decimal, without leading zeros. The CPU has
# no division, so each digit is the number of times that its power of ten
# can be taken away.
print_decimal:
    push lr
    push r4
    push r5
    push r6
    mov r0 r5
    li powers r4
    li 0x0 r6
_print_decimal_next:
    lr 0(r4) r1
    li 0x0 r0
_print_decimal_count:
    cmp r1 r5
    jb _print_decimal_digit
    sub r1 r5
    add 0x1 r0
    jmp _print_decimal_count
_print_decimal_digit:
    # A zero is printed after the first digit, and as the last digit
    cmp 0x0 r0
    jne _print_decimal_out
    cmp 0x0 r6
    jne _print_decimal_out
    cmp 0x1 r1
    jne _print_decimal_skip
_print_decimal_out:
    li 0x1 r6
    add 0x30 r0
    call print_byte
_print_decimal_skip:
    lr 0(r4) r1
    add 0x4 r4
    cmp 0x1 r1
    jne _print_decimal_next
    pop r6
    pop r5
    pop r4
    pop lr
    ret

# Prints the string at the address in `r2`. A zero byte ends the string.
print:
    push lr
_print_next:
    lrbu 0(r2) r0
    cmp 0x0 r0
    je _print_end
    call print_byte
    add 0x1 r2
    jmp _print_next
_print_end:
    pop lr
    ret

# Prints the byte in `r0`: waits until the console is ready, then writes the
# byte to the data register.
print_byte:
    lr 0x10(r3) r1
    test 0x2 r1
    je print_byte
    sr r0 0x14(r3)
    ret

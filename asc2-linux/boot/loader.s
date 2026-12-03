# The loader: reads a kernel from the disk into RAM and starts it.
#
# The boot ROM holds 256 KB, and a kernel of Linux does not fit there. So the
# boot ROM holds this program, and the kernel lies on the disk, which
# `mkdisk.sh` makes:
#
#     sector 0    0x000 zeros, 1 KB of them
#                 0x400 the header, four words with the low byte first:
#                           the magic number 0x4b4d4c41, the bytes "ALMK"
#                           the load address, where the first byte of the
#                           kernel goes
#                           the size of the kernel in bytes
#                           the entry, the address of its first instruction
#                 0x410 the command line of the kernel, a string that a
#                       zero byte ends, of at most 2031 bytes
#     sector 1... the kernel, as many sectors as its size takes
#     after it    nothing of the loader's: sectors for a file system
#
# A sector is 4096 bytes, a page. The disk is a device of the RP2040 with its
# registers in memory, from 0x80ff0000 (`asc2-tests/asm/rp_disk.s` shows them
# all). The CPU names a sector and a buffer in RAM, and the RP2040 copies the
# sector there by itself, so the loader moves no byte of the kernel: it gives
# one command for a sector and waits. Only a sector whose place lies past
# the first 192 KB of RAM, which the RP2040 reaches on every machine, goes
# through a page that the CPU copies. The loader then reads each sector at
# its place over the bus to check it by its sum, which covers the copy too,
# and reads it again, and copies it again, while the sums differ.
#
# Paging is off, so an address below 0x80000000 is a physical address, and
# the loader and the kernel name RAM by them. The sector 0 goes to the page
# 0, as it is:
#
#     0x00000000 the vector table, 1 KB, which the kernel fills
#     0x00000400 the header
#     0x00000410 the command line
#     0x00000c00 the stack of the loader, up to the end of the page
#     0x00001000 the kernel, at its load address, here or above
#
# The loader has no data section, which the RP2040 would copy into the page
# at 0x1000: its messages are in the boot ROM, after its code.
#
# The kernel starts at its entry with
#
#     r0 the amount of RAM in bytes
#     r1 the physical address of the command line, 0x410
#
# in kernel mode, with interrupts off, paging off, and `cr0` as a reset has
# left it. No device requests an interrupt. The stack pointer is the
# loader's, and the kernel sets its own. Its variables without a starting
# value are not in the file of the kernel and are not set to zero: the
# kernel does that. The header and the command line stay in the page 0 for
# as long as the kernel leaves them there.
#
# When there is nothing to start, the loader prints why and parks the CPU
# with a number in `r0`: 1 if the sector 0 cannot be read, 2 if it holds no
# header of a kernel, 3 if a sector of the kernel cannot be read or does not
# fit in RAM.
#
# `r3` holds the address of the device registers, `r4` the number of the next
# sector, `r5` the address where it goes, `r6` the address after the last
# byte of the kernel (and then the tries of a sector), and `r7` the entry.

.section .text
main:
    li 0x1000 sp
    li 0x80ff0000 r3

    # The sector 0 fills the whole page 0, the place of the stack too. The
    # loader has pushed nothing yet, and `call` leaves its return address in
    # `lr`.
    li 0x0 r0
    li 0x0 r1
    call read_sector
    cmp 0x0 r0
    jne no_disk

    li 0x400 r1
    lr 0(r1) r0
    li 0x4b4d4c41 r2
    cmp r2 r0
    jne no_kernel
    lr 4(r1) r5
    lr 8(r1) r6
    lr 12(r1) r7

    # A kernel below 0x1000 would be read over the header and the stack.
    # The addresses are compared as numbers without a sign.
    li 0x1000 r0
    cmp r0 r5
    jb no_kernel

    # The entry is an instruction of the kernel: at the load address or
    # above it, and below the end. A size of zero leaves no such address.
    add r5 r6
    cmp r5 r7
    jb no_kernel
    cmp r6 r7
    jae no_kernel

    # The kernel must end, with the whole of its last sector, inside the
    # RAM of this machine, whose amount is in a register of the RP2040.
    # `r4` gets the number of its sectors, and `r0` the end of the last one.
    mov r6 r4
    sub r5 r4
    add 0xfff r4
    shr 0xc r4
    mov r4 r0
    shl 0xc r0
    add r5 r0
    lr 0x8(r3) r1
    cmp r1 r0
    ja no_load

    # The kernel, a sector at a time, from the last one down to the first.
    # A sector whose place ends past the RAM that the RP2040 reaches goes
    # through the page at 0x1000 (see `read_sector`). That page is the place
    # of the first sector of a kernel at 0x1000, which is read last,
    # straight to it. A sector that the RP2040 refuses is not on the disk,
    # and the loader ends.
    sub 0x1000 r0
    mov r0 r5
_load_next:
    mov r4 r0
    mov r5 r1
    call read_sector
    cmp 0x0 r0
    jne no_load
    sub 0x1000 r5
    sub 0x1 r4
    cmp 0x0 r4
    jne _load_next

    li text_start r2
    call print

    # The amount of RAM is in a register of the RP2040.
    lr 0x8(r3) r0
    li 0x410 r1
    jmp r7

no_disk:
    li 0x1 r7
    li text_no_disk r2
    jmp stop

no_kernel:
    li 0x2 r7
    li text_no_kernel r2
    jmp stop

no_load:
    li 0x3 r7
    li text_no_load r2

# Prints the message at the address in `r2` and parks the CPU with the
# number of `r7` in `r0`. Interrupts are off, so nothing wakes the CPU.
stop:
    call print
    mov r7 r0
_stop_here:
    hlt
    jmp _stop_here

# Reads the sector with the number in `r0` into the 4096 bytes of RAM at the
# physical address in `r1`, and checks it by its sum, the sum of its 1024
# words modulo 2^32.
#
# The RP2040 refuses a sector that the disk does not have and a buffer that
# does not lie in the RAM that it reaches, and the bridge counts each
# refusal as an error. It reaches the first 192 KB of RAM, 0x30000 bytes,
# on every machine: all of its own RAM, and the bottom of the 8 MB of the
# Tang Nano 20K, whose SDRAM in the FPGA holds the rest. A place that ends
# past them gets the sector through the page at 0x1000, and the CPU copies
# it there.
#
# The RP2040 has summed the sector as it put it in its buffer, and it
# compares that sum with the one that the loader makes of the words it
# reads at the place over the bus (`asc2-tests/asm/rp_disk_sum.s`). The sum
# is made after the copy, so a word that the copy reads wrong makes the sums
# differ too. A sector whose sums differ is read and copied again, three
# times in all; the RP2040 keeps its number and buffer. Returns 0 in `r0`,
# 2 if the RP2040 has refused the command, or 4 if the sums have differed
# every time. Uses `r2`, `r6`, and `fp`, and no stack: the sector 0 is read
# over the place of the stack.
#
#     0x80ff0018 interrupt status: writing 0x2 clears the mark that a disk
#                command has ended
#     0x80ff0020 disk sector
#     0x80ff0024 disk buffer
#     0x80ff0028 disk command: 1 = read the sector into the buffer
#     0x80ff002c disk status: 0x1 = a command is running,
#                             0x2 = the last command has failed,
#                             0x4 = the sums have differed
#     0x80ff0080 disk sum: the sum of the sector that the CPU has read
read_sector:
    sr r0 0x20(r3)
    mov r1 r0
    li 0x2f000 r2
    cmp r2 r1
    jbe _read_sector_buffer
    li 0x1000 r0
_read_sector_buffer:
    sr r0 0x24(r3)
    li 0x3 r6
_read_sector_try:
    li 0x1 r0
    sr r0 0x28(r3)
_read_sector_wait:
    lr 0x2c(r3) r0
    test 0x1 r0
    jne _read_sector_wait

    # The end of a command stays in the interrupt status until it is
    # cleared, and the kernel must find no request there that it has not
    # made.
    li 0x2 r2
    sr r2 0x18(r3)
    test 0x2 r0
    jne _read_sector_end

    # The copy from the page at 0x1000 to the place, a word at a time.
    li 0x2f000 r2
    cmp r2 r1
    jbe _read_sector_placed
    li 0x1000 r2
_read_sector_copy:
    lr 0(r2) r0
    sr r0 0(r1)
    add 0x4 r2
    add 0x4 r1
    cmp 0x2000 r2
    jb _read_sector_copy
    sub 0x1000 r1

    # The sum, eight words at a time from the end of the place down.
_read_sector_placed:
    mov r1 r2
    add 0x1000 r2
    li 0x0 fp
_read_sector_sum:
    sub 0x20 r2
    lr 0(r2) r0
    add r0 fp
    lr 4(r2) r0
    add r0 fp
    lr 8(r2) r0
    add r0 fp
    lr 12(r2) r0
    add r0 fp
    lr 16(r2) r0
    add r0 fp
    lr 20(r2) r0
    add r0 fp
    lr 24(r2) r0
    add r0 fp
    lr 28(r2) r0
    add r0 fp
    cmp r1 r2
    jne _read_sector_sum
    sr fp 0x80(r3)
    lr 0x2c(r3) r0
    test 0x4 r0
    je _read_sector_end
    sub 0x1 r6
    jne _read_sector_try
_read_sector_end:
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

text_start:
    .asciz "loader: starting the kernel\n"
text_no_disk:
    .asciz "loader: the disk cannot be read\n"
text_no_kernel:
    .asciz "loader: no kernel on the disk\n"
text_no_load:
    .asciz "loader: the kernel cannot be read into RAM\n"

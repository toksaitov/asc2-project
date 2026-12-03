# The first program that Linux runs in the test of its drivers. It reads a
# line that is typed at the console, counts the ticks of a sleep of one
# second, writes a sector to the disk and reads it back, and swaps a word
# of the boot ROM, which must end in SIGSEGV.
#
# The file is a whole program in the flat format (bFLT, version 4), made by
# hand as `test/init/init.s` is, which describes the header. The assembler
# writes it as the text of a firmware image; the build takes the image's
# header off.
#
# The kernel loads the file anywhere in RAM, and the program names no address
# of its own: a `call` over a text leaves the address of the text in `lr`.
#
# A system call is `int 0x80` with the number in `r7`, the arguments in `r0`
# to `r5`, and the result in `r0`; the other registers come back as they
# were. `r5` holds the number of the step that the program is at, which it
# prints when a step has failed, and `r6` what a step keeps for later.
#
# The kernel has opened `/dev/console` as the files 0, 1 and 2 before the
# program starts.

.section .text

# The header: 64 bytes. Its numbers have the high byte first.
    .ascii "bFLT"
    # The version of the format: 4
    .byte 0x0 3
    .byte 0x4
    # The place of the first instruction in the file: after the header
    .byte 0x0 3
    .byte 0x40
    # The start of the data, its end, and the end of the variables without
    # a value: the end of the file, which has none of the three. The file
    # is 2048 bytes long.
    .byte 0x0 2
    .byte 0x8
    .byte 0x0
    .byte 0x0 2
    .byte 0x8
    .byte 0x0
    .byte 0x0 2
    .byte 0x8
    .byte 0x0
    # The size of the stack: 16 KB, for two sectors of the disk
    .byte 0x0 2
    .byte 0x40
    .byte 0x0
    # The place of the relocations, also the end of the file, and their
    # number: none
    .byte 0x0 2
    .byte 0x8
    .byte 0x0
    .long 0x0
    # The flags: 1, the kernel reads the whole file into RAM
    .byte 0x0 3
    .byte 0x1
    # The date of the build and five words that the format keeps free
    .long 0x0 6

_start:
    # Step 1, the console: a line that is typed comes back from `read`.
    li 1 r5
    call print
    .asciz "drivers: type a line\ndrivers> "
    .align 4

    # count = read(0, line, 64), with the line on the stack
    sub 64 sp
    li 0 r0
    mov sp r1
    li 64 r2
    li 63 r7
    int 0x80
    cmp 0 r0
    jle fail
    mov r0 r6

    call print
    .asciz "drivers: read "
    .align 4

    # write(1, line, count)
    li 1 r0
    mov sp r1
    mov r6 r2
    li 64 r7
    int 0x80
    add 64 sp

    # Step 2, the timer: a sleep of one second takes HZ ticks.
    li 2 r5

    # before = times(NULL), in ticks
    li 0 r0
    li 153 r7
    int 0x80
    mov r0 r6

    # clock_nanosleep(CLOCK_MONOTONIC, 0, &second, NULL); the seconds and
    # the nanoseconds are 64 bits each
    call _sleep
    .long 0x1
    .long 0x0
    .long 0x0
    .long 0x0
_sleep:
    li 1 r0
    li 0 r1
    mov lr r2
    li 0 r3
    li 407 r7
    int 0x80
    cmp 0 r0
    jne fail

    # ticks = times(NULL) - before
    li 0 r0
    li 153 r7
    int 0x80
    sub r6 r0
    mov r0 r6

    call print
    .asciz "drivers: a sleep of one second took "
    .align 4
    mov r6 r0
    call print_number
    call print
    .asciz " ticks\n"
    .align 4

    # Step 3: mount("devtmpfs", "/dev", "devtmpfs", 0, NULL), where the
    # kernel keeps a file for every device that it has, the disk among them
    li 3 r5
    call _mount_type
    .asciz "devtmpfs"
    .align 4
_mount_type:
    mov lr r0
    mov lr r2
    call _mount_dir
    .asciz "/dev"
    .align 4
_mount_dir:
    mov lr r1
    li 0 r3
    li 0 r4
    li 40 r7
    int 0x80
    cmp 0 r0
    jne fail

    # Step 4: disk = openat(AT_FDCWD, "/dev/almda", O_RDWR)
    li 4 r5
    call _open_disk
    .asciz "/dev/almda"
    .align 4
_open_disk:
    li -100 r0
    mov lr r1
    li 2 r2
    li 0 r3
    li 56 r7
    int 0x80
    cmp 0 r0
    jl fail
    mov r0 r6

    # On the stack from here: at `sp` the 8 bytes of the position that
    # `seek_last` asks for, at `sp` + 8 the sector to write, and at
    # `sp` + 4104 the sector that is read back.
    sub 8200 sp

    # The word number n of the sector to write is 0xa5c20000 + n.
    mov sp r1
    add 8 r1
    li 0 r2
_fill:
    li 0xa5c20000 r3
    add r2 r3
    sr r3 0(r1)
    add 4 r1
    add 1 r2
    cmp 1024 r2
    jne _fill

    # Step 5: to the last sector of the disk
    li 5 r5
    call seek_last
    cmp 0 r0
    jne fail

    # Step 6: write(disk, sector, 4096)
    li 6 r5
    mov r6 r0
    mov sp r1
    add 8 r1
    li 4096 r2
    li 64 r7
    int 0x80
    cmp 4096 r0
    jne fail

    # Step 7: fsync(disk), which sends the sector to the disk
    li 7 r5
    mov r6 r0
    li 82 r7
    int 0x80
    cmp 0 r0
    jne fail

    # Step 8: ioctl(disk, BLKFLSBUF, 0). The kernel forgets what it holds
    # of the disk, so the read below has to ask the disk.
    li 8 r5
    mov r6 r0
    li 0x1261 r1
    li 0 r2
    li 29 r7
    int 0x80
    cmp 0 r0
    jne fail

    # Step 9: to the last sector again
    li 9 r5
    call seek_last
    cmp 0 r0
    jne fail

    # Step 10: read(disk, sector, 4096)
    li 10 r5
    mov r6 r0
    mov sp r1
    add 4104 r1
    li 4096 r2
    li 63 r7
    int 0x80
    cmp 4096 r0
    jne fail

    # Step 11: every word that was read is the word that was written.
    li 11 r5
    mov sp r1
    add 8 r1
    li 0 r2
_compare:
    lr 0(r1) r3
    lr 4096(r1) r4
    cmp r3 r4
    jne fail
    add 4 r1
    add 1 r2
    cmp 1024 r2
    jne _compare
    add 8200 sp

    call print
    .asciz "drivers: the disk gave back the sector that was written\n"
    .align 4

    # Step 12: atomic_cmpxchg_32 on the first word of the boot ROM, at
    # 0x800000, which is outside RAM. Without the MMU the kernel makes the
    # swap with its own loads and stores, so it must refuse the word and send
    # SIGSEGV, as for any word that the program may not write. The handler
    # is the text after the `call`: it prints a line and goes on to `done`.
    li 12 r5
    call _segv_action
    call print
    .asciz "drivers: a swap on the boot ROM gave SIGSEGV\n"
    .align 4
    jmp done
_segv_action:
    # rt_sigaction(SIGSEGV, &action, NULL, 8), with the action on the
    # stack: the handler, the flags (none), and a mask of 64 signals (none)
    sub 16 sp
    mov lr r0
    sr r0 0(sp)
    li 0 r0
    sr r0 4(sp)
    sr r0 8(sp)
    sr r0 12(sp)
    li 11 r0
    mov sp r1
    li 0 r2
    li 8 r3
    li 134 r7
    int 0x80
    add 16 sp
    cmp 0 r0
    jne fail

    # atomic_cmpxchg_32(0x800000, 0, 0): a call that returns has failed.
    li 0x800000 r0
    li 0 r1
    li 0 r2
    li 246 r7
    int 0x80
    jmp fail

done:
    call print
    .asciz "drivers: done\n"
    .align 4
    jmp halt

fail:
    call print
    .asciz "drivers: FAILED at the step "
    .align 4
    mov r5 r0
    call print_number
    call print
    .asciz "\n"
    .align 4

halt:
    # reboot(LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_HALT)
    li 0xfee1dead r0
    li 0x28121969 r1
    li 0xcdef0123 r2
    li 142 r7
    int 0x80
_stop:
    jmp _stop

# Prints the text that follows the `call`, up to its zero byte, and goes on
# at the first instruction after it: instructions lie at multiples of 4.
print:
    mov lr r1
    li 0 r2
_print_next:
    mov r1 r3
    add r2 r3
    lrbu 0(r3) r3
    cmp 0 r3
    je _print_write
    add 1 r2
    jmp _print_next
_print_write:
    # write(1, text, length)
    li 1 r0
    li 64 r7
    int 0x80
    add r2 r1
    add 4 r1
    and -4 r1
    jmp r1

# Prints the number in `r0` in decimal. The CPU does not divide: a digit is
# what is left when 10 has been taken away as often as it goes, and the
# digits come out from the last one to the first, so they are written into
# 12 bytes of the stack from their end.
print_number:
    sub 12 sp
    mov sp r1
    add 12 r1
    li 0 r2
_print_digit:
    li 0 r3
_print_divide:
    cmp 10 r0
    jb _print_divided
    sub 10 r0
    add 1 r3
    jmp _print_divide
_print_divided:
    add 0x30 r0
    sub 1 r1
    srb r0 0(r1)
    add 1 r2
    mov r3 r0
    cmp 0 r0
    jne _print_digit

    # write(1, digits, count)
    li 1 r0
    li 64 r7
    int 0x80
    add 12 sp
    ret

# Moves the disk in `r6` to its last sector, with the 8 bytes at `sp` for
# the position that the kernel reports: llseek(disk, -1, -4096, &position,
# SEEK_END), where the two numbers are the halves of -4096 in 64 bits.
seek_last:
    mov r6 r0
    li -1 r1
    li -4096 r2
    mov sp r3
    li 2 r4
    li 62 r7
    int 0x80
    ret

# The length that the header gives
    .align 2048

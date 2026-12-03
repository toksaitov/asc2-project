# The first program that Linux runs in the test of its boot: it prints a line
# and halts the machine.
#
# The file is a whole program in the flat format (bFLT, version 4), made by
# hand, so that the boot of the kernel can be tested with no C library and no
# tool that makes flat files. The assembler writes it as the text of a
# firmware image; the build takes the image's header off.
#
# The kernel loads the file anywhere in RAM, and the program names no address
# of its own: a `call` over a string leaves the address of the string in
# `lr`.
#
# The program has no console: the kernel of this test has only the console of
# its first messages. So the line goes to `/dev/kmsg`, and the kernel prints
# it as it prints its own.
#
# A system call is `int 0x80` with the number in `r7`, the arguments in `r0`
# to `r5`, and the result in `r0`.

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
    # is 256 bytes long.
    .byte 0x0 2
    .byte 0x1
    .byte 0x0
    .byte 0x0 2
    .byte 0x1
    .byte 0x0
    .byte 0x0 2
    .byte 0x1
    .byte 0x0
    # The size of the stack: 4096 bytes
    .byte 0x0 2
    .byte 0x10
    .byte 0x0
    # The place of the relocations, also the end of the file, and their
    # number: none
    .byte 0x0 2
    .byte 0x1
    .byte 0x0
    .long 0x0
    # The flags: 1, the kernel reads the whole file into RAM
    .byte 0x0 3
    .byte 0x1
    # The date of the build and five words that the format keeps free
    .long 0x0 6

_start:
    # file = openat(AT_FDCWD, "/dev/kmsg", O_WRONLY)
    call _open
    .asciz "/dev/kmsg"
    .align 4
_open:
    li -100 r0
    mov lr r1
    li 0x1 r2
    li 0x0 r3
    li 56 r7
    int 0x80
    mov r0 r4

    # write(file, line, 27)
    call _write
    .ascii "init: hello from user mode\n"
    .align 4
_write:
    mov r4 r0
    mov lr r1
    li 27 r2
    li 64 r7
    int 0x80

    # reboot(LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_HALT)
    li 0xfee1dead r0
    li 0x28121969 r1
    li 0xcdef0123 r2
    li 142 r7
    int 0x80
_stop:
    jmp _stop

# The length that the header gives
    .align 256

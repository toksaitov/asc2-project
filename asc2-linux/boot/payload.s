# The payload of `make check`: a program in the place of the kernel.
#
# The loader of `loader.s` reads this program from the disk and starts it as
# it starts a kernel. The program prints what it was given: "ram " and the
# amount of RAM in `r0` as eight hex digits, then "cmdline " and the command
# line at the address in `r1`. The check compares the two lines with
# `payload.expect`.
#
# The program also checks how it was loaded:
#
# * Its first two instructions park the CPU with a failure. The header of
#   the disk names `start`, 8 bytes on, as the entry, so a loader that jumps
#   to the load address ends there.
# * It is two sectors and four bytes long, and its last word, `mark`, is
#   alone in the third sector. The word must be in RAM, 0x2000 bytes after
#   the first one.
# * The amount of RAM in `r0` must be the one in the register of the RP2040.
# * The disk must be at rest, with no request for an interrupt left from the
#   commands of the loader.
# * The header of the disk must be in the page 0, at 0x400, with the address
#   of the first word of the program as the load address, and `r1` must
#   hold 0x410, the address after the header.
#
# The assembler has placed the program in the boot ROM, at 0x80800000, and
# the loader has put it elsewhere. A jump and a call hold a distance, so
# they work at any address, and an address of a label does not. The program
# finds how far it was moved, the address of an instruction as `ip` reads it
# less the address that the assembler gave its label, keeps the distance in
# `r6`, and adds it to every address of a label that it takes.
#
# `r4` holds the amount of RAM and `r5` the address of the command line.
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.

.section .text
    li 0x1 r0
    hlt

start:
    mov r0 r4
    mov r1 r5
    li 0x1000 sp
    li 0x80ff0000 r3

_start_here:
    mov ip r6
    li _start_here r0
    sub r0 r6

    # The last word of the program, in its third sector.
    li 0x2 r7
    li mark r1
    add r6 r1
    lr 0(r1) r0
    li 0x21646e65 r2
    cmp r2 r0
    jne fail

    # The word is 0x2000 bytes after the first word of the program, and
    # `start` is 8 bytes after it.
    li 0x3 r7
    li start r0
    add r6 r0
    add 0x1ff8 r0
    cmp r0 r1
    jne fail

    li 0x4 r7
    lr 0x8(r3) r0
    cmp r0 r4
    jne fail

    # The interrupt status and the status of the disk.
    li 0x5 r7
    lr 0x18(r3) r0
    cmp 0x0 r0
    jne fail
    lr 0x2c(r3) r0
    cmp 0x0 r0
    jne fail

    # The header, and the load address in it: `start` less 8 bytes.
    li 0x6 r7
    li 0x400 r1
    lr 0(r1) r0
    li 0x4b4d4c41 r2
    cmp r2 r0
    jne fail
    lr 4(r1) r0
    li start r2
    add r6 r2
    sub 0x8 r2
    cmp r2 r0
    jne fail

    li 0x7 r7
    cmp 0x410 r5
    jne fail

    li text_ram r2
    add r6 r2
    call print
    mov r4 r0
    call print_word

    li text_cmdline r2
    add r6 r2
    call print
    mov r5 r2
    call print
    li 0xa r0
    call print_byte

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

# Prints the word in `r0` as eight hex digits and ends the line. `r5` holds
# the digits that are still to print, the next one in its upper four bits,
# and `r4` counts them.
print_word:
    push lr
    push r4
    push r5
    mov r0 r5
    li 0x8 r4
_print_word_next:
    mov r5 r0
    shr 0x1c r0
    li digits r1
    add r6 r1
    add r0 r1
    lrbu 0(r1) r0
    call print_byte
    shl 0x4 r5
    sub 0x1 r4
    cmp 0x0 r4
    jne _print_word_next
    li 0xa r0
    call print_byte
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

digits:
    .ascii "0123456789abcdef"
text_ram:
    .asciz "ram "
text_cmdline:
    .asciz "cmdline "

# Zeros up to the end of the first sector, and a second sector of them.
    .align 0x1000
    .long 0x0 1024
mark:
    .long 0x21646e65

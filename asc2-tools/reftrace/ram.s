# The amount of RAM: the program of `make check` in this directory.
#
# The RP2040 keeps RAM in its own memory, and one of its registers holds the
# amount in bytes. The kernel reaches the register at 0x80ff0008. The program
# prints "ram ", the amount as eight hex digits, and a new line:
# "ram 00030000" on a machine with 192 KB and "ram 00800000" on one with
# 8 MB. Then it checks that the last word of this RAM keeps what is written
# to it. A machine with less RAM than the register says refuses the access
# with a bus error, and the program has no handler for one, so it does not
# reach its end.
#
# `r6` holds the amount, and `r4` the address of the last word. `r7` holds
# the number of the current check. On a failure the program parks the CPU
# with that number in `r0`; at the end it parks with 0x600d in `r0`.

.section .data
digits:
    .ascii "0123456789abcdef"
line_ram:
    .asciz "ram "

.section .text
main:
    li 0x80020000 sp

    li 0x80ff0000 r3
    lr 0x8(r3) r6

    li line_ram r2
    call print
    mov r6 r0
    call print_word

    # The amount is a number of whole pages of 4 KB, and not zero.
    li 0x1 r7
    cmp 0x0 r6
    je fail
    mov r6 r0
    and 0xfff r0
    cmp 0x0 r0
    jne fail

    # The last word of RAM, through the window of the kernel at 0x80000000.
    li 0x2 r7
    li 0x80000000 r4
    add r6 r4
    sub 0x4 r4
    li 0x5aa5c33c r0
    sr r0 0(r4)
    lr 0(r4) r1
    cmp r0 r1
    jne fail

    # The same word with every bit turned over: it did not hold the first
    # value by chance.
    li 0x3 r7
    not r0
    sr r0 0(r4)
    lr 0(r4) r1
    cmp r0 r1
    jne fail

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
    li 0x80ff0000 r3
_print_byte_wait:
    lr 0x10(r3) r1
    test 0x2 r1
    je _print_byte_wait
    sr r0 0x14(r3)
    ret

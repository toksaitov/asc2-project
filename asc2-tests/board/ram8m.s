# A test of all of RAM from the chip's side, for the 8 MB build of the Tang
# Nano 20K, where RAM from 0x30000 up is the SDRAM of the FPGA and the RAM
# below stays in the RP2040.
#
# The program prints the amount of RAM from the register of the RP2040, then
# writes every word from 0x2000 to the end with a value made of its address
# and a key, and reads every word back. It does this with two keys, the
# second the first with every bit turned over, so each bit of each word is
# seen at 0 and at 1, and a word that another address also reaches holds the
# wrong value. Then it writes 64 KB at 0x400000 a byte at a time and 64 KB
# at 0x410000 a half-word at a time and reads them back as words, which
# checks the byte masks of the writes. It prints a line after each pass and
# the address, the value read and the value expected of each of the first
# eight wrong words. The page 0 and the page at 0x1000, which holds the data
# of this program and its stack, are not tested.
#
# It ends with 0x600d in `r0` when every word was right, and with the number
# of wrong words otherwise.
#
# `r7` counts the wrong words, `r6` holds the amount of RAM, `r5` the key,
# `r4` the address, and `r3` the address of the registers of the RP2040.

.section .data
digits:
    .ascii "0123456789abcdef"
text_size:
    .asciz "ram8m: amount of RAM "
text_filled:
    .asciz "ram8m: written with the key "
text_checked:
    .asciz "ram8m: read back, wrong words so far "
text_bytes:
    .asciz "ram8m: bytes and half-words read back, wrong words so far "
text_wrong:
    .asciz "ram8m: wrong word at "
text_read:
    .asciz "ram8m:   read "
text_expected:
    .asciz "ram8m:   expected "
text_ok:
    .asciz "ram8m: all words right\n"
text_bad:
    .asciz "ram8m: FAILED\n"

.section .text
main:
    li 0x80002000 sp
    li 0x0 r7

    li 0x80ff0000 r3
    lr 0x8(r3) r6
    li text_size r2
    call print
    mov r6 r0
    call print_word

    li 0x5aa5c33c r5
    call fill
    call check
    li 0xa55a3cc3 r5
    call fill
    call check

    # The bytes need RAM up to 0x420000
    li 0x420000 r0
    cmp r0 r6
    jb _main_end
    call bytes
    li text_bytes r2
    call print
    mov r7 r0
    call print_word
_main_end:
    cmp 0x0 r7
    jne _main_bad
    li text_ok r2
    call print
    li 0x600d r0
    hlt
_main_bad:
    li text_bad r2
    call print
    mov r7 r0
    hlt

# Writes the address of each word xor the key `r5` into it, from 0x2000 to
# the end of RAM
fill:
    push lr
    li 0x80002000 r4
    li 0x80000000 r1
    add r6 r1
_fill_next:
    mov r4 r0
    xor r5 r0
    sr r0 0(r4)
    add 0x4 r4
    cmp r1 r4
    jb _fill_next
    li text_filled r2
    call print
    mov r5 r0
    call print_word
    pop lr
    ret

# Reads each word that `fill` wrote and counts the wrong ones in `r7`
check:
    push lr
    li 0x80002000 r4
_check_next:
    lr 0(r4) r0
    mov r4 r2
    xor r5 r2
    cmp r2 r0
    je _check_right
    call wrong
_check_right:
    add 0x4 r4
    li 0x80000000 r1
    add r6 r1
    cmp r1 r4
    jb _check_next
    li text_checked r2
    call print
    mov r7 r0
    call print_word
    pop lr
    ret

# Counts a wrong word at `r4`, read as `r0` where `r2` was expected, and
# prints the first eight
wrong:
    push lr
    add 0x1 r7
    cmp 0x8 r7
    ja _wrong_end
    push r0
    push r2
    li text_wrong r2
    call print
    mov r4 r0
    call print_word
    li text_read r2
    call print
    pop r2
    pop r0
    push r2
    call print_word
    li text_expected r2
    call print
    pop r0
    call print_word
_wrong_end:
    pop lr
    ret

# Writes the 64 KB at 0x400000 a byte at a time, the byte of each address
# its low byte xor 0x3c, and the 64 KB at 0x410000 a half-word at a time,
# each its address' low half xor 0xc35a, and reads both back as words
bytes:
    push lr
    li 0x80400000 r4
_bytes_write:
    mov r4 r0
    xor 0x3c r0
    srb r0 0(r4)
    add 0x1 r4
    li 0x80410000 r1
    cmp r1 r4
    jb _bytes_write
    li 0xc35a r5
_halves_write:
    mov r4 r0
    xor r5 r0
    srh r0 0(r4)
    add 0x2 r4
    li 0x80420000 r1
    cmp r1 r4
    jb _halves_write

    li 0x80400000 r4
_bytes_check:
    # The word that the four bytes make: byte i is the low byte of the
    # address plus i, xor 0x3c, from the highest byte down
    li 0x0 r2
    li 0x3 r5
_bytes_word:
    shl 0x8 r2
    mov r4 r0
    and 0xff r0
    add r5 r0
    xor 0x3c r0
    or r0 r2
    sub 0x1 r5
    cmp -1 r5
    jne _bytes_word
    lr 0(r4) r0
    cmp r2 r0
    je _bytes_right
    call wrong
_bytes_right:
    add 0x4 r4
    li 0x80410000 r1
    cmp r1 r4
    jb _bytes_check

_halves_check:
    li 0xc35a r5
    li 0xffff r1
    mov r4 r2
    add 0x2 r2
    xor r5 r2
    and r1 r2
    shl 0x10 r2
    mov r4 r0
    xor r5 r0
    and r1 r0
    or r0 r2
    lr 0(r4) r0
    cmp r2 r0
    je _halves_right
    call wrong
_halves_right:
    add 0x4 r4
    li 0x80420000 r1
    cmp r1 r4
    jb _halves_check
    pop lr
    ret

# Prints the word in `r0` as eight hex digits and ends the line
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

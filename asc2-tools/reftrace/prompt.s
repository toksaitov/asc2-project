# Typing at the prompt: the program of `make check` for the option `-p`.
#
# A shell prints a prompt, reads a line, and runs it. The runner has the
# whole session in a file, and without `-p` it gives the console all of it
# at once: the lines that a person would type later are there before their
# prompt. With `-p` and the text of the prompt, the runner lets a line of the
# file through each time the console has printed that text.
#
# The program does three times what a shell does. Before a prompt it looks
# at the console for a while: no byte may wait there, since nobody has seen
# the prompt yet. Then it prints "> " and reads a line, printing every byte
# that it reads. With `-p "> "` the console shows the three lines of
# `prompt.in`, each after a prompt, as `prompt.expect` has them. Without
# `-p` the first look finds a byte, and the program fails.
#
#     0x80ff0010 console status: 0x1 = an input byte is waiting,
#                                0x2 = the console can take an output byte
#     0x80ff0014 console data: a read takes the next input byte, or gives
#                0x100 if there is none; a write prints a byte
#
# `r6` counts the lines that are left, and `r7` holds the number of the
# current check, which is the number of the line. On a failure the program
# parks the CPU with that number in `r0`; at the end it parks with 0x600d in
# `r0`.

.section .text
main:
    li 0x80020000 sp
    li 0x80ff0000 r3
    li 0x3 r6
    li 0x1 r7

_next_line:
    # A thousand looks at the console's status.
    li 0x3e8 r4
_look:
    lr 0x10(r3) r0
    test 0x1 r0
    jne fail
    sub 0x1 r4
    cmp 0x0 r4
    jne _look

    li 0x3e r0
    call print_byte
    li 0x20 r0
    call print_byte

    # The line, up to its new line.
_next_byte:
    lr 0x14(r3) r0
    cmp 0x100 r0
    je _next_byte
    call print_byte
    cmp 0xa r0
    jne _next_byte

    add 0x1 r7
    sub 0x1 r6
    cmp 0x0 r6
    jne _next_line

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

# Prints the byte in `r0`: waits until the console is ready, then writes the
# byte to the data register. `r0` keeps the byte.
print_byte:
    lr 0x10(r3) r1
    test 0x2 r1
    je print_byte
    sr r0 0x14(r3)
    ret

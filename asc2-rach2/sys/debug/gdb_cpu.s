# The instructions of the debug server that C has no words for: the breakpoint
# word, and the reads of the control registers that a trap does not save.

.global gdb_break
.global read_cr3
.global read_cr7
.global read_cr8

.section .text

# void gdb_break(void)
#
# The word 0x000000ff, which the CPU does not know, raises exception 0 with
# `ip` at the word. The server sees `ip` here, stops, and goes on after the
# word, at the `ret`.
gdb_break:
    .long 0x000000ff
    ret

# uint32_t read_cr3(void)
read_cr3:
    mov cr3 r0
    ret

# uint32_t read_cr7(void)
read_cr7:
    mov cr7 r0
    ret

# uint32_t read_cr8(void)
read_cr8:
    mov cr8 r0
    ret

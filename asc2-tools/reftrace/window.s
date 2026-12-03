# The count of one call: the program of `make check` for the option `-j`.
#
# `-j START,RETURN` counts the instructions that retire and the requests
# that the CPU sends on the bus from the first fetch of START to the `ret`
# that returns to RETURN. The program calls `job`, at 0x80800018, twice.
# The window is the first call alone, up to its return to 0x8080000c: the
# four instructions of `job`, its `ret` with them, and the fetch of each over
# the bus. The second call must not count, and a RETURN that the program
# never reaches must leave no count.

.section .text
main:
    li 0x80020000 sp

    call job
    call job

    li 0x600d r0
    hlt

job:
    add 0x1 r1
    add 0x1 r1
    add 0x1 r1
    ret

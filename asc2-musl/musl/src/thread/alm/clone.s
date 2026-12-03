# __clone(func, stack, flags, arg, ptid, tls, ctid): makes a task with the
# system call clone(flags, stack, ptid, ctid, tls), in r0 to r4 with the
# number 220 in r7. The child starts on the new stack right after the `int`
# with 0 in r0, calls func(arg) and exits with its result; func and arg wait
# for it on the top of that stack. The parent returns the child's id.

.section .text

.global __clone
.hidden __clone
.type __clone,%function
__clone:
    push r4
    push r7

# The arguments are now 8 bytes up: func at 0x8(sp), stack at 0xc(sp) and
# so on. The new stack gets func and arg.
    lr 0xc(sp) r1
    and -0x8 r1
    sub 0x8 r1
    lr 0x8(sp) r0
    sr r0 0x0(r1)
    lr 0x14(sp) r0
    sr r0 0x4(r1)

    lr 0x10(sp) r0
    lr 0x18(sp) r2
    lr 0x20(sp) r3
    lr 0x1c(sp) r4
    li 0xdc r7
    int 0x80
    cmp 0x0 r0
    je _child

    pop r7
    pop r4
    ret

# The pop leaves arg at 0(sp), where func takes its argument.
_child:
    li 0x0 fp
    pop r1
    call r1
    li 0x5d r7
    int 0x80

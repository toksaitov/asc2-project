# sigsetjmp(buf, savemask): setjmp that also keeps the signal mask when
# savemask is not 0. __sigsetjmp_tail saves the mask after the first return
# and puts it back after a siglongjmp. Of the sigjmp_buf after the 28 bytes of
# __jmp_buf, the word at 0x1c (__fl) keeps the return address of this call
# and the word at 0x28 (__ss[2], past the 8 bytes of the mask) the caller's r4.

.section .text

.global sigsetjmp
.global __sigsetjmp
.type sigsetjmp,%function
.type __sigsetjmp,%function
.hidden ___setjmp
.hidden __sigsetjmp_tail
sigsetjmp:
__sigsetjmp:
    lr 0x4(sp) r0
    cmp 0x0 r0
    je ___setjmp

    lr 0x0(sp) r0
    sr lr 0x1c(r0)
    sr r4 0x28(r0)
    mov r0 r4
    push r0
    call ___setjmp
    add 0x4 sp

# Here first with 0 and then after each siglongjmp with its value. The two
# slots of the arguments may hold something else by then, so buf comes from
# r4, which setjmp kept. __sigsetjmp_tail(buf, ret) returns to our caller.
    sr r4 0x0(sp)
    sr r0 0x4(sp)
    lr 0x1c(r4) lr
    lr 0x28(r4) r4
    jmp __sigsetjmp_tail

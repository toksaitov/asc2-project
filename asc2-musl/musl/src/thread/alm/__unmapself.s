# __unmapself(base, size): a detached thread frees the memory of its own
# stack and exits. After munmap the stack is gone, so nothing between the
# two system calls may touch it.

.section .text

.global __unmapself
.type __unmapself,%function
__unmapself:
    lr 0x0(sp) r0
    lr 0x4(sp) r1
# munmap(base, size)
    li 0xd7 r7
    int 0x80
# exit(0)
    li 0x0 r0
    li 0x5d r7
    int 0x80

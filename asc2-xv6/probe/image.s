# The probe program, as the linker has written it: the file "init" of
# probe/fs.c. It lies in the boot ROM with the instructions of the kernel,
# which reads it there as it would read a file from a disk. The Makefile
# runs the assembler in the directory of the probe's build, where the
# linker has written `init`.

.global probeinit
.global probeinitend

.section .text
probeinit:
    .incbin "init"
    .align 4
probeinitend:

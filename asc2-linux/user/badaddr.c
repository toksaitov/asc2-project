/*
    badaddr: hands the kernel an address outside the memory and prints what
    the kernel answered.

    A program may give a system call any address. The kernel checks that
    the whole buffer lies in RAM before it reads it, and a copy that faults
    all the same ends with an error, so the call fails with EFAULT and the
    program and the kernel go on.
*/

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

// An address of no memory on ASC2, and of none in a program on a PC.
#define BAD_ADDRESS ((const char *)0x40000000)

int main(void)
{
    ssize_t n = write(STDOUT_FILENO, BAD_ADDRESS, 4);

    if (n < 0 && errno == EFAULT) {
        puts("badaddr: EFAULT, as it should be");
        return 0;
    }
    if (n < 0) {
        printf("badaddr: error %d\n", errno);
        return 1;
    }
    printf("badaddr: wrote %ld bytes\n", (long)n);
    return 1;
}

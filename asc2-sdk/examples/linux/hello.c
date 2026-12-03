/*
    hello.c: the first program in C for Linux on Alm. It prints a greeting
    and its arguments with `printf` of musl, the C library.
*/

#include <stdio.h>

int main(int argc, char *argv[])
{
    printf("Hello from Linux on Alm!\n");
    for (int i = 1; i < argc; ++i) {
        printf("argument %d: %s\n", i, argv[i]);
    }

    return 0;
}

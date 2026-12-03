/*
    hello: prints a greeting and its arguments, one on a line.

    The smallest program of Linux on ASC2 that is a file of its own: the
    shell starts it as `hello`, or as `hello one two` to see what a program
    is given.
*/

#include <stdio.h>

int main(int argc, char *argv[])
{
    puts("hello, world");

    for (int i = 1; i < argc; ++i) {
        printf("argument %d: %s\n", i, argv[i]);
    }

    return 0;
}

/*
 * The same program in C, with musl. The host's own compiler builds it as it
 * is: `cc -o hello hello.c`.
 */

#include <stdio.h>

int main(void)
{
    puts("hello");
    return 0;
}

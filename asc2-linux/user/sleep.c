/*
    sleep: waits for a number of seconds.

    The kernel counts the time by the interrupts of the timer, so `sleep 1`
    shows that they arrive, and at what rate.
*/

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    char *end = NULL;
    long seconds = argc == 2 ? strtol(argv[1], &end, 10) : -1;

    if (argc != 2 || end == argv[1] || *end != '\0' || seconds < 0) {
        fputs("Usage: sleep seconds\n", stderr);
        return 2;
    }

    sleep((unsigned int) seconds);

    return 0;
}

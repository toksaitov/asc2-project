/*
    A program with 1 MB of variables that have no starting value: the program
    of `make check` in this directory. It is too large for 192 KB of RAM and
    fits in 8 MB. It is only linked and converted, never run, so it has no
    stack and does not set the variables to zero.
*/

char big[0x100000];

void _start(void)
{
    for (;;) {
    }
}

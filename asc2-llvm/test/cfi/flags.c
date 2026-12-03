/*
    The caller of `far` of flags.mir, a function whose frame is beyond a
    16-bit displacement and which saves the flags on the stack in its body,
    for the check of the call frame information by unwind.py.

    `main` returns 0 when every check has passed, or the number of the check
    that has failed.
*/

#include "out.h"

int far(int x);

int main(void)
{
    int zero = far(0);
    int other = far(7);

    show("far(0)", zero);
    if (zero != 2)
        return 1;
    show("far(7)", other);
    if (other != 1)
        return 2;
    return 0;
}

/*
    A call to a weak function that no file defines, the case of
    `UnitTests/2007-04-25-weak.c` in LLVM's test-suite. The address of `w`
    is 0, so the test keeps the call from being made, and `ld.lld` must
    still link the call, which does not reach 0 from the boot ROM.
*/

extern int w(void) __attribute__((weak));

int main(void)
{
    if (w) {
        return w();
    }
    return 0;
}

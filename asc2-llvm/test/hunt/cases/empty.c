/*
 * empty.c: a structure of no bytes passed to a variadic function takes no
 * word of the stack. Reduced from va-arg-22.c of the gcc torture suite: the
 * caller gave the structure a word and va_arg skipped none, so every later
 * argument was read one word too early.
 */

#include <stdarg.h>
#include <stdio.h>

struct empty
{
    char x[0];
};

__attribute__((noinline)) static int after(int n, ...)
{
    va_list ap;
    struct empty e;
    int v;

    va_start(ap, n);
    e = va_arg(ap, struct empty);
    v = va_arg(ap, int);
    va_end(ap);
    (void)e;
    return v + n;
}

int main(void)
{
    struct empty e;

    printf("%d\n", after(1, e, 41));
    return 0;
}

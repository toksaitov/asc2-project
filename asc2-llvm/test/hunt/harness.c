/*
 * The `main` of a program of the hunt, whose own `main` the hunt renames
 * `test_main` in its object: no arguments but the name, and the result
 * through `exit`, which prints it.
 */

#include <stdlib.h>

int test_main(int argc, char **argv);

int main(void)
{
    static char *argv[] = {"test", 0};

    exit(test_main(1, argv));
}

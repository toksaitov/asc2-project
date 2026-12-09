/*
    hello.c: the first program in C for Rach2. It prints a greeting for
    each of its arguments on the console and writes the same lines into the
    file `hello.txt` of the disk.
*/

#include "user.h"

// Prints a greeting on an open file: the console is one too
static void greet(int fd, const char *name)
{
    print(fd, "Hello, ");
    print(fd, name);
    print(fd, "!\n");
}

int main(int argc, char *argv[])
{
    int file = open("hello.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file < 0) {
        print(STDERR, "hello: failed to open hello.txt\n");
        return 1;
    }

    if (argc < 2) {
        greet(STDOUT, "Rach2");
        greet(file, "Rach2");
    }
    for (int i = 1; i < argc; ++i) {
        greet(STDOUT, argv[i]);
        greet(file, argv[i]);
    }

    close(file);

    return 0;
}

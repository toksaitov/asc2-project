/*
    The comparison of two areas of memory for clang on Alm.

    Each function of memory is a file of its own, so the linker takes from
    the runtime library only the ones that a program calls: a kernel that
    has its own `memcmp` still links with the library's `memcpy`.

    The file is compiled with `-ffreestanding`: the compiler must not take
    a loop here for a call of the function that it is in.
*/

typedef unsigned int size_t;

/* Compares `size` bytes as numbers without a sign. The result is negative,
   zero or positive as the first area is below, equal to or above the second. */
int memcmp(const void *a, const void *b, size_t size)
{
    const unsigned char *byte_a = a;
    const unsigned char *byte_b = b;

    while (size > 0) {
        if (*byte_a != *byte_b) {
            return *byte_a - *byte_b;
        }
        ++byte_a;
        ++byte_b;
        --size;
    }

    return 0;
}

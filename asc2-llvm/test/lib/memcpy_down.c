/*
    A `memcpy` that copies from the last byte down, for the second run of
    lib/integer. The `memcpy` of the library copies from the first byte up,
    so a `memmove` that wrongly gives it a move down of overlapping areas
    still gets the bytes right; with this one it does not.
*/

typedef unsigned int size_t;

void *memcpy(void *dst, const void *src, size_t size)
{
    unsigned char *byte_dst = dst;
    const unsigned char *byte_src = src;

    while (size > 0) {
        --size;
        byte_dst[size] = byte_src[size];
    }

    return dst;
}

/*
    The copy of memory between areas that may overlap, for clang on Alm.

    Each function of memory is a file of its own, so the linker takes from
    the runtime library only the ones that a program calls: a kernel that
    has its own `memcmp` still links with the library's `memcpy`.

    The file is compiled with `-ffreestanding`: the compiler must not take
    a loop here for a call of the function that it is in.
*/

typedef unsigned int size_t;

void *memcpy(void *dst, const void *src, size_t size);

/* A copy that is right even if the two areas overlap. The areas are
   compared by the unsigned differences of their addresses, since C leaves
   `<` undefined for pointers into separate objects: `ahead` is how far the
   destination lies above the source, modulo 2^32, and `behind` how far it
   lies below. When both are at least `size`, the areas are apart and go to
   `memcpy`, which may copy in either order. When only `ahead` is, the
   destination is below the source, and the bytes are copied from the first
   one up; otherwise from the last one down. */
void *memmove(void *dst, const void *src, size_t size)
{
    unsigned char *byte_dst = dst;
    const unsigned char *byte_src = src;
    size_t ahead = (size_t)dst - (size_t)src;
    size_t behind = (size_t)src - (size_t)dst;
    size_t i;

    if (ahead >= size && behind >= size) {
        return memcpy(dst, src, size);
    }

    if (ahead >= size) {
        for (i = 0; i < size; i++) {
            byte_dst[i] = byte_src[i];
        }
    } else {
        while (size > 0) {
            --size;
            byte_dst[size] = byte_src[size];
        }
    }

    return dst;
}

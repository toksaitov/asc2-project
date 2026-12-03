/*
    The copy of memory for clang on Alm, called by the code generator for the
    copy of a structure, and by programs.

    Each function of memory is a file of its own, so the linker takes from
    the runtime library only the ones that a program calls: a kernel that
    has its own `memcmp` still links with the library's `memcpy`.

    The file is compiled with `-ffreestanding`: the compiler must not take
    a loop here for a call of the function that it is in.
*/

typedef unsigned int size_t;
typedef unsigned int u32_t;

/* True if the address is a multiple of the size of a word */
#define IS_WORD_ALIGNED(addr) (((u32_t) (addr) & 0x3) == 0)

/*
    Copies `size` bytes from `src` to `dst`, which must not overlap. Whole
    words are moved where both addresses are multiples of 4: every access
    to memory costs the same on this machine, whatever its size.
*/
void *memcpy(void *dst, const void *src, size_t size)
{
    unsigned char *byte_dst = dst;
    const unsigned char *byte_src = src;

    if (IS_WORD_ALIGNED(dst) && IS_WORD_ALIGNED(src)) {
        u32_t *word_dst = dst;
        const u32_t *word_src = src;

        while (size >= 4) {
            *word_dst++ = *word_src++;
            size -= 4;
        }

        byte_dst = (unsigned char *) word_dst;
        byte_src = (const unsigned char *) word_src;
    }

    while (size > 0) {
        *byte_dst++ = *byte_src++;
        --size;
    }

    return dst;
}

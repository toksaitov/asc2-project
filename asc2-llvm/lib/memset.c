/*
    The fill of memory for clang on Alm, called by the code generator for the
    zeros of an array, and by programs.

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

/* Fills `size` bytes at `dst` with the low byte of `val`, whole words where
   the address is a multiple of 4. */
void *memset(void *dst, int val, size_t size)
{
    unsigned char *byte_dst = dst;
    u32_t byte = (unsigned char) val;

    if (IS_WORD_ALIGNED(dst)) {
        u32_t *word_dst = dst;
        u32_t word = byte | (byte << 8) | (byte << 16) | (byte << 24);

        while (size >= 4) {
            *word_dst++ = word;
            size -= 4;
        }

        byte_dst = (unsigned char *) word_dst;
    }

    while (size > 0) {
        *byte_dst++ = byte;
        --size;
    }

    return dst;
}

/*
 * What the dynamic linker would need. Programs for Alm are linked statically
 * and an Alm ELF file has none of the dynamic relocations, so only the name,
 * the one relocation of an address and the jump of __unmapself.c are here.
 */
#define LDSO_ARCH "alm"

#define TPOFF_K 0

/* R_ALM_32 of the kernel's asm/elf.h, a 4-byte address */
#define REL_SYMBOLIC    1

/* Continues at pc with the stack pointer at sp. */
#define CRTJMP(pc,sp) __asm__ __volatile__( \
	"mov %1 sp\n\tjmp %0" : : "r"(pc), "r"(sp) : "memory" )

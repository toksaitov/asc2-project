/*
 * The registers of a core file, the kernel's `user_regs_struct`: r0 to r7,
 * fp, sp, lr, ip and flags. The machine has no floating point registers.
 */
#define ELF_NGREG 13
typedef unsigned long elf_greg_t, elf_gregset_t[ELF_NGREG];
typedef unsigned long elf_fpregset_t;

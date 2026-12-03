// Memory layout
//
// In kernel mode the chip turns every address from KERNBASE up into
// the physical address less KERNBASE, whatever the page tables say.
// The kernel's instructions, its variables, the free pages and the
// devices are all reached through this window, so no page table
// holds an entry for them. A user program has the addresses below
// KERNBASE, and the chip refuses it the ones above.

#define ROMBASE  0x00800000 // Physical address of the boot ROM
#define DEVSPACE 0x00FF0000 // Physical address of the bridge's device registers

// Key addresses for address space layout
#define KERNBASE 0x80000000         // First kernel virtual address
#define KERNLINK (KERNBASE+ROMBASE) // Address where kernel is linked
#define USERBASE 0x00400000         // First user virtual address: where
                                    // TinyCC's linker puts a program

#define V2P(a) (((uint) (a)) - KERNBASE)
#define P2V(a) ((void *)(((char *) (a)) + KERNBASE))

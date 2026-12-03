// Alm trap and interrupt constants.

// Processor-defined:
#define T_ILLOP          0 // invalid instruction
#define T_PRIV           1 // privileged instruction in user mode
#define T_ALIGN          2 // address not a multiple of the access size
#define T_PGFLT          3 // page fault
#define T_TLBMISS        4 // TLB miss (the kernel leaves the lookup to the chip)
#define T_BUSERR         5 // bus error
#define T_INT            6 // the int instruction

// The low byte of the cause is the vector, the next one the operand of int.
#define CAUSE_VEC(c)     ((c) & 0xFF)
#define CAUSE_INT(c)     (((c) >> 8) & 0xFF)

// These are arbitrarily chosen, but with care not to overlap
// processor defined exceptions or interrupt vectors.
#define T_SYSCALL       64 // system call: the operand of int

#define T_IRQ0          32 // IRQ 0 corresponds to vector T_IRQ0

#define IRQ_TIMER        0
#define IRQ_BRIDGE       2 // the line that the bridge's devices share

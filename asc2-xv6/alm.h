// Routines to let C code use special Alm instructions.
// TinyCC has no inline assembly, so they are functions in alm.s.

uchar           inb(ushort port);
void            outb(ushort port, uchar data);
uint            readflags(void);
void            cli(void);
void            sti(void);
void            idle(void);
extern char     idlehlt[]; // the hlt instruction of idle()
uint            rcr0(void);
void            lcr0(uint val);
void            lcr3(uint val);
void            halt(uint code) __attribute__((noreturn));

// Values that halt leaves in r0 for whoever looks at the stopped machine.
#define HALT_PANIC 0xdead

//PAGEBREAK: 36
// Layout of the trap frame built on the stack by alltraps
// in trapasm.s, and passed to trap().
struct trapframe {
  // the trap record, which the chip leaves in control registers
  uint usp;   // cr6: stack pointer of user mode
  uint addr;  // cr2: address that a memory exception could not access
  uint cause; // cr5: vector, operand of int, details of a fault
  uint flags; // cr4: flags before the trap; FL_U if it came from user mode
  uint ip;    // cr1: address to continue at

  // registers as pushed by alltraps
  uint r0;
  uint r1;
  uint r2;
  uint r3;
  uint r4;
  uint r5;
  uint r6;
  uint r7;
  uint fp;
  uint lr;
};

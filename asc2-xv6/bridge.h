// The bridge: the microcontroller next to the chip. It serves RAM, the
// boot ROM and its own devices: a console, a disk, a clock. The
// registers of the devices are in memory at DEVSPACE and take 4-byte
// accesses in kernel mode. asc2-emulated/asc.h describes them; the
// names and numbers here are its, and the build checks that they
// are. ide.c has the registers of the disk.

#define RP_RAM_SIZE_ADDR   0xFF0008 // amount of RAM in bytes
#define RP_CON_STAT_ADDR   0xFF0010 // console's status
#define RP_CON_DATA_ADDR   0xFF0014 // read takes a typed byte, write prints a byte
#define RP_IRQ_STAT_ADDR   0xFF0018 // devices that request an interrupt now
#define RP_IRQ_ENABLE_ADDR 0xFF001C // devices that may raise the interrupt line

#define RP_CON_FLAG_INPUT  0b00000001 // a typed byte is waiting
#define RP_CON_FLAG_OUTPUT 0b00000010 // the console can take a byte
#define RP_CON_NO_DATA     0x100      // what the data register reads as with no byte waiting

// Bits of the two interrupt registers. The devices share the enable
// register: a driver sets its own bit and leaves the others.
#define RP_IRQ_FLAG_CON    0b00000001 // drops when the last typed byte is taken
#define RP_IRQ_FLAG_DISK   0b00000010 // drops when 1 is written to it in the status

// A register of the bridge by its physical address.
#define RPREG(addr) (*(volatile uint*)P2V(addr))

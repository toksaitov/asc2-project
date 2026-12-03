/*
    One step of the debug server: the server finds the address of the next
    instruction from the stopped one and the registers, and puts a
    breakpoint there. The CPU has no single step of its own.

    Interrupts stay off until the step's stop: the frame's I flag is
    cleared, and the stop gives it back. The flag that the frame is to have
    then depends on where the stop is: after the instruction, it is the one
    that the instruction leaves (`cli` clears it, `sti` sets it); at the
    instruction itself, on a breakpoint that a debugger has set there, it is
    the one from before.
*/

#include "sys/debug/gdb.h"
#include "sys/machine.h"

// The operations of the instructions that a step has to know (`asc2-emulated/asc.h`)
#define OPC_IMM   0x80 // the operand is an immediate value, not a register
#define OPC_HLT   0x00
#define OPC_CLI   0x02
#define OPC_STI   0x03
#define OPC_IRET  0x04
#define OPC_MOV   0x10
#define OPC_LIH   0x11
#define OPC_POP   0x13
#define OPC_LR    0x18
#define OPC_ADD   0x20
#define OPC_SUB   0x22
#define OPC_AND   0x25
#define OPC_OR    0x27
#define OPC_XOR   0x28
#define OPC_JMP   0x30
#define OPC_CALL  0x31
#define OPC_RET   0x32
#define OPC_JCC   0x40 // `j` with a condition in the low four bits, 0x40 to 0x49
#define OPC_MASK  0x70 // the bits that tell a conditional jump

#define FLAG_C 0b00000001
#define FLAG_Z 0b00000010
#define FLAG_S 0b00000100
#define FLAG_O 0b00001000

// The fields of an instruction: the operation, the registers b and a, and a signed immediate value
#define INSN_OP(insn)   ((insn) & 0xff)
#define INSN_B(insn)    (((insn) >> 8) & 0xf)
#define INSN_A(insn)    (((insn) >> 12) & 0xf)
#define INSN_SIMM(insn) ((uint32_t) (int32_t) (int16_t) ((insn) >> 16))

// The breakpoint of the step and the stepped instruction, with the I flag for a stop at each
static struct
{
    bool is_active;
    uint32_t addr;
    uint32_t irq_flag;
    uint32_t from;
    uint32_t irq_from;
} step;

static bool cond_holds(uint32_t cond, uint32_t flags)
{
    bool c = flags & FLAG_C;
    bool z = flags & FLAG_Z;
    bool s = flags & FLAG_S;
    bool o = flags & FLAG_O;

    switch (cond) {
        case 0: return z;            // e
        case 1: return !z;           // ne
        case 2: return s != o;       // l
        case 3: return s == o;       // ge
        case 4: return z || s != o;  // le
        case 5: return !z && s == o; // g
        case 6: return c;            // b
        case 7: return !c;           // ae
        case 8: return c || z;       // be
        case 9: return !c && !z;     // a
        default: return false;
    }
}

// The value that an instruction that writes `ip` leaves there, for those that the server can compute
static bool ip_write(const isr_params_t *params, uint32_t insn, uint32_t *next)
{
    uint32_t op = INSN_OP(insn) & ~OPC_IMM;
    uint32_t src = (INSN_OP(insn) & OPC_IMM) ? INSN_SIMM(insn) : get_frame_reg(params, INSN_A(insn));
    uint32_t dst = params->ip;

    switch (op) {
        case OPC_MOV: *next = src; return true;
        case OPC_LIH: *next = ((insn >> 16) << 16) | (dst & 0xffff); return true;
        case OPC_POP: return gdb_read_word(get_frame_reg(params, GDB_REG_SP), next);
        case OPC_LR:  return gdb_read_word(get_frame_reg(params, INSN_A(insn)) + INSN_SIMM(insn), next);
        case OPC_ADD: *next = dst + src; return true;
        case OPC_SUB: *next = dst - src; return true;
        case OPC_AND: *next = dst & src; return true;
        case OPC_OR:  *next = dst | src; return true;
        case OPC_XOR: *next = dst ^ src; return true;
        default:      return false;
    }
}

/*
    The address of the instruction after the one at `ip`. A step cannot
    pass `iret` and `hlt`, or an instruction that writes `ip` in a way that
    the server does not compute.
*/
static bool step_target(const isr_params_t *params, uint32_t insn, uint32_t *next)
{
    uint32_t op = INSN_OP(insn);
    uint32_t ip = params->ip;

    if (op == (OPC_JMP | OPC_IMM) || op == (OPC_CALL | OPC_IMM)) {
        *next = ip + 4 * INSN_SIMM(insn);
    } else if (op == OPC_JMP || op == OPC_CALL) {
        *next = get_frame_reg(params, INSN_A(insn));
    } else if ((op & OPC_MASK) == OPC_JCC) {
        if (!cond_holds(op & 0x0f, params->flags)) {
            *next = ip + 4;
        } else if (op & OPC_IMM) {
            *next = ip + 4 * INSN_SIMM(insn);
        } else {
            *next = get_frame_reg(params, INSN_A(insn));
        }
    } else if (op == OPC_RET) {
        *next = params->lr;
    } else if (op == OPC_IRET || op == OPC_HLT) {
        return false;
    } else if (INSN_B(insn) == GDB_REG_IP && op != OPC_CLI && op != OPC_STI) {
        return ip_write(params, insn, next);
    } else {
        *next = ip + 4;
    }
    return true;
}

/*
    Two steps are done in the frame. One is a jump or a call to the
    instruction itself. The other is `mov flags rd`, which would read the
    cleared I flag; here rd gets the frame's flags, whose I is the stop's.
*/
int32_t start_step(isr_params_t *params)
{
    uint32_t insn;
    if (!gdb_read_word(params->ip, &insn)) {
        return -1;
    }

    if (INSN_OP(insn) == OPC_MOV && INSN_A(insn) == GDB_REG_FLAGS) {
        if (INSN_B(insn) == GDB_REG_SP || INSN_B(insn) == GDB_REG_IP) {
            return -1;
        }
        set_frame_reg(params, INSN_B(insn), params->flags);
        params->ip += 4;
        return 1;
    }

    uint32_t next;
    if (!step_target(params, insn, &next)) {
        return -1;
    }
    if (next == params->ip) {
        uint32_t op = INSN_OP(insn) & ~OPC_IMM;
        if (op == OPC_CALL) {
            params->lr = params->ip + 4;
        } else if (op != OPC_JMP && (op & OPC_MASK) != OPC_JCC) {
            return -1;
        }
        return 1;
    }

    if (!set_break(next, BREAK_STEP)) {
        return -1;
    }
    step.is_active = true;
    step.addr = next;
    step.from = params->ip;
    step.irq_from = params->flags & CPU_FLAG_I;
    switch (INSN_OP(insn)) {
        case OPC_CLI: step.irq_flag = 0; break;
        case OPC_STI: step.irq_flag = CPU_FLAG_I; break;
        default:      step.irq_flag = step.irq_from; break;
    }
    params->flags &= ~CPU_FLAG_I;
    return 0;
}

/*
    Every stop ends the step first, so that a step that has ended elsewhere,
    at a breakpoint or a Ctrl-C, leaves no breakpoint behind.
*/
void end_step(isr_params_t *params)
{
    if (!step.is_active) {
        return;
    }
    clear_break(step.addr, BREAK_STEP);
    if (params->ip == step.addr) {
        params->flags = (params->flags & ~CPU_FLAG_I) | step.irq_flag;
    } else if (params->ip == step.from) {
        params->flags = (params->flags & ~CPU_FLAG_I) | step.irq_from;
    }
    step.is_active = false;
}

// SPDX-License-Identifier: GPL-2.0
/*
 * kgdb for Alm: the registers, the breakpoints, single step in software and
 * the target description that GDB reads with qXfer.
 *
 * Alm has no single-step trap. A step plants one temporary breakpoint at the
 * one address that the stopped instruction goes to next, as decided from the
 * saved registers, and removes it at the next entry to kgdb.
 */

#include <linux/kgdb.h>
#include <linux/kdebug.h>
#include <linux/sched.h>
#include <linux/sched/task_stack.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <asm/cacheflush.h>
#include <asm/ptrace.h>

/* Instruction Encoding (asc.h) */

#define ALM_OPC_IMM	0x80
#define ALM_OPC_HLT	0x00
#define ALM_OPC_CLI	0x02
#define ALM_OPC_STI	0x03
#define ALM_OPC_IRET	0x04
#define ALM_OPC_MOV	0x10
#define ALM_OPC_LIH	0x11
#define ALM_OPC_POP	0x13
#define ALM_OPC_LR	0x18
#define ALM_OPC_LRH	0x19
#define ALM_OPC_LRB	0x1a
#define ALM_OPC_LRHU	0x1d
#define ALM_OPC_LRBU	0x1e
#define ALM_OPC_ADD	0x20
#define ALM_OPC_SUB	0x22
#define ALM_OPC_AND	0x25
#define ALM_OPC_OR	0x27
#define ALM_OPC_XOR	0x28
#define ALM_OPC_JMP	0x30
#define ALM_OPC_CALL	0x31
#define ALM_OPC_RET	0x32
#define ALM_OPC_JCC	0x40
#define ALM_OPC_SETCC	0x50

#define ALM_REG_SP	9
#define ALM_REG_LR	10
#define ALM_REG_IP	11
#define ALM_REG_FLAGS	12

#define ALM_BREAK_WORD	0x000000ffu

static inline unsigned int insn_op(u32 insn)
{
	return insn & 0xff;
}

static inline unsigned int insn_b(u32 insn)
{
	return (insn >> 8) & 0xf;
}

static inline unsigned int insn_a(u32 insn)
{
	return (insn >> 12) & 0xf;
}

static inline long insn_simm(u32 insn)
{
	return (s16)(insn >> 16);
}

/* Registers */

/*
 * The first 13 words of pt_regs are r0-r7, fp, sp, lr, ip and flags, the
 * order of asc.h and of GDB's core registers 0-12.
 */
static_assert(offsetof(struct pt_regs, ip) == ALM_REG_IP * sizeof(long));
static_assert(offsetof(struct pt_regs, flags) == ALM_REG_FLAGS * sizeof(long));

/* A trap taken in kernel mode leaves sp where the frame ends. */
static unsigned long get_reg(struct pt_regs *regs, unsigned int n)
{
	if (n == ALM_REG_SP && !user_mode(regs))
		return kernel_stack_pointer(regs);
	return ((unsigned long *)regs)[n];
}

/*
 * The sp of a trap taken in kernel mode is the frame's own place and cannot
 * be moved; a write to it is ignored. A write to flags changes only the
 * arithmetic flags, as a write by the CPU does.
 */
static void set_reg(struct pt_regs *regs, unsigned int n, unsigned long v)
{
	if (n == ALM_REG_SP && !user_mode(regs))
		return;
	if (n == ALM_REG_FLAGS) {
		regs->flags = (regs->flags & ~CPU_FLAGS_ARITH) |
			      (v & CPU_FLAGS_ARITH);
		return;
	}
	((unsigned long *)regs)[n] = v;
}

void pt_regs_to_gdb_regs(unsigned long *gdb_regs, struct pt_regs *regs)
{
	unsigned int n;

	for (n = 0; n < ALM_GDB_CORE_REGS; n++)
		gdb_regs[n] = get_reg(regs, n);
}

void gdb_regs_to_pt_regs(unsigned long *gdb_regs, struct pt_regs *regs)
{
	unsigned int n;

	for (n = 0; n < ALM_GDB_CORE_REGS; n++)
		set_reg(regs, n, gdb_regs[n]);
}

/*
 * __switch_to pushes lr, fp, r7, r6, r5 and r4, so a sleeping thread's saved
 * sp points at r4, and it goes on at the lr it saved.
 */
void sleeping_thread_to_gdb_regs(unsigned long *gdb_regs, struct task_struct *p)
{
	unsigned long *frame = (unsigned long *)p->thread.sp;

	memset(gdb_regs, 0, NUMREGBYTES);
	gdb_regs[4] = frame[0];
	gdb_regs[5] = frame[1];
	gdb_regs[6] = frame[2];
	gdb_regs[7] = frame[3];
	gdb_regs[8] = frame[4];
	gdb_regs[ALM_REG_LR] = frame[5];
	gdb_regs[ALM_REG_SP] = p->thread.sp + 6 * sizeof(long);
	gdb_regs[ALM_REG_IP] = frame[5];
}

void kgdb_arch_set_pc(struct pt_regs *regs, unsigned long pc)
{
	regs->ip = pc;
}

/* The Ranges Where T Is Set */

/*
 * From a handler's first word to the end of its SAVE_ALL, and from the
 * setting of T in RESTORE_ALL to its iret, a breakpoint would trap with T set,
 * which is a double fault. kgdb refuses a breakpoint or a step there.
 */
extern char handle_exception[], handle_exception_saved[];
extern char handle_int[], handle_int_saved[];
extern char handle_irq[], handle_irq_saved[];
extern char restore_all_t[], restore_all_end[];

static bool in_t_range(unsigned long addr)
{
	static const struct {
		char *start;
		char *end;
	} ranges[] = {
		{ handle_exception, handle_exception_saved },
		{ handle_int, handle_int_saved },
		{ handle_irq, handle_irq_saved },
		{ restore_all_t, restore_all_end },
	};
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(ranges); i++)
		if (addr + BREAK_INSTR_SIZE > (unsigned long)ranges[i].start &&
		    addr < (unsigned long)ranges[i].end)
			return true;
	return false;
}

/* Breakpoints */

/*
 * copy_from_kernel_nofault() and copy_to_kernel_nofault() go through
 * __copy_user, where a breakpoint may lie. kgdb reads and writes the words of
 * the kernel's text, which is always mapped, directly instead.
 */
static int peek_word(unsigned long addr, u32 *word)
{
	if ((addr & 3) || !core_kernel_text(addr))
		return -EFAULT;
	*word = *(u32 *)addr;
	return 0;
}

static int poke_word(unsigned long addr, u32 word)
{
	if ((addr & 3) || !core_kernel_text(addr))
		return -EFAULT;
	*(u32 *)addr = word;
	flush_icache_range(addr, addr + sizeof(word));
	return 0;
}

/*
 * The temporary breakpoint of a step, when one is planted, and the stepped
 * instruction. The interrupt flag is the one that the frame is to have at a
 * stop on each: after the instruction, and before it.
 */
static struct {
	bool active;
	unsigned long addr;
	u32 saved;
	unsigned long irq_flag;
	unsigned long from;
	unsigned long irq_from;
} step;

int kgdb_arch_set_breakpoint(struct kgdb_bkpt *bpt)
{
	u32 word;
	int err;

	if (in_t_range(bpt->bpt_addr))
		return -EINVAL;
	err = peek_word(bpt->bpt_addr, &word);
	if (err)
		return err;
	/* Under a step's breakpoint lies the step's saved word. */
	if (step.active && step.addr == bpt->bpt_addr)
		word = step.saved;
	memcpy(bpt->saved_instr, &word, BREAK_INSTR_SIZE);
	return poke_word(bpt->bpt_addr, ALM_BREAK_WORD);
}

int kgdb_arch_remove_breakpoint(struct kgdb_bkpt *bpt)
{
	u32 word;

	memcpy(&word, bpt->saved_instr, BREAK_INSTR_SIZE);
	return poke_word(bpt->bpt_addr, word);
}

/*
 * Puts the word back under a step's breakpoint and gives the frame of the
 * step's stop the interrupt flag it is to have. A stop at the stepped
 * instruction itself, on a breakpoint there, comes before the instruction
 * has run. Every entry to kgdb does this first, so a step that ended
 * elsewhere leaves no breakpoint behind.
 */
static void undo_single_step(struct pt_regs *regs)
{
	if (!step.active)
		return;
	poke_word(step.addr, step.saved);
	if (regs->ip == step.addr)
		regs->flags = (regs->flags & ~CPU_FLAG_I) | step.irq_flag;
	else if (regs->ip == step.from)
		regs->flags = (regs->flags & ~CPU_FLAG_I) | step.irq_from;
	step.active = false;
	kgdb_single_step = 0;
	atomic_set(&kgdb_cpu_doing_single_step, -1);
}

/* Single Step */

static bool cond_holds(unsigned int cond, unsigned long flags)
{
	bool c = flags & CPU_FLAG_C;
	bool z = flags & CPU_FLAG_Z;
	bool s = flags & CPU_FLAG_S;
	bool o = flags & CPU_FLAG_O;

	switch (cond) {
	case 0: return z;			/* e */
	case 1: return !z;			/* ne */
	case 2: return s != o;			/* l */
	case 3: return s == o;			/* ge */
	case 4: return z || s != o;		/* le */
	case 5: return !z && s == o;		/* g */
	case 6: return c;			/* b */
	case 7: return !c;			/* ae */
	case 8: return c || z;			/* be */
	case 9: return !c && !z;		/* a */
	default: return false;
	}
}

/* Reads a word of data that a step needs; a fault makes the step fail. */
static int read_word(unsigned long addr, u32 *word)
{
	return copy_from_kernel_nofault(word, (void *)addr, sizeof(*word));
}

/*
 * The value that an instruction writing ip leaves there, for the writes that
 * kgdb can compute from the frame. *next is set; the result is 0 or -EINVAL.
 */
static int ip_write(struct pt_regs *regs, u32 insn, unsigned long *next)
{
	unsigned int op = insn_op(insn) & ~ALM_OPC_IMM;
	bool imm = insn_op(insn) & ALM_OPC_IMM;
	unsigned long src = imm ? insn_simm(insn) : get_reg(regs, insn_a(insn));
	unsigned long dst = get_reg(regs, ALM_REG_IP);
	unsigned long addr;
	u32 word;

	switch (op) {
	case ALM_OPC_MOV:
		*next = src;
		return 0;
	case ALM_OPC_LIH:
		*next = ((unsigned long)(u16)(insn >> 16) << 16) | (dst & 0xffff);
		return 0;
	case ALM_OPC_POP:
		addr = get_reg(regs, ALM_REG_SP);
		break;
	case ALM_OPC_LR:
		addr = get_reg(regs, insn_a(insn)) + insn_simm(insn);
		break;
	case ALM_OPC_ADD:
		*next = dst + src;
		return 0;
	case ALM_OPC_SUB:
		*next = dst - src;
		return 0;
	case ALM_OPC_AND:
		*next = dst & src;
		return 0;
	case ALM_OPC_OR:
		*next = dst | src;
		return 0;
	case ALM_OPC_XOR:
		*next = dst ^ src;
		return 0;
	default:
		return -EINVAL;
	}
	if (read_word(addr, &word))
		return -EINVAL;
	*next = word;
	return 0;
}

/*
 * The address that the instruction at regs->ip goes to next, or -EINVAL for
 * an instruction kgdb cannot step: iret, hlt with interrupts off, and a write
 * to ip that kgdb does not compute.
 */
static int step_target(struct pt_regs *regs, u32 insn, unsigned long *next)
{
	unsigned int op = insn_op(insn);
	unsigned long ip = regs->ip;

	if (op == (ALM_OPC_JMP | ALM_OPC_IMM) || op == (ALM_OPC_CALL | ALM_OPC_IMM)) {
		*next = ip + 4 * insn_simm(insn);
		return 0;
	}
	if (op == ALM_OPC_JMP || op == ALM_OPC_CALL) {
		*next = get_reg(regs, insn_a(insn));
		return 0;
	}
	if ((op & 0x70) == ALM_OPC_JCC) {
		if (!cond_holds(op & 0x0f, regs->flags))
			*next = ip + 4;
		else if (op & ALM_OPC_IMM)
			*next = ip + 4 * insn_simm(insn);
		else
			*next = get_reg(regs, insn_a(insn));
		return 0;
	}
	if (op == ALM_OPC_RET) {
		*next = regs->lr;
		return 0;
	}
	if (op == ALM_OPC_IRET || op == ALM_OPC_HLT)
		return -EINVAL;
	if (insn_b(insn) == ALM_REG_IP && op != ALM_OPC_CLI && op != ALM_OPC_STI)
		return ip_write(regs, insn, next);
	*next = ip + 4;
	return 0;
}

/*
 * Plants the breakpoint of one step. Interrupts stay off until the step's
 * stop: the frame's I is cleared, and the stop gives it back.
 *
 * Two steps are done here in the frame instead, and *done says so. One is a
 * step to the instruction itself, a call or a jump to itself. The other is
 * `mov flags rd`, the save of arch_local_irq_save(), which would read the
 * cleared I: the saved flags would say that interrupts were off, and
 * arch_local_irq_restore() would leave them off. Here rd gets the frame's
 * flags, whose I is the stop's. The kernel reads flags with no other
 * instruction.
 */
static int do_single_step(struct pt_regs *regs, bool *done)
{
	unsigned long next;
	u32 insn;
	int err;

	*done = false;
	if (peek_word(regs->ip, &insn))
		return -EINVAL;
	if (insn_op(insn) == ALM_OPC_MOV && insn_a(insn) == ALM_REG_FLAGS) {
		if (insn_b(insn) == ALM_REG_SP || insn_b(insn) == ALM_REG_IP)
			return -EINVAL;
		set_reg(regs, insn_b(insn), regs->flags);
		regs->ip += 4;
		*done = true;
		return 0;
	}
	err = step_target(regs, insn, &next);
	if (err)
		return err;
	if (next == regs->ip) {
		unsigned int op = insn_op(insn) & ~ALM_OPC_IMM;

		if (op == ALM_OPC_CALL)
			regs->lr = regs->ip + 4;
		else if (op != ALM_OPC_JMP && (op & 0x70) != ALM_OPC_JCC)
			return -EINVAL;
		*done = true;
		return 0;
	}
	if (in_t_range(next))
		return -EINVAL;

	if (peek_word(next, &step.saved))
		return -EINVAL;
	err = poke_word(next, ALM_BREAK_WORD);
	if (err)
		return err;
	step.addr = next;
	step.from = regs->ip;
	step.irq_from = regs->flags & CPU_FLAG_I;
	step.active = true;
	switch (insn_op(insn)) {
	case ALM_OPC_CLI:
		step.irq_flag = 0;
		break;
	case ALM_OPC_STI:
		step.irq_flag = CPU_FLAG_I;
		break;
	default:
		step.irq_flag = step.irq_from;
		break;
	}
	regs->flags &= ~CPU_FLAG_I;
	kgdb_single_step = 1;
	atomic_set(&kgdb_cpu_doing_single_step, raw_smp_processor_id());
	return 0;
}

/* Packets */

/* The control registers that 'p' reads, cr0-cr8 as GDB's 16-24. */
static unsigned long read_cr(unsigned int n)
{
	unsigned long v = 0;

	switch (n) {
	case 0: asm volatile("mov cr0 %0" : "=r" (v)); break;
	case 1: asm volatile("mov cr1 %0" : "=r" (v)); break;
	case 2: asm volatile("mov cr2 %0" : "=r" (v)); break;
	case 3: asm volatile("mov cr3 %0" : "=r" (v)); break;
	case 4: asm volatile("mov cr4 %0" : "=r" (v)); break;
	case 5: asm volatile("mov cr5 %0" : "=r" (v)); break;
	case 6: asm volatile("mov cr6 %0" : "=r" (v)); break;
	case 7: asm volatile("mov cr7 %0" : "=r" (v)); break;
	case 8: asm volatile("mov cr8 %0" : "=r" (v)); break;
	}
	return v;
}

/*
 * The registers beyond the core ones: cr1 and cr5 as the trap saved them in
 * the frame, the other control registers as they are now, ksp (25) as the
 * frame's place. The dot unit's registers are not saved and read as
 * unavailable.
 */
static int read_reg(struct pt_regs *regs, unsigned long n, char *out)
{
	unsigned long v;

	if (n < ALM_GDB_CORE_REGS)
		v = get_reg(regs, n);
	else if (n == 17)
		v = regs->ip;
	else if (n == 21)
		v = regs->cause;
	else if (n >= 16 && n <= 24)
		v = read_cr(n - 16);
	else if (n == 25)
		v = (unsigned long)(regs + 1);
	else if ((n >= 32 && n <= 34) || (n >= 36 && n <= 38)) {
		strcpy(out, "xxxxxxxx");
		return 0;
	} else
		return -EINVAL;
	kgdb_mem2hex((char *)&v, out, sizeof(v));
	return 0;
}

int kgdb_arch_handle_exception(int vector, int signo, int err_code,
			       char *in, char *out, struct pt_regs *regs)
{
	unsigned long addr, value;
	char *ptr;
	bool done;

	switch (in[0]) {
	case 'p':
		ptr = &in[1];
		if (!kgdb_hex2long(&ptr, &addr) || read_reg(regs, addr, out))
			strcpy(out, "E22");
		return -1;
	case 'P':
		ptr = &in[1];
		if (!kgdb_hex2long(&ptr, &addr) || *ptr++ != '=' ||
		    addr >= ALM_GDB_CORE_REGS) {
			strcpy(out, "E22");
			return -1;
		}
		kgdb_hex2mem(ptr, (char *)&value, sizeof(value));
		set_reg(regs, addr, value);
		strcpy(out, "OK");
		return -1;
	case 'c':
	case 's':
		ptr = &in[1];
		if (kgdb_hex2long(&ptr, &addr))
			kgdb_arch_set_pc(regs, addr);
		if (in[0] == 'c')
			return 0;
		if (do_single_step(regs, &done)) {
			strcpy(out, "E22");
			return -1;
		}
		if (done && current->pid)
			sprintf(out, "T05thread:%x;", current->pid);
		else if (done)
			strcpy(out, "S05");
		if (done)
			return -1;
		return 0;
	case 'D':
	case 'k':
		return 0;
	}
	return -1;
}

/* Traps */

/*
 * Called by do_exception for an invalid instruction in kernel mode. Returns
 * 1 when the word was kgdb's, a planted breakpoint, a step's or the compiled
 * one, and 0 for any other word, which then crashes the kernel as before.
 */
int kgdb_trap(struct pt_regs *regs)
{
	unsigned long ip = regs->ip;
	bool stepped = step.active && step.addr == ip;

	if (ip == (unsigned long)&kgdb_compiled_break) {
		undo_single_step(regs);
		regs->ip += BREAK_INSTR_SIZE;
	} else if (stepped || kgdb_has_hit_break(ip)) {
		undo_single_step(regs);
	} else {
		return 0;
	}
	kgdb_handle_exception(CPU_EXCPT_INVALID_INSTR, SIGTRAP, 0, regs);
	return 1;
}

/*
 * The compiled-in breakpoint: the word in a function of its own, so that
 * kgdb resumes at the next instruction, the function's ret.
 */
noinline void arch_kgdb_breakpoint(void)
{
	asm volatile(".globl kgdb_compiled_break\n"
		     "kgdb_compiled_break:\n\t"
		     ".long 0x000000ff\n" ::: "memory");
}

int kgdb_arch_init(void)
{
	return 0;
}

void kgdb_arch_exit(void)
{
}

const struct kgdb_arch arch_kgdb_ops = {
	.gdb_bpt_instr = { 0xff, 0x00, 0x00, 0x00 },
};

/* Target Description */

const char alm_gdb_stub_feature[] = "PacketSize=800;qXfer:features:read+";

extern const char alm_xml_target[], alm_xml_core[], alm_xml_sys[], alm_xml_dot[];

static const struct {
	const char *name;
	const char *text;
} alm_xml[] = {
	{ "target.xml", alm_xml_target },
	{ "alm-core.xml", alm_xml_core },
	{ "alm-sys.xml", alm_xml_sys },
	{ "alm-dot.xml", alm_xml_dot },
};

/*
 * qXfer:features:read:ANNEX:OFFSET,LENGTH. The files hold none of the bytes
 * that the binary reply would escape, which kgdb-xml.S does not check.
 */
void kgdb_arch_handle_qxfer_pkt(char *in, char *out)
{
	static const char prefix[] = "qXfer:features:read:";
	unsigned long offset, length, size;
	const char *text = NULL;
	char *annex, *ptr;
	unsigned int i;

	strcpy(out, "E00");
	if (strncmp(in, prefix, sizeof(prefix) - 1))
		return;
	annex = in + sizeof(prefix) - 1;
	ptr = strchr(annex, ':');
	if (!ptr)
		return;
	*ptr++ = '\0';
	for (i = 0; i < ARRAY_SIZE(alm_xml); i++)
		if (!strcmp(annex, alm_xml[i].name))
			text = alm_xml[i].text;
	if (!text || !kgdb_hex2long(&ptr, &offset) || *ptr++ != ',' ||
	    !kgdb_hex2long(&ptr, &length))
		return;
	size = strlen(text);
	if (offset > size)
		return;
	length = min(length, (unsigned long)BUFMAX - 2);
	length = min(length, size - offset);
	out[0] = offset + length < size ? 'm' : 'l';
	memcpy(out + 1, text + offset, length);
	out[1 + length] = '\0';
}

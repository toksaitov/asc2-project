# stepi through kgdb_steps, one instruction of each kind, and over the save
# of the interrupt flag in kgdb_irqs, from a stop whose registers 6-open.gdb
# puts back.
set $s0 = $r0
set $s1 = $r1
set $s2 = $r2
set $s3 = $r3
set $s4 = $r4
set $s5 = $r5
set $s6 = $r6
set $s7 = $r7
set $s8 = $fp
set $s10 = $lr
set $s11 = $pc
set $s12 = $flags
set $k = (unsigned long)&kgdb_steps
set $sum = 0
set $i = 0
while $i < 19
  set $sum = $sum * 31 + *(unsigned int *)($k + 4 * $i)
  set $i = $i + 1
end
printf "= text %08x\n", $sum
set $pc = $k
set $r0 = 1
stepi
printf "= cmp +%d z %d\n", $pc - $k, ($flags >> 1) & 1
stepi
printf "= jne untaken +%d\n", $pc - $k
stepi
printf "= je taken +%d\n", $pc - $k
stepi
stepi
stepi
printf "= jmp r1 +%d r1 +%d\n", $pc - $k, $r1 - $k
set $lr = 0
stepi
printf "= call +%d lr +%d\n", $pc - $k, $lr - $k
stepi
printf "= ret +%d\n", $pc - $k
set $sp0 = $sp
stepi
stepi
stepi
stepi
printf "= pop ip +%d sp %d\n", $pc - $k, $sp - $sp0
set $lr = 0
stepi
printf "= call self +%d lr +%d\n", $pc - $k, $lr - $k
# GDB steps over a breakpoint only at the pc of a stop, not at one set by
# hand: the first stepi runs the breakpoint at +60 and stops on it, the
# second steps over it onto the one at +64.
set $pc = $k + 60
break *($k + 60)
break *($k + 64)
stepi
printf "= hit breakpoint +%d\n", $pc - $k
stepi
printf "= over breakpoint +%d\n", $pc - $k
delete
set $sum = 0
set $i = 0
while $i < 19
  set $sum = $sum * 31 + *(unsigned int *)($k + 4 * $i)
  set $i = $i + 1
end
printf "= text %08x\n", $sum
# The stop has interrupts on. The step over `mov flags r0` saves I as the
# stop has it, so the restore after cli sets I again, and an interrupt comes
# after the sti at +16: do_irq gets the frame with an ip past it.
set $irqs = (unsigned long)&kgdb_irqs
set $pc = $irqs
stepi
printf "= save flags +%d i %d of %d\n", $pc - $irqs, ($r0 >> 4) & 1, ($flags >> 4) & 1
stepi
printf "= cli +%d i %d\n", $pc - $irqs, ($flags >> 4) & 1
break *do_irq
set $irq_break = $bpnum
break *($irqs + 36)
continue
if $pc == (unsigned long)&do_irq
  set $irq_ip = ((unsigned long *)*(unsigned long *)$sp)[11]
  printf "= irq after sti %d\n", $irq_ip > $irqs + 16 && $irq_ip <= $irqs + 36
  delete $irq_break
  continue
end
printf "= wait end +%d\n", $pc - $irqs
delete

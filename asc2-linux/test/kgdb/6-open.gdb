# The registers of the sysrq stop back, then the stop at openat and the step
# over a user-copy load that takes a page fault.
delete
set breakpoint always-inserted off
set $r0 = $s0
set $r1 = $s1
set $r2 = $s2
set $r3 = $s3
set $r4 = $s4
set $r5 = $s5
set $r6 = $s6
set $r7 = $s7
set $fp = $s8
set $lr = $s10
set $pc = $s11
set $flags = $s12
break *sys_openat
continue
printf "= openat %d\n", $pc - (unsigned long)&sys_openat
# The backtrace reaches the trap frame of handle_int in entry.S. Its names
# are those of the debug information: SYSCALL_DEFINE4 defines
# __se_sys_openat, of which sys_openat is an alias, and do_syscall is inlined
# into do_int, which GDB shows as a frame of its own. `select-frame
# function` finds the trap frame by its function, at whatever number it has.
bt 4
select-frame function handle_int
info symbol $pc
select-frame 0
set $name = *(unsigned long *)($sp + 4)
delete
break *_copy_word_load if $r1 == $name
break *_copy_byte_load if $r1 == $name
continue
printf "= load %d cr2 %d\n", $pc - (unsigned long)&_copy_word_load, $cr2 == $name
delete
stepi
printf "= loaded %d r3 %08x cr2 %d\n", $pc - (unsigned long)&_copy_word_store, $r3, $cr2 == $name

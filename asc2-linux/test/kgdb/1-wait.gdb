# The stop at the compiled break of kgdbwait, and the resume past it to the
# stop that `open` asks for with sysrq.
set pagination off
set confirm off
set remotetimeout 60
printf "= wait %d\n", $pc - (unsigned long)&kgdb_compiled_break
continue
printf "= sysrq %d\n", $pc - (unsigned long)&kgdb_compiled_break

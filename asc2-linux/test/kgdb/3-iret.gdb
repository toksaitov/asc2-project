# A step over iret is refused with E22, and ip stays.
set $pc = $k + 68
stepi
printf "= iret +%d\n", $pc - $k

/*
 * The first instructions of a program. The kernel starts it with `sp` at
 * argc, argv and the environment; `_start_c` takes that address as its one
 * argument, on the stack, and never returns. A zero `fp` ends the chain of
 * frames for a debugger.
 */
__asm__(
".text\n"
".global " START "\n"
".type " START ",%function\n"
START ":\n"
"	li 0x0 fp\n"
"	mov sp r0\n"
"	push r0\n"
"	call " START "_c\n"
);

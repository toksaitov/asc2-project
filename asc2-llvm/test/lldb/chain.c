/*
    A function with no call frame information, as a compiler that writes
    none would leave it: session.sh builds this file without -g. LLDB finds
    the caller of `relay` by the plan that the assembly profiler makes from
    its code, with the ABI's plans behind it.
*/

int relay(int (*function)(int), int value)
{
    return function(value) + 1;
}

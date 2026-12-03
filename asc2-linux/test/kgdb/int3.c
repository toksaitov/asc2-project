/* int3: executes `int 3`, which kills it with SIGTRAP. */

int main(void)
{
    __asm__ volatile("int 0x3");
    return 0;
}

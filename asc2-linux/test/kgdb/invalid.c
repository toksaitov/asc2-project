/*
 * invalid: executes a word that is no instruction, the word of kgdb's
 * breakpoints, which kills a user program with SIGILL.
 */

int main(void)
{
    __asm__ volatile(".long 0x000000ff");
    return 0;
}

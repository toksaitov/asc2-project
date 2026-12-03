/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    Reads instruction words in hexadecimal, one on a line, and prints each
    that the CPU takes for an instruction, as `cpu_decode` of the emulator
    decides. test/asm.sh asks it for every word that llvm-objdump refuses.
*/

#include "asc.h"

int main(void)
{
    uint32_t word;
    while (scanf("%" SCNx32, &word) == 1) {
        if (cpu_decode(word) != NULL) {
            printf("%08" PRIx32 "\n", word);
        }
    }

    return 0;
}

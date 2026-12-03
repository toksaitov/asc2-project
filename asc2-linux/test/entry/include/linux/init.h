/* The kernel puts head.S first in its image; the test puts boot.s first. */

#define __HEAD .section .text

/*
 * <stdint.h> for both machines of the hunt. The programs are built hosted,
 * so the compiler's own header would look for one of a C library, which the
 * hunt has not; this one takes the compiler's freestanding definitions.
 */

#ifndef STDINT_H
#define STDINT_H

#ifdef __clang__
#include_next <stdint.h>
#else
#include <stdint-gcc.h>
#endif

#endif

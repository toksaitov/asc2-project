/* <alloca.h>: both compilers give `alloca` as a builtin. */

#ifndef ALLOCA_H
#define ALLOCA_H

#define alloca(size) __builtin_alloca(size)

#endif

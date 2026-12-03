/* <assert.h>: a failed assertion stops the program with a trap. */

#ifndef ASSERT_H
#define ASSERT_H

#define assert(e) ((e) ? (void) 0 : __builtin_trap())

#endif

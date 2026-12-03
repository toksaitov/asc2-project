/* <strings.h>: the BSD names of the functions of <string.h>. */

#ifndef STRINGS_H
#define STRINGS_H

#include <string.h>

#define bzero(ptr, size) memset((ptr), 0, (size))
#define bcopy(src, dest, size) memmove((dest), (src), (size))

int ffs(int x);
int ffsl(long x);
int ffsll(long long x);

#endif

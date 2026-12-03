/*
    The one function of the environment that asc_machine_top.sv calls: the
    module reads its settings there, since ../asc_trace.cpp, which drives
    it, has no options for them.
*/

#include <stdlib.h>

#include "Vchip__Dpi.h"

// The value of the variable `name`, or the empty string when it is not set
const char *asc_machine_getenv(const char *name)
{
    const char *value = getenv(name);

    return value != NULL ? value : "";
}

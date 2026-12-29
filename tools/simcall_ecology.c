/* ecology.c with entry points for simcall_probe.c. */
#include "../src/ecology.c"
#include "simcall.h"

unsigned call_closest_supply(unsigned home, unsigned item) { return closest_supply(home, item); }

/* combat.c with entry points for simcall_probe.c. */
#include "../src/combat.c"
#include "simcall.h"

void call_engage(unsigned site) { engage(site); }
void call_finish_victory(unsigned site) { finish_victory(site, 1); }

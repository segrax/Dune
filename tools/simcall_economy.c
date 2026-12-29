/* economy.c with entry points for simcall_probe.c. */
#include "../src/economy.c"
#include "simcall.h"

void call_decay_unused_skills(unsigned t) { decay_unused_skills(troop_at(t)); }
void call_prospect(unsigned t, unsigned site) { prospect(t, site); }

/* troops.c with entry points for simcall_probe.c. */
#include "../src/troops.c"
#include "simcall.h"

int call_depart(unsigned t, unsigned target) { return depart(t, target); }
void call_finish_march(unsigned t, unsigned site) { finish_march(t, site); }
void call_resume_suspended_orders(unsigned site) { resume_suspended_orders(site); }

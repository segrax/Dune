/* combat.c with entry points for uicall_probe.c. */
#include "../src/combat.c"
#include "uicall.h"

void ui_strike(unsigned t, unsigned site) { strike_enemy(t, site); }

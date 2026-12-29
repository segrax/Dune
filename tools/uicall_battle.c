/* battle.c with entry points for uicall_probe.c. */
#include "../src/battle.c"
#include "uicall.h"

void ui_battle_open(unsigned n, int animated)
{
    count = n;
    if (animated)
        add_timed_callback(3, TIMED_ATTACK, attack_callback);
}

unsigned ui_battle_count(void) { return count; }

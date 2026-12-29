/* danger.c with entry points for uicall_probe.c. */
#include "../src/danger.c"
#include "uicall.h"

void ui_lock_skip(uint8_t flag) { lock_skip(flag); }
int ui_flight_danger(void) { return check_flight_danger(); }
unsigned ui_choose_companion(void) { return choose_companion(); }

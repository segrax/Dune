/* ecology.c with entry points for uicall_probe.c. */
#include "../src/ecology.c"
#include "uicall.h"
#include <stddef.h>

_Static_assert(offsetof(World, gear_added) == 0x3d &&
               offsetof(Session, available_equipment) == 0x46fe - 0x46d6, "177D7 stores");

int ui_spare(unsigned t, unsigned item) { return allocate_spare_equipment(troop_at(t), item); }

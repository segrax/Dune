#include "danger.h"
#include "init.h"
#include "state.h"
#include "travel.h"
#include <stdlib.h>
#include <string.h>

/* 141CC. Patch the Skip command and its copy in the current menu. */
enum { SKIP_HANDLER=0x4ffb, DISABLED=0x40 };

static void lock_skip(uint8_t flag)
{
    ui.skip_destination.text=(uint16_t)((ui.skip_destination.text&0xff)|flag<<8);
    if (ui.active_menu[0].handler==SKIP_HANDLER)
        ui.active_menu[0].text=(uint16_t)((ui.active_menu[0].text&0xff)|flag<<8);
}

int danger_skip_locked(void)
{
    return (ui.skip_destination.text>>8&DISABLED)!=0;
}

void danger_reset(void)
{
    session.danger_timer = 0;
    lock_skip(0);
}

/* Port: installed while the display owns the travel step. */
static int (*show_companion)(unsigned);
void flight_remark_handler(int (*draw)(unsigned))
{
    show_companion=draw;
}

/* 1366F choose_companion. FFFFh when both seats are empty; otherwise
   the second seat when it is taken and bit 7 of DS:0000 is clear, else
   the first, even when the first seat is empty (FFh). */
static unsigned choose_companion(void)
{
    if (world.companions[0] == 255 && world.companions[1] == 255)
        return 0xffff;
    if (world.companions[1] != 255 && !(world.combat_cycle & 128))
        return world.companions[1];
    return world.companions[0];
}

/* 13610, 196D8. Flight remarks share the narrator's fifth list but
   use the chosen companion's portrait and voice files. */
int flight_message(unsigned event, DialogueLine *reaction)
{
    if (!reaction || (event != 3 && event != 4))
        return 0;
    memset(reaction, 0, sizeof *reaction);
    world.event = (uint8_t)event;
    unsigned actor = choose_companion();
    if (actor==0xffff) return 0; /* 13613 */
    if (show_companion && !show_companion(actor)) return -1;
    session.speaker=(uint16_t)actor; /* 196D8 */
    if (!dialogue_shared(actor, 132, reaction))
        return 0;
    ui.caption.flags=0;
    return 1; /* 13633 show_reaction_menu counts the reaction (47A7) */
}

/* 14182 check_flight_danger. Check hostile terrain only when scouting
   or flying to an occupied fort (15D36). Eight consecutive samples wrap
   the counter; the first sets event 4 for the warning (141AE) and the
   last one the defeat (141BF). Returns 2 on the warning, 3 on defeat. */
static int check_flight_danger(void)
{
    if ((world.flight & 3) != 1)
        return 0;
    const Site *target=site_at(world.travel_destination);
    int lon, row;
    if ((!world.exploration && (!target || target==&world.retired_troop_site ||
         target->type < 40 || (target->flags & 8))) ||
        !get_world_position(&lon, &row) || abs(row) > 98 || !world_map) { /* 1419B */
        danger_reset(); /* 141C5 */
        return 0;
    }
    unsigned width = 2u * latitude[abs(row)][1];
    int offset = latitude[abs(row)][0];
    unsigned tile = 0x62fc + (row < 0 ? -offset : offset) +
                    ((width*(uint16_t)lon + 32768) >> 16); /* 1B532 */
    if (tile >= world_map_size || (world_map[tile] & 48) != 48) {
        danger_reset();
        return 0;
    }
    int warning = !session.danger_timer;
    if (warning)
        world.event = 4;
    lock_skip(DISABLED);
    session.danger_timer -= 32;
    if (!session.danger_timer) {
        session.defeat = 2;
        return 3;
    }
    return warning ? 2 : 0;
}

/* 13606 and 15024 clear the event first; 13609 presents the warning. */
int danger_step(DialogueLine *reaction)
{
    world.event = session.reaction = 0;
    int result = check_flight_danger();
    if (result == 2 && reaction && flight_message(4, reaction)<0) return -1;
    return result;
}

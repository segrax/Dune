#include "archive.h"
#include "actors.h"
#include "combat.h"
#include "economy.h"
#include "ecology.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "timegame.h"
#include "troops.h"
#include <stdio.h>

/* 193DF reads its actor from AL; its callers put it in 47C4 first. */
static int talk_to(unsigned actor)
{
    session.speaker=(uint16_t)actor;
    return dialogue_begin(actor);
}

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static unsigned word(unsigned i)
{
    return (*state_address(i)) | (*state_address(i+1)) << 8;
}

static void store(unsigned i, unsigned n)
{
    (*state_address(i)) = (uint8_t)n;
    (*state_address(i+1)) = (uint8_t)(n >> 8);
}

/* Recruited defenders at their original locations. The northernmost
   eligible village is 0218h, in reach of the fort at 01C4h. */
static int setup(void)
{
    if (!game_init(42) || !state_init())
        return 0;
    for (unsigned t = 0x8aa; t < 0xfbb; t += 27)
        if ((*state_address(t+3)) == 128) {
            (*state_address(t+3)) = 4;
            (*state_address(word(t+4)+10)) &= 127;
        }
    world.stage = 60;
    (*state_address(2)) = 36;
    (*state_address(1)) = 128;
    return 1;
}

int main(void)
{
    uint16_t source;
    const unsigned defender = 0x8aa + 27*7;
    const unsigned attacker = 0x8aa + 27*26;
    const unsigned site = 0x218;
    CHECK(archive_open("data/DUNE.DAT") && setup());
    CHECK(combat_target(&source) == site && source == 0x1c4);
    world.recent_combat = 1;
    combat_check_attack();
    CHECK(!world.recent_combat && !world.enemy_attack_count);
    (*state_address(2)) = 35;
    time_advance(1);
    CHECK(world.enemy_attack_count == 1 && ((*state_address(site+10)) & 2));
    CHECK((*state_address(defender+3)) == 6 && (*state_address(defender+1)) == 27);
    CHECK((*state_address(attacker+3)) == 0x8d && word(attacker+4) == site);
    CHECK((*state_address(source+9)) == 29 && (*state_address(attacker+1)) == 28);
    combat_round((uint16_t)defender);
    CHECK((*state_address(defender+3)) == 0x26 && (*state_address(defender+26)) == 65);
    CHECK(!((*state_address(site+10)) & 2) && (*state_address(site+8)) == 0x2a);

    CHECK(setup());
    combat_check_attack();
    (*state_address(defender+21)) = 100;
    (*state_address(defender+23)) = 95;
    (*state_address(defender+25)) = 60;
    (*state_address(defender+26)) = 200;
    (*state_address(attacker+26)) = (*state_address(attacker+27+26)) = 1;
    combat_round((uint16_t)defender);
    CHECK((*state_address(defender+3)) == 4 && !(*state_address(defender+1)));
    CHECK((*state_address(site+8)) == 2 && !((*state_address(site+10)) & 2));
    CHECK(word(attacker+4) == 0xfbc && (*state_address(attacker+3)) == 0xa0);
    CHECK(setup());
    CHECK(troop_detach(defender, site));
    (*state_address(defender+4)) = 0xc4;
    (*state_address(defender+5)) = 1;
    CHECK(troop_attach(defender, source));
    troop_assign(defender, 5);
    (*state_address(defender+23)) = 64;
    (*state_address(defender+16)) &= 0xbf;
    (*state_address(2)) += 5;
    combat_scout((uint16_t)defender);
    CHECK(word(defender+12) && !((*state_address(defender+16)) & 64));
    (*state_address(2)) += 4;
    combat_scout((uint16_t)defender);
    CHECK(word(defender+14) && ((*state_address(defender+16)) & 64));
    (*state_address(defender+23)) = 0;
    combat_scout((uint16_t)defender);
    CHECK((*state_address(defender+3)) == 37 && !(*state_address(defender+25)));

    /* One in four defensive victories retains a prisoner. */
    CHECK(setup());
    combat_check_attack();
    (*state_address(0)) &= 252;
    (*state_address(defender+21)) = 100;
    (*state_address(defender+23)) = 95;
    (*state_address(defender+25)) = 60;
    (*state_address(defender+26)) = 200;
    (*state_address(attacker+26)) = (*state_address(attacker+27+26)) = 1;
    combat_round((uint16_t)defender);
    CHECK((*state_address(attacker+3)) == 0xac && !(*state_address(attacker+26)));
    world.location = (uint16_t)(site);
    store(4, 0x202);
    store(6, 0xb80);
    store(0xfe8, word(4));
    store(0xfea, word(6));
    store(0x1018, word(4));
    store(0x101a, word(6));
    actors_refresh();
    CHECK(session.captain == attacker && world.captain_morale == 80);
    DialogueLine line;
    CHECK(combat_overpower(1, &line) && line.phrase == 457 && world.captain_morale == 39);
    /* Once per companion until the actors are rebuilt (131DB clears [EE]). */
    CHECK(combat_overpower(1, &line) && line.phrase == 457 && world.captain_morale == 39);
    CHECK(combat_overpower(4, &line) && line.phrase == 456 && line.voice == 0x3fa);
    CHECK((*state_address(attacker+3)) == 0xbc && (world.actors[12].flags & 16));
    CHECK(combat_interrogate() && word(attacker+12) == source);
    CHECK(talk_to(12));
    CHECK(dialogue_next(&line) == 1 && line.phrase == 176);
    CHECK(dialogue_next(&line) == 1 && line.phrase == 178);
    CHECK(!((*state_address(source+10)) & 128));

    /* Capturing the fort frees its stores and makes workers available. */
    CHECK(setup());
    CHECK(troop_detach(defender, site));
    store(defender+4, source);
    CHECK(troop_attach(defender, source));
    (*state_address(source+10)) &= 127;
    (*state_address(0)) &= 252;
    combat_capture(source);
    CHECK(((*state_address(source+10)) & 8) && (*state_address(source+11)) == 4);
    CHECK((*state_address(attacker+3)) == 0xa0 && !((*state_address(attacker+16)) & 128));
    CHECK((*state_address(attacker+27+3)) == 0xac && (*state_address(source+9)) == 28);
    CHECK(word(attacker+54+4) == 0xfbc);
    CHECK(!(*state_address(attacker+25)) && (*state_address(source+22)) == 3);
    CHECK((*state_address(defender+16)) & 32);
    world.location = (uint16_t)(source);
    store(4, 0x2e03);
    store(6, 0x880);
    session.day_change = 1;
    (*state_address(2)) = 48;
    economy_daily_work(defender, source);
    CHECK((*state_address(source+8)) == 46);
    (*state_address(2)) = 64;
    economy_daily_work(defender, source);
    CHECK((*state_address(source+8)) == 6 && word(4) == 0x602 && !((*state_address(source+10)) & 8));
    CHECK(word(attacker+27+4) == 0xfbc);
    CHECK(!((*state_address(defender+16)) & 32) && ((*state_address(defender+19)) & 16));
    actors_refresh();
    unsigned rally = troop_for_actor(14);
    CHECK(rally && troop_select(rally));
    world.story_flags |= 16;
    /* 195E2 is a 1F7E handler: 193DF has set 47BE for the Fremen. */
    CHECK(dialogue_begin(14));
    CHECK(troop_recruit(&line) == 1);
    CHECK(troop_order(rally, 4, &line) == 1);
    CHECK(equipment_search(rally, &line) == 1);
    CHECK(((*state_address(0x8aa + 27*(rally-1) + 25)) & 32) && (*state_address(source+22)) == 3);
    economy_location(source);
    CHECK(session.available_equipment[2] == 2);
    game_shutdown();
    archive_close();
    return 0;
}

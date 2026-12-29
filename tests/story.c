#include "actors.h"
#include "archive.h"
#include "init.h"
#include "state.h"
#include "story.h"
#include "timegame.h"
#include "troops.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static void muster(unsigned last_population)
{
    world.final_assault_stage = 4;
    world.sites[2].first_troop = 1;
    world.sites[3].first_troop = world.sites[4].first_troop = 0;
    /* Index 2 (8E0) is skipped: 184A6 only sends it along its route. */
    static const uint8_t force[5] = {0, 1, 3, 4, 5};
    for (unsigned i = 0; i < 5; ++i) {
        Troop *t = &world.troops[force[i]];
        t->next = i == 4 ? 0 : (uint8_t)(force[i + 1] + 1);
        t->task = TROOP_MILITARY;
        t->location = (uint16_t)site_offset(&world.sites[2]);
        t->gear = 4;
        t->population = i == 4 ? (uint8_t)last_population : 200;
    }
}

static void snapshot(void)
{
    fwrite(&world, sizeof world, 1, stdout);
    fwrite(story_history, sizeof story_history, 1, stdout);
    fwrite(script_data, sizeof script_data, 1, stdout);
    fwrite(&session.scene, sizeof session.scene, 1, stdout);
}

/* Feed the same input state to each corresponding CD entry in check_story.py. */
static int probe(void)
{
#ifdef _WIN32
    CHECK(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
    uint16_t size = (uint16_t)conditions.size;
    CHECK(size == conditions.size);
    fwrite(&size, sizeof size, 1, stdout);
    fwrite(conditions.bytes, size, 1, stdout);
    for (unsigned stage = 1; stage <= 108; stage = stage == 1 ? 4 : stage + 4) {
        world.stage_days = 3;
        if (stage == 96)
            world.sites[1].type = 0x28;
        snapshot();
        story_step(stage);
        snapshot();
    }
    /* Restore the reminder list too. The final cure must not consume a line. */
    CHECK(state_init());
    dialogue_bootstrap();
    time_reset();
    World initial = world;
    world.stage = 92;
    world.plague_day = 0;
    world.sites[12].flags &= 127;
    world.troops[0].task = TROOP_MILITARY;
    snapshot();
    story_day();
    snapshot();
    CHECK(world.plague_count == 1);
    world.stage = 93;
    world.actors[7].mode = 128;
    world.actors[7].site = 13;
    world.present = 0;
    for (unsigned i = 0; i < 32; ++i) {
        snapshot();
        story_tick();
        snapshot();
    }
    CHECK(world.stage == 96);
    world.troop_id = 1;
    snapshot();
    story_contact(15);
    snapshot();
    for (unsigned population = 199; population <= 201; ++population) {
        muster(population);
        snapshot();
        story_contact(2);
        snapshot();
    }
    for (unsigned i = 0; i < 256; ++i) {
        world = initial;
        world.stage = 92;
        world.plague_day = 0;
        world.sites[12].flags &= 127;
        world.troops[0].task = TROOP_MILITARY;
        world.troops[0].next = 2;
        world.troops[1].next = 0;
        world.troops[1].location = world.troops[0].location;
        world.troops[1].task = (uint8_t)i;
        snapshot();
        story_day();
        snapshot();
        world.charisma = (uint8_t)i;
        world.troops[0].morale = 105;
        snapshot();
        story_raise_charisma(1);
        snapshot();
    }
    /* The first fort wins ties. A friendly assault rules it out. */
    for (unsigned i=0; i<256; ++i) {
        world = initial;
        world.stage = 96;
        world.story_flags |= 1;
        for (unsigned j=2; j<5; ++j) {
            Site *fort=&world.sites[j];
            fort->type=40;
            fort->region=1;
            fort->latitude=(int16_t)(j==2 ? (int)i-128 : 10);
            fort->flags=(uint8_t)((i>>(j-2))&8);
            fort->first_troop=0;
        }
        world.sites[5].region=8;
        world.sites[2].first_troop=1;
        world.troops[0].next=0;
        world.troops[0].task=(i&1) ? 6 : 7;
        world.troops[0].flags=(uint8_t)(i&128);
        snapshot();
        story_hide_chani();
        snapshot();
    }
    return ferror(stdout);
}

int main(int argc, char **argv)
{
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(2));
    CHECK(state_init());
    dialogue_bootstrap();
    time_reset();
    if (argc == 2 && !strcmp(argv[1], "--dos"))
        return probe();
    world.story_flags |= 1;
    world.charisma = 99;
    story_water(0);
    CHECK((world.story_flags & 8) && !session.defeat);
    story_water(1);
    CHECK(session.defeat == 3);
    session.defeat = 0;
    world.charisma = 100;
    unsigned start = game_time();
    story_water(1);
    CHECK((world.story_flags & 2) && world.event == 17 && game_time() == start + 3);
    /* Assign Gurney to the first recruit's sietch. */
    unsigned site = world.troops[0].location;
    CHECK(site_at(site) == &world.sites[12] && site_at(site)->first_troop == 1);
    site_at(site)->flags &= 127;
    world.troops[0].task = TROOP_MILITARY;
    session.gurney_site = (uint16_t)site;
    world.stage = 45;
    world.followers |= 16;
    story_economy();
    CHECK(world.stage == 45);
    world.followers &= ~16;
    story_economy();
    CHECK(world.stage == 48);

    story_step(92);
    story_day();
    CHECK(!world.plague_count);
    world.ticks += 48;
    story_day();
    CHECK(world.infected_site == site && world.plague_count == 1);
    CHECK((world.troops[0].status & 4) && world.troops[0].task == 20);
    world.stage = 93;
    world.actors[7].mode = 128;
    world.actors[7].site = 13;
    story_dismiss(7);
    CHECK(world.healing_clock == 16 && world.actors[7].room == 2);
    world.present = 128;
    story_tick();
    CHECK(world.healing_clock == 16);
    world.present = 0;
    for (unsigned i = 0; i < 30; ++i)
        story_tick();
    CHECK(world.stage == 96 && !world.plague_count && !world.infected_site);
    CHECK((world.troops[0].status & 12) == 8 && world.actors[7].room == 2 &&
          world.actors[7].type == world.sites[1].type);
    world.troop_id = 1;
    story_contact(15);
    CHECK(world.stage == 100 && world.actors[7].room == 3);
    CHECK(world.actors[7].site >= 3 && world.actors[7].site <= 70);
    CHECK(world.transmission_count && world.transmission_count <= 10);
    unsigned last = 2 * (world.transmission_count - 1);
    CHECK(world.transmissions[last] == 0x0a && world.transmissions[last + 1] == 0x2b);

    muster(199);
    story_contact(2);
    CHECK(world.final_assault_stage == 4);
    world.troops[5].population = 200;
    story_contact(2);
    CHECK(world.final_assault_stage == 5);
    story_assault();
    CHECK(world.final_assault_stage == 6 && !world.sites[2].first_troop);
    CHECK(world.troops[0].location == 0x11c);
    session.display_flags = 0;
    /* 14078 jumps to 116FC: 11771 marks the ending and 11707 runs it
       to its first 08. */
    CHECK(actors_relocate(0x3002, 0x280) == 1);
    CHECK(world.stage == 200 && session.scripted_scene &&
          story_scenes[session.scene - 1 - SCENES_START] == 8);
    archive_close();
    return 0;
}

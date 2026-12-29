#include "archive.h"
#include "dialogue.h"
#include "init.h"
#include "state.h"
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

int main(void)
{
    DialogueLine line;
    uint16_t value;
    CHECK(!talk_to(0));
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(2));
    CHECK(state_init());
    dialogue_bootstrap();
    CHECK(script_data[0x115a] == 0x80);
    CHECK(script_data[0x115e] == 0x80);
    CHECK(!dialogue_condition(0, &value));
    CHECK(!dialogue_condition(714, &value));
    for (unsigned i = 1; i <= 713; ++i)
        CHECK(dialogue_condition(i, &value));
    CHECK(dialogue_condition(1, &value) && value == 1);
    CHECK(dialogue_condition(3, &value) && value == 0);
    world.visits = 1;
    CHECK(dialogue_condition(3, &value) && value == 0xffff);
    world.present = 0x10;
    CHECK(dialogue_condition(3, &value) && value == 0);
    world.visits = 0;
    world.present = 0;

    CHECK(!talk_to(16));
    CHECK(talk_to(0));
    CHECK(dialogue_next(&line) == 1);
    CHECK(line.actor == 0 && line.bank == 1 && line.phrase == 1);
    CHECK(line.voice == 1 && line.condition == 1 && line.offset == 0x112);
    CHECK(script_data[0x112] == 0xa0);
    CHECK(dialogue_next(&line) == 1 && line.phrase == 5);
    CHECK(dialogue_next(&line) == 1 && line.phrase == 6 && line.action == 6);
    CHECK(!dialogue_next(&line));
    CHECK(talk_to(0));
    CHECK(dialogue_next(&line) == 1 && line.phrase == 5);
    CHECK(talk_to(1));
    CHECK(dialogue_next(&line) == 1);
    CHECK(line.actor == 1 && line.phrase == 54 && line.voice == 5);
    CHECK(!dialogue_next(&line));
    CHECK(world.met == 3 && world.contacted == 3);

    /* Jessica's room 2 instruction opens the palace's first hidden link. */
    world.stage = 6;
    world.last_room = 2;
    CHECK((uint8_t)world.palace_rooms[1].exits[3] == 0x8c);
    CHECK(talk_to(1));
    CHECK(dialogue_next(&line) == 1 && line.phrase == 59);
    CHECK(line.action == 12 && world.stage == 8 && (uint8_t)world.palace_rooms[1].exits[3] == 12);
    dialogue_reset();
    CHECK(script_data[0x112] == 0x20);
    CHECK(talk_to(0));
    session.next_line = 1;
    CHECK(dialogue_next(&line) == -1);
    /* Shared reports also refresh the speaker and affected place. */
    world.actors[2].flags = 0x40;
    world.actors[2].joined = 0xfffe;
    world.ticks = 2;
    world.infected_site = world.location;
    session.place = 0;
    dialogue_shared(2,132,&line);
    CHECK(world.selected_actor_flags == 0x40 && world.actor_elapsed_time == 4);
    CHECK(session.place && session.place == world.infected_site);
    game_shutdown();
    archive_close();
    return 0;
}

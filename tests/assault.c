#include "actors.h"
#include "archive.h"
#include "combat.h"
#include "finale.h"
#include "transition.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "text.h"
#include "timegame.h"
#include "travel.h"
#include "troops.h"
#include <stdio.h>

/* 193DF reads its actor from AL; its callers put it in 47C4 first. */
static int talk_to(unsigned actor)
{
    session.speaker=(uint16_t)actor;
    return dialogue_begin(actor);
}

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%d: %s failed at C2=%u, site=%u, room=%u, line=%u, defeat=%u\n", \
            __LINE__, #expr, world.final_assault_stage, world.site, world.room, line.phrase, session.defeat); \
    return 1; \
} } while (0)

static unsigned word(unsigned p)
{
    return (*state_address(p)) | (*state_address(p+1)) << 8;
}

static void store(unsigned p, unsigned v)
{
    (*state_address(p)) = (uint8_t)v;
    (*state_address(p+1)) = (uint8_t)(v >> 8);
}

static void place(unsigned actor, unsigned room, unsigned loc)
{
    store(0xfd8 + actor*16, room);
    store(0xfda + actor*16, loc);
}

static int fly(int id, DialogueLine *line)
{
    if (!travel_begin(id))
        return 0;
    for (int i = 0; i < 300; ++i) {
        int result = travel_step(line);
        if (result == 1)
            return world.site == id && !session.defeat;
        if (result < 0 || result == 3)
            return 0;
    }
    return 0;
}

/* The pages after 11707's first stop, up to 11736. */
static int scene_rest(unsigned offset, int status)
{
    int credits = 0;
    for (int i = 0; status > 0 && i < 100; ++i) {
        if (finale_credits())
            ++credits;
        /* Opcode 12's 1C108 dissolve reads no click until it ends. */
        if (finale_transition())
            finale_tick(DISSOLVE_MS);
        status = finale_next();
    }
    return status == 0 && credits == (offset == SCENES_START ? 16 : 0);
}

static int scene(unsigned offset)
{
    /* A line's action 3 has already run 11771 (1A216). */
    int status = session.scripted_scene && session.scene == offset ? 1 : start_story_scene(offset);
    if (status > 0)
        status = finale_next();
    return scene_rest(offset, status);
}

int main(void)
{
    DialogueLine line = {0};
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) &&
          state_init() && text_init());
    time_reset();
    /* Late-game fixture. Arm five military groups with the atomics
       already in the three northern forts. Leave one last fort hostile. */
    world.stage = 104;
    world.story_flags = 0x33;
    world.ticks = (uint16_t)(512);
    for (unsigned s = 0x138; s < 0x8a8; s += 28) {
        if ((*state_address(s+8)) < 40)
            continue;
        (*state_address(s+10)) &= 127;
        if (s != 0x1c4)
            combat_capture((uint16_t)s);
    }
    static const unsigned ids[] = {1,2,4,5,6};
    for (unsigned i = 0; i < 5; ++i) {
        unsigned t = 0x8aa + 27*(ids[i]-1), s = 0x138+28*(i%3);
        CHECK(troop_detach(t, word(t+4)) && troop_attach(t, s));
        store(t+4, s);
        store(t+6, word(s+2));
        store(t+8, word(s+4));
        (*state_address(t+25)) = 4;
        (*state_address(t+26)) = 200;
        troop_assign(t, 4);
    }
    world.sites[0].equipment[1] = 1;
    actors_relocate(0x2001, 0x180);
    place(2, 0x2001, 0x180);
    place(1, 0x2801, 0x380);
    place(4, 0x2801, 0x380);
    place(5, 0x2801, 0x380);
    place(7, 0x2801, 0x380);
    actors_refresh();

    CHECK(!world.final_assault_stage);
    combat_capture(0x1c4);
    CHECK(world.final_assault_stage == 1);
    time_advance(32);
    CHECK(world.sites[2].type == 0);
    CHECK(talk_to(2));
    CHECK(actor_follow(2, 1, &line) && line.phrase == 188 && world.final_assault_stage == 2);
    CHECK(!actor_follow(2, 0, &line) && line.phrase == 191);
    CHECK(fly(3, &line));
    CHECK((world.present & 0xb6) == 0xb6);
    CHECK(talk_to(2));
    CHECK(actor_follow(2, 0, &line) && line.phrase == 192 && world.final_assault_stage == 3);
    CHECK(actors_move(0, &line) == 1);
    CHECK(line.phrase == 361 && session.scene == 0x12db && session.scripted_scene);
    CHECK(scene(0x12db));
    /* Hawat has another speaking turn after the plan reaches phase 4.
       He checks the army during the scene, before a new conversation. */
    CHECK(world.final_assault_stage == 5);
    /* 11771 ran in the departure scan (13FB8), before 1405A moved
       the party, so 11736 puts the party back in the room it left. */
    CHECK(world.room == 1);
    CHECK(talk_to(2) && dialogue_next(&line) == 1 && world.final_assault_stage == 5);
    CHECK(talk_to(5));
    for (int i = 0; i < 32 && line.phrase != 431; ++i)
        CHECK(dialogue_next(&line) == 1);
    CHECK(line.phrase == 431 && line.action == 4);
    world.reply = 1;
    CHECK(dialogue_next(&line) == 1 && line.phrase == 433 && world.final_assault_stage == 6);
    for (int i = 0; i < 16 && world.final_assault_stage == 6; ++i)
        time_advance(1);
    /* 173A9 can run twice in a single 16C6F loop, when another unit
       joins the siege between the two palace combat callbacks. */
    CHECK(world.final_assault_stage >= 7);
    CHECK(word(0x8aa + 66*27 + 4) == 0xfbc);
    for (size_t i = 0; i < world_map_size; ++i)
        CHECK((world_map[i] & 0x30) != 0x30);
    CHECK(fly(2, &line));
    combat_refresh();
    CHECK(!session.defeat && !world.battle);
    CHECK(actors_move(0, &line) == 1 && world.stage == 200);
    /* 14078 ran 116FC: 11771 and 11707 up to the first 08. */
    CHECK(session.scripted_scene && story_scenes[session.scene - 1 - SCENES_START] == 8);
    CHECK(scene_rest(SCENES_START, finale_next()));
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

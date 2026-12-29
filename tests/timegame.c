#include "archive.h"
#include "combat.h"
#include "init.h"
#include "state.h"
#include "timegame.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int once, periodic;
static unsigned draws, banks[65], steps[65];

static void idle_harvester(void)
{
}

static void sky_step(unsigned bank, unsigned remaining)
{
    if (draws < 65) {
        banks[draws] = bank;
        steps[draws] = remaining;
    }
    ++draws;
}

static void self_remove(void)
{
    ++once;
    remove_timed_callback(1);
}

static void repeat(void)
{
    ++periodic;
}

/* Exercise both wait commands even when one of them is unavailable.
   Bit 7 selects a morning wait, bit 8 a partly completed sky change,
   and bit 9 the stage-20 message timer. */
static int trace(void)
{
    World initial = world;
    for (unsigned i = 0; i < 1024; ++i) {
        world = initial;
        world.ticks = world.last_time_update = (uint16_t)(0xff80 + (i & 127));
        world.stage = i & 512 ? 20 : 21;
        world.final_assault_stage = 7;
        world.current_type = 0;
        time_reset();
        runtime.ticks = 321;
        runtime.callbacks.last_tick = 321;
        runtime.message_time = 123;
        draws = 0;
        if (i & 1) /* idle harvester timer for 14D00 to remove */
            add_timed_callback(0x7fff, TIMED_HARVESTER, idle_harvester);
        time_sky_handler(sky_step);
        if (i & 256) {
            session.sky = 255;
            session.phase_pending = 1;
            time_tick(0);
            CHECK(runtime.callbacks.count == 1 + (i & 1));
            session.sky_delay = (uint8_t)(1 + (i & 63));
        }
        if (i & 128) time_wait_morning();
        else time_wait_evening();
        CHECK(draws <= 65);
        printf("%u %u %u %u %u", world.ticks, session.sky, session.sky_delay,
               runtime.message_time, runtime.callbacks.count);
        for (unsigned n = 0; n < draws; ++n)
            printf(" %u %u", banks[n], steps[n]);
        putchar('\n');
    }
    return ferror(stdout) != 0;
}

static int phase_events(void)
{
    time_reset();
    world.stage = world.final_assault_stage = 0;
    world.story_flags = 1;
    world.battle = 0;
    world.location = world.summary_site = 0x100;
    world.skill_text_ids[0] = 123;
    for (unsigned i = 0; i < 67; ++i) {
        world.troops[i].task = 0x80;
        world.troops[i].flags = 0x80;
    }
    /* 11DDA. One reminder only if all four gates allow it. */
    for (unsigned i = 0; i < 16; ++i) {
        world.ticks = world.last_time_update = 7;
        world.shipment_flags = i & 1 ? 0 : 16;
        world.followers = i & 2 ? 8 : 0;
        world.last_room = i & 4 ? 8 : 1;
        world.final_assault_stage = i & 8 ? 1 : 0;
        world.location_message_count = 0;
        time_advance(1);
        CHECK(world.location_message_count == (i == 0));
    }
    world.final_assault_stage = 0;
    world.ticks = world.last_time_update = 14;
    world.combat_cycle = 0x8002;
    world.troops[0].population = 0;
    world.troops[1].population = 200;
    world.troops[2].population = 50;
    world.troops[2].flags = 0;
    world.troops[65].population = world.troops[66].population = 199;
    time_advance(1);
    CHECK(world.combat_cycle == 5);
    CHECK(!world.troops[0].population && world.troops[1].population == 200);
    CHECK(world.troops[2].population == 50);
    CHECK(world.troops[65].population == 200 && world.troops[66].population == 199);

    /* 11B5B runs the daily pass even after the final assault suspends
       troop updates. Use a low estimate so the random allowance is zero. */
    world.final_assault_stage = 7;
    world.sites[0].type = 40;
    world.sites[0].flags = 0;
    world.sites[0].spice = 95;
    world.sites[1].type = 41;
    world.sites[1].flags = 8;
    world.sites[1].spice = 255;
    world.sites[2].type = 39;
    world.sites[2].spice = 255;
    world.sites[3].region = 255;
    world.actors[0] = (Actor){3, 40, 128, 1};
    world.actors[1] = (Actor){4, 40, 128, 1};
    world.actors[2] = (Actor){2, 39, 128, 1};
    time_advance(1);
    CHECK(world.estimated_enemy_production == 11);
    CHECK(world.actors[0].room == 3 && world.actors[1].room == 1);
    CHECK(world.actors[2].room == 1 && world.actors[2].type == 40);
    world.final_assault_stage = 0;

    /* 1507C selects capture on entry. 11C01 converts the same loss
       into military defeat when the battle was already underway. */
    world.sites[0].first_troop = 2;
    world.troops[1].next = 0;
    world.troops[1].location = world.location;
    combat_refresh();
    CHECK(session.defeat == 4 && !world.battle);
    session.defeat = 0;
    world.battle = 1;
    world.ticks = world.last_time_update = 1;
    time_advance(1);
    CHECK(session.defeat == 6 && !world.battle && !session.combat_flags);
    CHECK(world.skill_text_ids[0] == 123);
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42) && state_init());
    if (argc == 2 && !strcmp(argv[1], "--dos")) {
        int result = trace();
        game_shutdown();
        archive_close();
        return result;
    }
    time_reset();
    CHECK(game_time() == 2 && game_day() == 1 && game_sky() == 9);
    CHECK(add_timed_callback(0, 1, self_remove) && add_timed_callback(5, 2, repeat));
    ui.time_paused = 1;
    time_tick(13);
    CHECK(world.combat_cycle == (uint16_t)((42u * 0xcbd1u + 1) >> 8));
    CHECK(once == 1 && periodic == 1 && runtime.callbacks.count == 1);
    time_tick(2);
    CHECK(once == 1 && periodic == 2);
    remove_timed_callback(2);
    ui.time_paused = 0;
    time_tick(12000);
    CHECK(game_time() == 2 && periodic == 2);
    /* A pause after IRQ 0 counted the phase: 11B12 defers the pending
       11B23 until 2788 clears. */
    time_interrupt(1, 1);
    ui.time_paused = 1;
    time_tick(0);
    CHECK(game_time() == 3 && session.phase_pending && world.last_time_update != 3);
    ui.time_paused = 0;
    time_tick(0);
    CHECK(game_time() == 3 && world.last_time_update == 3 && !session.phase_pending);
    ui.time_paused = 0;
    for (unsigned i = 0; i < 15; ++i)
        time_travel_step();
    CHECK(game_phase() == 3);
    time_travel_step();
    CHECK(game_phase() == 4);
    world.shipment_flags = 16;
    world.story_flags |= 1;
    time_wait_evening();
    CHECK(game_phase() == 12 && game_sky() == 10);
    CHECK(world.location_message_count == 1 && world.location_messages[0] == 11 && world.location_messages[1] == 3);
    time_advance(1);
    CHECK(game_day() == 2 && game_phase() == 13 && world.stage_days == 0);
    world.combat_cycle = (uint16_t)((world.combat_cycle & 0xff) | 0x8000);
    world.troops[0].flags = 0x80;
    world.troops[0].population = 99;
    world.spice_stockpile = 30;
    world.previous_stockpile = 10;
    world.spice_spent_today = 5;
    time_wait_morning();
    CHECK(game_time() == 16 && game_day() == 2 && game_sky() == 12);
    CHECK(world.stage_days == 1 && session.day_change == 0xf0 && world.troops[0].population == 100);
    CHECK(world.daily_production == 25 && world.previous_stockpile == 30 && !world.spice_spent_today);
    world.ticks = 0xffff;
    time_advance(1);
    CHECK(!game_time() && game_day() == 1);

    /* Morning and evening waits preview the sky only in the first
       two phases of dawn or dusk. A pending fade is completed first. */
    world.stage = 20;
    world.final_assault_stage = 7;
    world.ticks = 0;
    time_reset();
    time_sky_handler(sky_step);
    CHECK(session.animate_sky && session.sky == 8);
    runtime.message_time = 123;
    time_wait_morning();
    CHECK(!game_time() && !draws && runtime.message_time == 123);
    time_wait_evening();
    CHECK(game_time() == 12 && draws == 1 && banks[0] == 9 && steps[0] == 0);
    CHECK(runtime.message_time == (uint16_t)(runtime.ticks-1000));
    CHECK(session.sky == 10 && session.sky_delay == 64 && runtime.callbacks.count == 1);
    time_tick(15);
    CHECK(draws == 1 && session.sky_delay == 64);
    time_tick(1);
    CHECK(draws == 2 && banks[1] == 10 && steps[1] == 64);
    time_wait_morning();
    CHECK(game_time() == 16 && draws == 65);
    for (unsigned i = 2; i < draws; ++i)
        CHECK(banks[i] == 11 && steps[i] == 65-i);
    CHECK(session.sky == 12 && session.sky_delay == 64 && runtime.callbacks.count == 1);
    time_sky_handler(NULL);
    time_tick(16);
    CHECK(!session.sky_delay && !runtime.callbacks.count && draws == 65);
    world.stage = 21;
    world.ticks = 18;
    time_sky_handler(sky_step);
    draws = 0;
    time_wait_evening();
    CHECK(!draws && game_time() == 28 && runtime.message_time == (uint16_t)runtime.ticks);
    for (unsigned i = 0; i < 64; ++i) time_tick(16);
    CHECK(draws == 64 && !session.sky_delay && !runtime.callbacks.count);
    for (unsigned i = 0; i < draws; ++i)
        CHECK(banks[i] == 14 && steps[i] == 64-i);
    time_sky_handler(NULL);
    CHECK(!phase_events());
    game_shutdown();
    archive_close();
    return 0;
}

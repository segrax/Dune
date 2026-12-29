/* Shared by sim_probe.c and simcall_probe.c: varied mid-game states and
   the state blocks that check_sim.py and check_simcall.py load into DOS. */
#ifndef SIM_STATE_H
#define SIM_STATE_H
#include "archive.h"
#include "combat.h"
#include "dialogue.h"
#include "ecology.h"
#include "init.h"
#include "state.h"
#include "timegame.h"
#include "troops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { MAP_SIZE = 0xc5f9, EPISODES = 480, PHASES = 40 };

static uint32_t lcg = 12345;
static uint8_t sent[MAP_SIZE];

static unsigned rnd(unsigned n)
{
    lcg = lcg * 1103515245u + 12345u;
    return n ? (lcg >> 8) % n : 0;
}

static void put(const void *p, size_t n)
{
    fwrite(p, 1, n, stdout);
}

static void block(void)
{
    uint16_t words[] = {
        random_masked_state(), random_word_state(), random_range_state(), ecology_seed(),
        runtime.target, runtime.origin
    };
    put(&world, sizeof world);
    put(&session, sizeof session);
    put(script_data, sizeof script_data);
    put(story_history, sizeof story_history);
    put(words, sizeof words);
    put(&runtime.callbacks, sizeof runtime.callbacks);
    putchar(ui.selected_troop);
    putchar(ui.time_paused);
    int changed = memcmp(sent, world_map, MAP_SIZE) != 0;
    putchar(changed);
    if (changed) {
        memcpy(sent, world_map, MAP_SIZE);
        put(sent, MAP_SIZE);
    }
}

static unsigned site_count(void)
{
    unsigned n = 0;
    while (n < 70 && world.sites[n].region != 0xff) ++n;
    return n;
}

/* Plausible mid-game states: recruited groups with mixed orders, stock,
   marches and the player at a site that may come under attack. */
static void scramble(unsigned episode)
{
    static const uint8_t stages[] = {
        1,4,0x10,0x14,0x18,0x20,0x28,0x2c,0x2d,0x2e,0x30,0x38,0x3c,0x40,0x44,
        0x48,0x4c,0x50,0x54,0x58,0x5c,0x60,0x64,0x68
    };
    static const uint8_t jobs[] = { 0,0,0,2,4,4,4,8,9 };
    unsigned sites = site_count();
    world.story_flags |= (uint8_t)(rnd(4) ? 1 : 0);
    world.stage = stages[episode < sizeof stages ? episode : rnd(sizeof stages)];
    world.ticks = (uint16_t)(16 * rnd(240) + rnd(16));
    world.last_time_update = world.ticks;
    world.stage_44_time = (uint16_t)rnd(world.ticks + 1u);
    world.charisma = (uint8_t)rnd(120);
    world.final_assault_stage = (uint8_t)(rnd(6) ? 0 : rnd(8));
    world.recent_combat = (uint8_t)rnd(2);
    world.spice_stockpile = (uint16_t)rnd(30000);
    world.spice_spent_today = (uint16_t)rnd(500);
    world.previous_stockpile = (uint16_t)rnd(30000);
    world.previous_production = (uint16_t)rnd(800);
    world.reminder_counter = (uint8_t[]){0,1,5,255}[rnd(4)];
    world.ecology_active = (uint8_t)rnd(2);
    world.desert_exposure = (uint8_t)rnd(40);
    world.shipment_flags = (uint8_t)(rnd(256) & (rnd(2) ? 0x10 : 0xef));
    world.merchants[0].flags ^= (uint8_t)(rnd(2) ? 8 : 0);
    world.followers ^= (uint16_t)(rnd(4) ? 0 : 0x10);
    session.animate_sky = (uint8_t)rnd(2);
    ui.selected_troop = (uint8_t)(rnd(3) ? 0 : 1 + rnd(20));
    for (unsigned i = 0; i < sites; ++i) {
        Site *s = &world.sites[i];
        s->spice = (uint8_t)rnd(256);
        s->water = (uint8_t)rnd(100);
        if (s->type < 0x20 && rnd(3) == 0) {
            s->flags |= 0x20;
            s->vegetation = (uint8_t)rnd(256);
        }
        for (unsigned j = 0; j < 7; ++j)
            s->equipment[j] = (uint8_t)rnd(4);
    }
    for (unsigned i = 0; i < 67 && world.troops[i].id; ++i) {
        Troop *t = &world.troops[i];
        t->morale = (uint8_t)rnd(101);
        t->population = (uint8_t)(1 + rnd(200));
        for (unsigned k = 0; k < 3; ++k)
            t->skill[k] = (uint8_t)rnd(100);
        t->gear = (uint8_t)rnd(256);
        t->started = (uint16_t)(world.ticks - rnd(64));
        t->last_day = (uint8_t)(world.ticks / 16 - rnd(8));
        if (t->flags & 0x80) {
            t->flags = (uint8_t)((t->flags & 0xef) | (rnd(2) ? 0x10 : 0));
            continue;
        }
        if (t->task & 0x40)
            continue;
        if (rnd(10) < 7) {
            unsigned job = i == 2 && rnd(2) ? 1 : jobs[rnd(sizeof jobs)];
            t->task = (uint8_t)(job | (rnd(8) ? 0 : 16));
            t->status = (uint8_t)(rnd(4) ? 0 : rnd(256) & 0xe4);
        }
    }
    /* Marches between known sites. Scouts and attackers head for forts,
       some of them already liberated. */
    for (unsigned k = rnd(6); k--;) {
        unsigned i = rnd(67);
        Troop *t = &world.troops[i];
        if (!t->id || (t->task & 0xc0) || (t->flags & 0x80) || i == 2)
            continue;
        unsigned target = rnd(sites), job = rnd(3);
        if (job) {
            for (unsigned n = 0; n < 8 && world.sites[target].type < 0x28; ++n)
                target = rnd(sites);
            /* 175DE parks a victorious attacker with a special task. */
            t->task = (uint8_t)((4 + job) | (job == 2 && rnd(4) == 0 ? 0x20 : 0));
            if (rnd(3) == 0)
                world.sites[target].flags ^= (uint8_t)(rnd(2) ? 8 : 0x80);
        }
        troop_depart((uint16_t)troop_offset(t), (uint16_t)site_offset(&world.sites[target]));
    }
    /* The prospector follows a route that may begin at its own site. */
    Troop *prospector = &world.troops[2];
    if (rnd(3) == 0 && !(prospector->task & 0xe0) && !(prospector->flags & 0x80)) {
        prospector->task = 1;
        for (unsigned k = 0, n = 1 + rnd(3); k < 3; ++k)
            world.prospector_route[k] = (uint16_t)(k >= n ? 0 : k == 0 && rnd(3) == 0 ?
                prospector->location : site_offset(&world.sites[rnd(sites)]));
        troop_depart(0x8e0, world.prospector_route[0]);
    }
    /* Gurney waits at a sietch during the training stages. */
    if (rnd(2)) {
        unsigned i = rnd(sites);
        if (world.sites[i].type < 0x20) {
            world.actors[4].mode = 0x80;
            world.actors[4].site = (uint8_t)(i + 1);
        }
    }
    /* Paul at a sietch with allies, so 11F64 may open a battle there. */
    if (rnd(3) == 0) {
        unsigned i = rnd(sites), target = rnd(2) ? combat_target(NULL) : 0;
        if (target)
            i = (target - 0x100) / 28;
        Site *s = &world.sites[i];
        if (s->type < 0x20) {
            world.mode = 0x80;
            world.site = (uint8_t)(i + 1);
            world.location = (uint16_t)site_offset(s);
        }
    }
}

static uint8_t sim_terrain[MAP_SIZE];

/* The tables check_sim.py and check_simcall.py load before the first state. */
static int sim_begin(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 0;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42)) return 0;
    if (world_map_size < MAP_SIZE) return 0;
    uint16_t size = (uint16_t)conditions.size;
    put(&size, 2);
    put(conditions.bytes, size);
    /* 1BF26 formats the results into the COMMAND1 phrase. */
    size_t bank_size;
    uint8_t *bank = archive_load("COMMAND1.HSQ", &bank_size);
    if (!bank || bank_size > 0xffff) return 0;
    size = (uint16_t)bank_size;
    put(&size, 2);
    put(bank, size);
    free(bank);
    put(latitude, sizeof latitude);
    put(reciprocal, sizeof reciprocal);
    memcpy(sim_terrain, world_map, MAP_SIZE);
    memset(sent, 0, sizeof sent);
    return 1;
}

/* A fresh game scrambled into episode e. */
static int sim_episode(unsigned e)
{
    if (!state_init()) return 0;
    dialogue_bootstrap();
    time_reset();
    memcpy(world_map, sim_terrain, MAP_SIZE);
    scramble(e);
    return 1;
}

#endif

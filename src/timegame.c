#include "timegame.h"
#include "dispatch.h"
#include "play.h"
#include "battle.h"
#include "harvester.h"
#include "game.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "economy.h"
#include "messages.h"
#include "combat.h"
#include "story.h"
#include "ecology.h"
#include "music.h"
#include "speech.h"

#include <string.h>

/* The native function of each runtime.callbacks entry, in the same order. */
static TimerCallback callbacks[20];
/* The si and cx 1D9D2 pushes around each call, which 1DA25 and 1DA5F
   adjust through DC66 when they run inside a callback. */
static struct { int index; unsigned remaining; } dispatch_frame;
static SkyHandler draw_sky;

uint16_t game_time(void) { return world.ticks; }
unsigned game_day(void) { return 1u + ((uint16_t)(game_time() + 3) >> 4) % 365; }
unsigned game_phase(void) { return game_time() & 15; }

/* 1395C / 1395F. A wait can preview a later sky before the clock advances. */
static unsigned sky_at(unsigned ticks)
{
    return sky_cycle[ticks & 15] + ((ticks >> 2) & 0x1c);
}

unsigned game_sky(void) { return sky_at(game_time()); }

/* 118DE / 1388D. When an outdoor scene replaces another one during a
   fade, retain the scheduled callback and retarget it if the sky changed. */
void time_sky_handler(SkyHandler render)
{
    draw_sky = render;
    session.animate_sky = render != NULL;
    if (!render) return;
    unsigned bank = game_sky();
    if (session.sky_delay) {
        if (session.sky==bank) return;                  /* 138A0 */
        session.sky_delay=48;
    }
    session.sky=(uint8_t)bank;
}

/* 1D9D2 dispatch_timed_callbacks. Every entry whose period has run out is
   called at most once per pass, even after a long frame. A zero period
   fires on every pass and leaves elapsed as it was. It begins with
   1ACE6 update_music_playlist. */
void dispatch_timed_callbacks(void)
{
    poll_music();
    TimedCallbacks *list = &runtime.callbacks;
    uint16_t delta = (uint16_t)((uint16_t)runtime.ticks - list->last_tick);
    list->last_tick = (uint16_t)runtime.ticks;
    dispatch_frame.remaining = list->count;
    for (dispatch_frame.index = 0; dispatch_frame.remaining; --dispatch_frame.remaining,
         ++dispatch_frame.index) {
        TimedCallback *entry = &list->entries[dispatch_frame.index];
        uint16_t elapsed = (uint16_t)(entry->elapsed + delta);
        if (elapsed < entry->period) {
            entry->elapsed = elapsed;
            continue;
        }
        if (entry->period)
            entry->elapsed = (uint16_t)(elapsed % entry->period);
        list->frame = 1;
        if (callbacks[dispatch_frame.index])
            callbacks[dispatch_frame.index]();
    }
    list->frame = 0;
}

/* 1DA25 add_timed_callback: bp period, si handler. A callback added from
   inside 1D9D2 is reached later in the same pass. */
int add_timed_callback(uint16_t period, uint16_t handler, TimerCallback callback)
{
    TimedCallbacks *list = &runtime.callbacks;
    if (list->count + 1 > 20)
        return 0;
    TimedCallback *entry = &list->entries[list->count];
    callbacks[list->count++] = callback;
    entry->period = period;
    entry->elapsed = 0;
    entry->handler = handler;
    if (list->frame)
        ++dispatch_frame.remaining;
    return 1;
}

/* 1DA53 clear_timed_callbacks. The sky fade counter 46D7 goes with it. */
void clear_timed_callbacks(void)
{
    runtime.callbacks.count = 0;
    session.sky_delay = 0;
}

/* 1DA5F remove_timed_callback: si handler. Only the first match goes;
   inside 1D9D2 the saved index or count is adjusted so the walk carries
   on at the entry that followed. */
void remove_timed_callback(uint16_t handler)
{
    TimedCallbacks *list = &runtime.callbacks;
    unsigned n = list->count;
    for (unsigned i = 0; i < n && i < 20; ++i) {
        if (list->entries[i].handler != handler)
            continue;
        --list->count;
        if (list->frame) {
            if ((int)i <= dispatch_frame.index)
                --dispatch_frame.index;
            else
                --dispatch_frame.remaining;
        }
        size_t left = n - i - 1;
        memmove(list->entries + i, list->entries + i + 1, left * sizeof(list->entries[0]));
        memmove(callbacks + i, callbacks + i + 1, left * sizeof(callbacks[0]));
        return;
    }
}

/* Port helper: whether a handler is in the list. */
int timed_callback_installed(uint16_t handler)
{
    for (unsigned i = 0; i < runtime.callbacks.count && i < 20; ++i)
        if (runtime.callbacks.entries[i].handler == handler)
            return 1;
    return 0;
}

/* IRQ 0 advances CE7A whatever the screen, and 1A7C2 times the lips
   against it. */
void time_callbacks_tick(unsigned ticks)
{
    time_interrupt(ticks, 0);
    dispatch_timed_callbacks();
}

/* 11D66. Actor positions must be valid for their current location type. */
static void validate_actor_rooms(void)
{
    static const uint8_t rooms[] = {
        2,2,2,2,2,3,3,3,4,4,4,4,4,4,4,4,
        5,2,2,2,2,2,3,3,4,4,4,4,4,4,4,4,
        12,1,1,1,1,1,1,1,3,3,3,3,3,3,3,3,2
    };
    for (unsigned i = 0; i < 12; ++i) {
        Actor *actor = &world.actors[i];
        if (actor->mode != 0x80 || !actor->site || actor->site > 70)
            continue;
        uint8_t type = world.sites[actor->site - 1].type;
        if (type < sizeof(rooms) && (type != actor->type || actor->room > rooms[type])) {
            actor->room = 1;
            actor->type = type;
        }
    }
}

/* 1BFE3. Divide as 16.16 fixed point before rounding to a percentage. */
static unsigned percent(unsigned cells)
{
    unsigned ratio = (cells << 16) / (0xc5f9 - 0x188 + 1);
    return (ratio * 100 + 32768) >> 16;
}

/* 11CDA. Only unliberated forts contribute to the estimate. */
static uint16_t estimate_daily_production(void)
{
    unsigned total = 0;
    for (unsigned i = 0; i < 70 && world.sites[i].region != 0xff; ++i) {
        const Site *site = &world.sites[i];
        if (site->type >= 0x28 && !(site->flags & 8))
            total += site->spice >> 3;
    }
    return (uint16_t)(total + random_range((uint16_t)(total >> 4)));
}

/* 1C02E and 1BF26 also run when the results panel opens. */
void update_statistics(void)
{
    unsigned full = 0, partial = 0, allied = 0, enemy = 0;
    uint16_t stock=(uint16_t)(world.spice_stockpile+world.spice_spent_today);
    if (stock>=world.previous_stockpile && stock-world.previous_stockpile>world.daily_production)
        world.daily_production=(uint16_t)(stock-world.previous_stockpile);
    for (size_t i = 0; i < world_map_size; ++i) {
        unsigned tile = world_map[i] & 0x30;
        if (tile == 0x30)
            ++full;
        else if (tile)
            ++partial;
    }
    world.allied_territory = (uint16_t)(1 + percent(partial));
    world.enemy_territory = (uint16_t)percent(full);
    for (unsigned i = 0; i < 67 && world.troops[i].id; ++i) {
        const Troop *t = &world.troops[i];
        if (t->task & 0x20)
            continue;
        if (t->flags & 0x80)
            enemy += t->population;
        else if (!(t->task & 0x80))
            allied += t->population;
    }
    world.allied_population = (uint16_t)allied;
    world.enemy_population = (uint16_t)enemy;

    /* 1BF26. Values and change indicators in display order. */
    const uint16_t values[] = {
        world.enemy_territory, world.allied_territory,
        world.estimated_enemy_production, world.daily_production,
        world.enemy_population, world.allied_population
    };
    for (unsigned i = 0; i < 6; ++i) {
        uint16_t value = values[i], old = world.results_values[i];
        world.results_values[i] = value;
        if (value != old || (game_time() & 0xfff0) != world.results_day_reference)
            world.results_trends[i] = (uint8_t)(value > old ? 1 : value < old ? 2 : 3);
    }
}

/* 11C46. This boundary is three phases later than the HUD day change. */
static void update_day(void)
{
    if (world.previous_stage != world.stage)
        world.stage_days = 0;
    world.previous_stage = world.stage;
    ++world.stage_days;
    validate_actor_rooms();
    story_day();
    if (world.reminder_counter && world.reminder_counter != 255)
        ++world.reminder_counter;
    uint16_t current = (uint16_t)(world.spice_spent_today + world.spice_stockpile);
    uint16_t previous = world.previous_stockpile;
    uint16_t gain = current > previous ? (uint16_t)(current - previous) : 0;
    world.spice_spent_today = 0;
    world.previous_stockpile = world.spice_stockpile;
    world.daily_production = gain;
    previous = world.previous_production;
    world.production_decrease = previous > gain ? (uint16_t)(previous - gain) : 0;
    world.production_increase = gain > previous ? (uint16_t)(gain - previous) : 0;
    world.previous_production = gain;
    world.estimated_enemy_production = estimate_daily_production();
    update_statistics();
    uint16_t bits = random_word();
    for (unsigned i = 0; i < 6 && world.merchants[i].region < 20; ++i) {
        Merchant *merchant = &world.merchants[i];
        if (!(merchant->flags & 8))
            continue;
        for (int j = 4; j >= 0; --j) {
            if (!merchant->inventory[j] && (merchant->inventory[5+j] & 0x80)) {
                bits = (uint16_t)((bits << 2) | (bits >> 14));
                merchant->inventory[j] = bits & 3;
            }
        }
    }
}

static void enqueue(unsigned code, int location, uint16_t site)
{
    if (location && !(world.story_flags & 1))
        return;
    uint8_t *count = location ? &world.location_message_count : &world.transmission_count;
    uint8_t *messages = location ? world.location_messages : world.transmissions;
    uint16_t entry[] = { (uint16_t)code, site };
    size_t stride = location ? sizeof(entry) : sizeof(entry[0]);
    if (*count > 10)
        return;
    for (unsigned i = 0; i < *count; ++i)
        if (!memcmp(messages + stride*i, entry, stride))
            return;
    if (*count == 10 && location) {
        message_remove_oldest();
    } else if (*count == 10) {
        memmove(messages, messages + stride, stride*9);
        --*count;
    }
    memcpy(messages + stride * *count, entry, stride);
    ++*count;
    if (!location) {
        ++world.unread_transmissions;
        if (world.stage >= 0x38 && world.last_room != 8)
            queue_message(0x201, 1);
    }
}

void queue_message(unsigned code, int location)
{
    enqueue(code, location, 0);
}

void time_location_message(unsigned code, uint16_t offset)
{
    enqueue(code, 1, offset);
}

static int rotate_event_bits(void)
{
    unsigned bits = world.combat_cycle;
    world.combat_cycle = (uint16_t)((bits << 1) | (bits >> 15));
    return bits >> 15;
}

/* 11D10. The loop stops at 0FA0h, before the last troop record. */
static void grow_flagged_troops(void)
{
    if (!rotate_event_bits()) return;
    for (unsigned i = 0; i < 66; ++i) {
        Troop *t = &world.troops[i];
        if ((t->flags & 0x80) && t->population && t->population < 200)
            ++t->population;
    }
}

/* 11DDA. Duncan cannot issue a reminder while following Paul or
   when the party is already at the communications console. */
static void remind_spice_shipment(void)
{
    if ((world.shipment_flags & 16) && !(world.followers & 8) &&
        world.last_room != 8 && !world.final_assault_stage)
        queue_message(0x30b, 1);
}

/* CS 1DB3 dispatches four nonempty slots. */
static void phase_events(void)
{
    switch (game_phase()) {
    case 3:
        check_spice_deadline();
        break;
    case 4:
        combat_check_attack();
        break;
    case 8:
        remind_spice_shipment();
        break;
    case 15:
        grow_flagged_troops();
        break;
    }
}

/* 13916. Rendering consumes the target palette and remaining fade steps. */
void step_sky_transition(void)
{
    if (session.animate_sky && session.sky_delay) {
        if (draw_sky) draw_sky(session.sky, session.sky_delay);
        if (--session.sky_delay) return;
    }
    session.sky_delay = 0;
    remove_timed_callback(TIMED_SKY_TRANSITION);
}

/* 138E1. Retarget an existing callback without adding a second copy. */
void update_outdoor_sky(void)
{
    if (!session.animate_sky || session.sky==game_sky()) return;
    session.sky=(uint8_t)game_sky();
    unsigned previous=session.sky_delay;
    session.sky_delay=64;
    if (!previous) add_timed_callback(16,TIMED_SKY_TRANSITION,step_sky_transition);
}

/* 11BEC. Losing a battle in progress uses the military defeat scene
   even when the last defenders leave an occupied fort. */
static void refresh_battle(int display)
{
    if (!world.battle) return;
    combat_refresh();
    if (session.defeat)
        session.defeat = 6;
    if (!world.battle) {
        /* Port: offscreen playback can still present this engagement
           after combat_battle has finished simulating the twenty flashes. */
        if (display || timed_callback_installed(TIMED_ATTACK)) battle_close();
        session.combat_flags |= 1;
    }
}

/* 11B8D. Both the economy phase and the final player attack wait
   resume here. Do not rerun production or consume another phase. */
int finish_battle_update(int display)
{
    int status=0;
    refresh_battle(display);
    if (!session.defeat) {                         /* 11B90 */
        if (session.map_changes && display && redraw_changed_map() < 0)
            status = -1;
        if (world.location && display) {           /* 11BA1 */
            if ((int8_t)session.combat_flags < 0) {
                session.combat_flags = 0;          /* 11BD2 */
                if (world.current_view & 128) {
                    if (redraw_changed_map() < 0) status = -1;
                } else if (!session.fast_forward) {
                    unwind_menus_without_transition();
                    if (!redraw_after_wait()) status = -1; /* 11BE6 */
                }
            } else if (session.combat_flags && !(world.current_view & 128) &&
                       !session.fast_forward) {    /* 11BB8 */
                session.combat_flags = 0;
                battle_close();
                if (!enter_location()) status = -1; /* 11BCF */
            }
        }
    }
    session.combat_flags=0;
    return status<0 ? -1 : DISPATCH_REDRAW;
}

/* 11B23 */
int run_pending_time_update(int display)
{
    if (!session.phase_pending)
        return 0;
    int status = 0;
    session.phase_pending = 0;
    if ((int8_t)--world.desert_exposure < 16)
        world.desert_exposure = world.desert_warning = 0;
    if (display)
        status = hud_refresh_clock(page,palette); /* 11B40 */
    update_outdoor_sky();
    session.day_change = (uint8_t)((world.last_time_update & 0xf0) - (game_time() & 0xf0));
    world.last_time_update = game_time();
    if (session.day_change)
        update_day();
    if (world.final_assault_stage < 7) {
        story_tick();
        uint16_t skill = world.skill_text_ids[0];
        uint16_t selected = world.summary_site;
        economy_update();
        ecology_day();
        phase_events();
        if (display && refresh_map_or_globe_after_phase() < 0) /* 11B82 */
            status = -1;
        economy_location(selected);
        world.skill_text_ids[0] = skill;
        if (finish_battle_update(display)<0) status=-1;
    }
    session.combat_flags = 0;                          /* 11BB2 */
    return status < 0 ? -1 : DISPATCH_REDRAW;
}

/* 1B2B9 pause_game_time. One byte, shared by scenes and menus. */
void pause_game_time(void)
{
    ++ui.time_paused;
}

/* 1B2BE reset_game_pause. Unlike 1B2B3 discard every nesting level. */
void reset_game_pause(void)
{
    ui.time_paused=0;
}

void time_reset(void)
{
    ecology_reset();
    reset_game_pause(); /* 10034 resumes play after the initial save. */
    session.phase_remaining = phase_duration;
    session.phase_pending = 0;
    session.sky_delay = 0;
    time_sky_handler(NULL);
    runtime.callbacks.last_tick = (uint16_t)runtime.ticks;
    clear_timed_callbacks();
}

/* IRQ 0 at 1EF6A: CE7A, and the phase countdown unless 2A pauses the
   clock. It runs whatever the main loop is doing; the window calls it with
   the 5 ms ticks that have elapsed. PHASE is 0 on the screens whose game
   clock the port does not run (CE7A only, as time_callbacks_tick). */
void time_interrupt(unsigned ticks, int phase)
{
    if ((int8_t)runtime.paused > 0)
        return;
    runtime.ticks += ticks;
    speech_device_ticks(ticks);   /* Port: the model sound card's DMA */
    if (!phase || ui.time_paused)
        return;
    unsigned remaining = session.phase_remaining;
    while (ticks > remaining) {
        ticks -= remaining + 1;
        remaining = phase_duration;
        ++world.ticks;
        ++session.phase_pending;
    }
    session.phase_remaining = (uint16_t)(remaining - ticks);
}

/* Port helper for the tests and the screens the window still drives
   outside game_event_loop: the IRQ for TICKS and the clock of one 1D815
   pass, 1D831 (46D9), 1D83B, 1D83E and 1D84B. The loop itself runs these
   in dispatch.c game_event_loop. */
void time_tick(unsigned ticks)
{
    time_interrupt(ticks, 1);
    if (!session.defeat)
        poll_game_clock(0);
    dispatch_timed_callbacks();
    world.combat_cycle = random_word();
}

/* 10FD9. Port: only a visible wait owns the clock and map pages. */
static void advance_phases(unsigned slots,int display)
{
    session.fast_forward = 1;
    reset_game_pause();
    while (slots--) {
        session.phase_remaining = phase_duration;
        if (session.phase_pending)                     /* 10FEC */
            run_pending_time_update(display);
        ++world.ticks;
        session.phase_pending = 1;
        run_pending_time_update(display);
    }
    session.fast_forward = 0;
}

void time_advance(unsigned slots)
{
    advance_phases(slots,0);
}

void time_travel_step(void)
{
    ++session.flight_progress;
    if (!(session.flight_progress & 15))
        time_advance(1);
}

/* 10FB2. Direct application when the sky is steady, otherwise the
   outstanding fade steps move toward this bank instead. */
static void preview_sky(void)
{
    session.sky = (uint8_t)sky_at(game_time()+2);
    if (!session.sky_delay && draw_sky)
        draw_sky(session.sky, 0);
}

/* 10F84, 10F95. The Emperor's delay depends on the stage on entry,
   even when advancing time changes the story. */
int wait_until(unsigned phase, int display)
{
    unsigned current = game_phase();
    if (phase == 12) {
        if (current >= 12) return 0; /* 10F51 */
        if (current < 2) preview_sky();
    } else {
        if (current < 11) return 0;  /* 10F70 */
        if (current < 13) preview_sky();
    }
    int emperor = world.stage == 0x14;
    while (session.sky_delay) /* 1390A */
        step_sky_transition();
    harvester_close(); /* 10F99 */
    reset_game_pause();
    advance_phases(phase - current,display);
    int ok = 1;
    if (display)
        ok = redraw_after_wait(); /* 10FA7 */
    else if (!session.defeat) /* Port: 118B1 without a display. */
        runtime.message_time = (uint16_t)runtime.ticks;
    if (emperor) {
        runtime.message_time -= 1000; /* 10F8E */
    }
    return ok;
}

/* Port: clock-only callers omit the 1189A presentation. */
void time_wait_evening(void)
{
    wait_until(12,0);
}

void time_wait_morning(void)
{
    wait_until(16,0);
}

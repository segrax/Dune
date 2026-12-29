/* Direct calls for check_dialoguecall.py: the chief's order
   routines 16A33, 16A35, 16A83, 16A87, 17BB9, 182DA and 19584 on
   constructed troops and prisoners. check_dialoguecall.py points
   the dialogue engine entries 196F1, 1970B, 19EFD and 1A1E2 and the menu
   entries 1D2E2 and 18770 at recording stubs; the recorder below replaces
   order_engine and logs the same records from troops.c and combat.c.
   1A0F1 runs against dialogue.c's check_phrase_balloon_override, its
   1A104 tail jump to 18C8A erase_previous_phrase recorded on both sides.
   The records follow check_simcall.py's protocol. */
#include "sim_state.h"
#define erase_previous_phrase record_erase
#include "../src/dialogue.c"
#undef erase_previous_phrase
#include "combat.h"
#include "map.h"
#include "text.h"
#include "troops.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 24, CASES = 8,
       /* DS:F600 nonzero when 196F1 finds a line, F601 the reply it puts
          in 47A5, F604 nonzero when 1970B finds a line. F60E the log size
          and F610 the log: per call {k, 0, AX, 0}, k 1 196F1, 2 19EFD,
          3 1A1E2, 4 1970B, 5 1D2E2, 6 18770, 7 18C8A. */
       RESULTS = 0x2f600, LOG = 0x2f60e, LOG_SIZE = 2 + 6 * 8 };

static uint8_t results[6];
static uint8_t log_bytes[LOG_SIZE];

static void record(unsigned k, unsigned ax)
{
    unsigned n = log_bytes[0] | log_bytes[1] << 8;
    if (n + 6 > LOG_SIZE - 2)
        exit(1);
    uint8_t *r = log_bytes + 2 + n;
    r[0] = (uint8_t)k, r[2] = (uint8_t)ax, r[3] = (uint8_t)(ax >> 8);
    n += 6;
    log_bytes[0] = (uint8_t)n, log_bytes[1] = (uint8_t)(n >> 8);
}

static int record_actor_event(unsigned ax, DialogueLine *line)
{
    (void)line;
    record(1, ax);
    session.response = results[1];
    return results[0] != 0;
}
static int record_event_line(unsigned ax, DialogueLine *line)
{
    (void)line;
    record(4, ax);
    return results[4] != 0;
}
static void record_voice(const DialogueLine *line) { (void)line; record(2, 0); }
static int record_reply(void) { record(3, 0); return session.response == 0xff; }
static void record_close(void) { record(5, 0); }
void record_erase(unsigned char *target) { (void)target; record(7, 0); }
static void record_restore(void) { record(6, 0); }
static const OrderEngine recorder = { record_actor_event, record_event_line, record_voice,
                                      record_reply, record_close, record_restore };

static unsigned any_troop(void)
{
    for (unsigned n = 0; n < 32; ++n) {
        unsigned i = rnd(67);
        if (world.troops[i].id && site_at(world.troops[i].location) &&
            site_at(world.troops[i].location) != &world.retired_troop_site)
            return troop_offset(&world.troops[i]);
    }
    return 0;
}

static unsigned any_site(void)
{
    return site_offset(&world.sites[rnd(site_count())]);
}

/* A troop with a mixed task, gear, terrain and status word. */
static Troop *construct_troop(unsigned t)
{
    Troop *unit = troop_at(t);
    unit->task = (uint8_t)(rnd(16) | (rnd(4) ? 0 : rnd(4) << 4));
    unit->gear = (uint8_t)rnd(256);
    unit->terrain = (uint8_t)rnd(256);
    unit->status = (uint8_t)rnd(256);
    unit->flags = (uint8_t)rnd(256);
    unit->progress = (uint8_t)rnd(256);
    return unit;
}

static void construct_results(void)
{
    results[0] = (uint8_t)(rnd(3) != 0);
    results[1] = (uint8_t)(rnd(2) ? 0xff : rnd(8));
    results[4] = (uint8_t)(rnd(3) != 0);
    memset(log_bytes, 0, sizeof log_bytes);
}

static void call(uint32_t entry, unsigned n, const Reg *more)
{
    static const uint8_t zero[LOG_SIZE] = { 0 };
    Reg regs[8] = { { DATA, sizeof results, 0, results, RESULTS },
                    { DATA, LOG_SIZE, 0, zero, LOG } };
    memcpy(regs + 2, more, n * sizeof *more);
    begin(entry, 2 + n, regs);
}

static void finish(unsigned n, const Reg *more)
{
    Reg checks[4] = { { DATA, LOG_SIZE, 0, log_bytes, LOG } };
    memcpy(checks + 1, more, n * sizeof *more);
    end(1 + n, checks);
}

/* 16A33, 16A35 (AL variant), 16A83 and 16A87 on the troop 168EB selects
   on the detail map: 1954 with 46EB bit 80h. */
static void order_case(unsigned kind)
{
    static const uint32_t entry[] = { 0x16a33, 0x16a35, 0x16a83, 0x16a87 };
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = construct_troop(t);
    unsigned variant = 1 + rnd(3);
    construct_results();
    ui.selected_troop = unit->id;
    uint8_t view = session.display_flags;
    session.display_flags |= 0x80;
    call(entry[kind], 1, (Reg[]){ { AX, (uint16_t)variant, 0 } });
    DialogueLine line;
    if (kind == 0)
        request_supply_trip(t, &line);
    else if (kind == 1)
        request_specialist_task(t, variant, &line);
    else if (kind == 2)
        request_military(t, &line);
    else
        request_ecology(t, &line);
    finish(0, NULL);
    session.display_flags = view;
}

/* 17BB9: SI troop, AL event, with and without the map's 46EB bit 80h. */
static void chief_case(void)
{
    static const uint8_t events[] = { 10, 11, 16 };
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = construct_troop(t);
    unsigned event = rnd(4) ? events[rnd(3)] : rnd(256);
    construct_results();
    uint8_t view = session.display_flags;
    session.display_flags = (uint8_t)(view ^ (rnd(2) ? 0x80 : 0));
    session.next_line = (uint16_t)rnd(65536);
    call(0x17bb9, 2, (Reg[]){ { AX, (uint16_t)event, 0 }, { SI, (uint16_t)t, 0 } });
    DialogueLine line;
    chief_event(unit->id, event, &line);
    finish(0, NULL);
    session.display_flags = view;
}

/* 182DA: SI troop, DI destination (its own site for event 16, also for
   troop 8E0); ZF for the FFh reply. */
static void move_case(void)
{
    unsigned t = rnd(4) == 0 && world.troops[2].id ? 0x8e0 : any_troop();
    if (!t)
        return;
    Troop *unit = construct_troop(t);
    unsigned target = rnd(2) ? unit->location : any_site();
    construct_results();
    uint8_t view = session.display_flags;
    session.display_flags = (uint8_t)(view ^ (rnd(2) ? 0x80 : 0));
    /* 182FA 19F82: the small font before, with its glyph routine 2518
       and width table 47A0, and a mixed DBE4. */
    text_colours = (uint16_t)rnd(65536);
    draw_character = draw_small_character;
    session.reserved_47a0[0] = 0x6c, session.reserved_47a0[1] = 0xcf;
    call(0x182da, 4, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)target, 0 },
        { MEM, text_colours, 0xdbe4 }, { MEM, 0xd12f, 0x2518 } });
    DialogueLine line;
    int approved = validate_troop_move(t, target, &line);
    unsigned small = draw_character == draw_small_character;
    session.reserved_47a0[0] = small ? 0x6c : 0xec, session.reserved_47a0[1] = (uint8_t)(0xcf - !small);
    finish(3, (Reg[]){ { ZF, (uint16_t)(approved == 1), 1 }, { MEM, text_colours, 0xdbe4 },
        { MEM, small ? 0xd12f : 0xd096, 0x2518 } });
    session.display_flags = view;
}

/* 19584: the speaker's actor record at 47A2, the captain's troop at 4768,
   the captain bits EE and morale ED. */
static void overpower_case(void)
{
    unsigned t = any_troop(), actor = rnd(16);
    if (!t)
        return;
    Troop *unit = construct_troop(t);
    unit->morale = (uint8_t)rnd(256);
    world.actors[actor].id = (uint8_t)(rnd(8) ? actor : rnd(16));
    session.actor_offset = (uint16_t)((const uint8_t *)&world.actors[actor] -
                                      (const uint8_t *)&world);
    session.captain = (uint16_t)t;
    world.captain_progress = (uint16_t)(rnd(2) ? rnd(65536) : 0);
    world.captain_morale = (uint8_t)rnd(256);
    session.shared_voice = (uint8_t)rnd(3);
    construct_results();
    call(0x19584, 0, NULL);
    DialogueLine line;
    int found = overpower_prisoner(&line);
    finish(1, (Reg[]){ { CF, (uint16_t)(found != 1), 1 } });
}

/* 1A0F1 on a line record at DS:F680 with SI, the mode 28E7 mostly
   2 (no subtitles) and the third byte's 10h bit varied. */
static void balloon_case(void)
{
    uint8_t line[3] = { (uint8_t)rnd(256), (uint8_t)rnd(256), (uint8_t)rnd(256) };
    uint8_t mode = (uint8_t)(rnd(3) ? MIXER_NO_SUBTITLES : rnd(4)), saved = ui.captions;
    ui.captions = mode;
    construct_results();
    call(0x1a0f1, 3, (Reg[]){ { SI, 0xf680, 0 }, { DATA, 3, 0, line, 0x2f680 },
        { DATA, 1, 0, &mode, 0x228e7 } });
    check_phrase_balloon_override(line);
    uint8_t after = ui.captions;
    ui.captions = saved;
    finish(1, (Reg[]){ { DATA, 1, 0, &after, 0x228e7 } });
}

static void dialogue_case(unsigned k)
{
    if (k == 7) {
        balloon_case();
        return;
    }
    if (k < 4)
        order_case(k);
    else if (k == 4)
        chief_case();
    else if (k == 5)
        move_case();
    else
        overpower_case();
}

int main(void)
{
    if (!sim_begin())
        return 1;
    size_t n = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    if (!regions || n != MAP_SIZE)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    free(regions);
    OrderEngine engine = order_engine;
    order_engine = recorder;
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        time_advance(1 + rnd(24));
        for (unsigned k = 0; k < 6 * CASES; ++k)
            dialogue_case(k % CASES);
    }
    order_engine = engine;
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

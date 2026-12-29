/* Direct calls for check_uicall.py: the routines the dialogue and the
   detail map reach, called with constructed states. The marker cases open
   the detail map (46EB bit 7) with a marker table at A5C0 and a moving
   sprite list at 3CBE, which the records preload and compare in the DOS
   layout. The records follow check_simcall.py's protocol. */
#include "sim_state.h"
#include "battle.h"
#include "danger.h"
#include "tables.h"
#include "travel.h"
#include "troops.h"
#include "uicall.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 60, ENTRY = 0x11, LIST = 0x23cbe, FOCUS = 0x4752 - 0x473f };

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

/* 141CC: AL lock flag. */
static void lock_case(void)
{
    uint8_t flag = rnd(2) ? 0x40 : 0;
    ui.skip_destination.text = (uint16_t)rnd(65536);
    ui.active_menu[0].text = (uint16_t)rnd(65536);
    ui.active_menu[0].handler = rnd(2) ? 0x4ffb : (uint16_t)rnd(65536);
    begin(0x141cc, 3, (Reg[]){ { AX, flag, 0 },
        { DATA, 4, 0, (const uint8_t *)&ui.skip_destination, 0x221fc },
        { DATA, 4, 0, (const uint8_t *)&ui.active_menu[0], 0x21f10 } });
    ui_lock_skip(flag);
    end(2, (Reg[]){ { DATA, 4, 0, (const uint8_t *)&ui.skip_destination, 0x221fc },
        { DATA, 4, 0, (const uint8_t *)&ui.active_menu[0], 0x21f10 } });
}

static int danger_tile(void)
{
    int lon, row;
    if (!get_world_position(&lon, &row) || abs(row) > 98)
        return 0;
    int offset = latitude[abs(row)][0];
    unsigned tile = 0x62fc + (row < 0 ? -offset : offset) +
                    ((2u * latitude[abs(row)][1] * (uint16_t)lon + 32768) >> 16);
    return tile < world_map_size && (world_map[tile] & 48) == 48;
}

/* 14182: the flight danger sample. */
static void danger_case(void)
{
    world.flight = (uint8_t)(rnd(4) ? (world.flight & ~3) | 1 : rnd(256));
    world.exploration = (uint8_t)rnd(2);
    world.travel_destination = (uint16_t)any_site();
    Site *target = site_at(world.travel_destination);
    if (rnd(2))
        target->flags ^= 8;
    world.location = (uint16_t)any_site();
    for (unsigned n = 0; n < 16; ++n) {
        world.mode = rnd(6) ? (uint8_t)(rnd(197) - 98) : 0x80;
        world.longitude = (uint16_t)rnd(65536);
        if (danger_tile() || !rnd(3))
            break;
    }
    session.danger_timer = (uint8_t)(32 * rnd(8));
    world.event = (uint8_t)rnd(8);
    ui.skip_destination.text = (uint16_t)rnd(65536);
    ui.active_menu[0].handler = rnd(2) ? 0x4ffb : (uint16_t)rnd(65536);
    begin(0x14182, 2, (Reg[]){
        { DATA, 4, 0, (const uint8_t *)&ui.skip_destination, 0x221fc },
        { DATA, 4, 0, (const uint8_t *)&ui.active_menu[0], 0x21f10 } });
    ui_flight_danger();
    end(2, (Reg[]){ { DATA, 4, 0, (const uint8_t *)&ui.skip_destination, 0x221fc },
        { DATA, 4, 0, (const uint8_t *)&ui.active_menu[0], 0x21f10 } });
}

/* 1366F: AX the speaking companion, ZF when it is zero. */
static void companion_case(void)
{
    for (unsigned i = 0; i < 2; ++i)
        world.companions[i] = (uint8_t)(rnd(3) ? rnd(16) : 255);
    world.combat_cycle = (uint16_t)rnd(65536);
    begin(0x1366f, 0, NULL);
    unsigned actor = ui_choose_companion();
    end(2, (Reg[]){ { AX, (uint16_t)actor, 0xffff }, { ZF, actor == 0, 1 } });
}

/* 166CE: SI troop whose recruitment request was accepted. */
static void recruit_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    unit->task ^= (uint8_t)(rnd(2) ? 0x80 : 0);
    if (rnd(3))
        unit->flags &= 0x7f;
    world.troops_recruited = (uint8_t)(world.recruitment_threshold - rnd(3));
    if (rnd(2))
        site_at(unit->location)->discovery = 0;
    begin(0x166ce, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    recruit_troop(t);
    end(0, NULL);
}

/* 177D7: BX item for the selected troop (168EB on the detail map);
   CF when no spare is left. */
static void spare_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    Site *site = site_at(unit->location);
    unsigned item = rnd(7);
    unit->gear = (uint8_t)rnd(256);
    for (unsigned j = 0; j < 7; ++j)
        site->equipment[j] = (uint8_t)rnd(4);
    if (rnd(2))
        world.last_site = unit->location;
    ui.selected_troop = unit->id;
    uint8_t view = session.display_flags;
    session.display_flags |= 0x80;
    begin(0x177d7, 1, (Reg[]){ { BX, (uint16_t)item, 0 } });
    int ok = ui_spare(t, item);
    end(1, (Reg[]){ { CF, !ok, 1 } });
    session.display_flags = view;
}

/* 10B21: closing the attack with the count at 3CBE. */
static void close_case(void)
{
    static const uint8_t other = 0x2b, sheet = 0x25;
    ui.opening = (uint8_t)(rnd(3) == 0);
    world.current_view ^= (uint8_t)(rnd(2) ? 0x80 : 0);
    ui_battle_open(rnd(12), rnd(2));
    uint16_t count = (uint16_t)ui_battle_count();
    begin(0x10b21, 5, (Reg[]){ { MEM, 0xf500, 0x3999 }, { MEM, 0x1000, 0x399b },
        { DATA, 2, 0, (const uint8_t *)&count, LIST },
        { DATA, 1, 0, &ui.opening, 0x2227d },
        { DATA, 1, 0, &other, 0x1c13c } });
    battle_close();
    count = (uint16_t)ui_battle_count();
    end(2, (Reg[]){ { DATA, 2, 0, (const uint8_t *)&count, LIST },
        { DATA, 1, 0, &sheet, 0x1c13c } });
    ui_battle_open(0, 0);
}

/* The detail map around a point: markers for most sites and sprites
   for a few troops, those at site first, one perhaps as the focus. */
static uint8_t list[2 + ENTRY * 200], table[6 * 141];
static size_t list_size, table_size;
static uint8_t saved_view;
static uint16_t centre[2];

static void set_focus(void)
{
    uint16_t entry = ui_focus_entry();
    memcpy(session.reserved_473f + FOCUS, &entry, 2);
    memset(session.reserved_473f + FOCUS + 2, 0, 2);
}

static void open_map(uint16_t lon, int lat, unsigned site)
{
    saved_view = session.display_flags;
    session.display_flags |= 0x80;
    centre[0] = lon;
    centre[1] = (uint16_t)lat;
    ui_map_open(lon, (int16_t)lat);
    unsigned n = 0, sites = site_count();
    for (unsigned i = 0; i < sites; ++i)
        if (rnd(5) || site_offset(&world.sites[i]) == site)
            ui_set_marker(n++, site_offset(&world.sites[i]), (int)rnd(340) - 10, rnd(160),
                          rnd(4) ? 0x80 | rnd(128) : rnd(128));
    table_size = ui_markers(table);
    int focus = rnd(2);
    if (site)
        for (unsigned id = site_at(site)->first_troop, k = 0; id && id <= 67 && k < 67; ++k) {
            if (rnd(4))
                ui_add_sprite(id, (int)rnd(320), (int)rnd(152), 0);
            if (!rnd(6))
                ui_add_sprite(id, (int)rnd(320), (int)rnd(152), focus && !(focus = 0));
            id = world.troops[id - 1].next;
        }
    for (unsigned k = rnd(8); k--;) {
        unsigned t = any_troop();
        if (t)
            ui_add_sprite(troop_at(t)->id, (int)rnd(340) - 10, (int)rnd(160),
                          focus && !rnd(3) && !(focus = 0));
    }
    set_focus();
    list_size = ui_sprite_list(list, 1);
}

static void map_begin(uint32_t entry, unsigned t, unsigned site)
{
    static int sent_sheet;
    size_t n;
    const uint8_t *art = ui_onmap(&n);
    Reg regs[] = { { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 },
        { MEM, 0x25, 0x2784 }, { MEM, (uint16_t)(art[0] | art[1] << 8), 0xdbb0 },
        { MEM, 0x8000, 0xdbb2 }, { MEM, centre[0], 0x197c }, { MEM, centre[1], 0x197e },
        { MEM, 160, 0xdcf6 }, { MEM, 76, 0xdcf8 },
        { DATA, (uint16_t)table_size, 0, table, 0x2a5c0 },
        { DATA, (uint16_t)list_size, 0, list, LIST },
        { DATA, (uint16_t)n, 0, art, 0x80000 } };
    begin(entry, sent_sheet ? 11 : 12, regs);
    sent_sheet = 1;
}

static void map_end(void)
{
    set_focus();
    list_size = ui_sprite_list(list, 0);
    end(1, (Reg[]){ { DATA, (uint16_t)list_size, 0, list, LIST } });
    ui_map_close();
    session.display_flags = saved_view;
    memset(session.reserved_473f + FOCUS, 0, 4);
}

/* 166B1: SI troop retired from DI site. */
static void retire_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    unsigned site = unit->location;
    const Site *s = site_at(site);
    open_map(s->longitude, (int16_t)s->latitude, site);
    map_begin(0x166b1, t, site);
    troop_retire(t, site);
    map_end();
}

/* 173EF: SI troop striking the hostile troops at DI site. Weak hostiles
   fall, and 17581 removes their markers. */
static void strike_case(void)
{
    unsigned t = 0, site = 0, others = 0;
    for (unsigned n = 0; n < 32 && others < 1; ++n) {
        t = any_troop();
        if (!t)
            return;
        site = troop_at(t)->location;
        others = 0;
        for (unsigned id = site_at(site)->first_troop, k = 0; id && id <= 67 && k < 67; ++k) {
            others += &world.troops[id - 1] != troop_at(t);
            id = world.troops[id - 1].next;
        }
    }
    if (!others)
        return;
    Troop *unit = troop_at(t);
    unit->flags &= 0x7f;
    for (unsigned id = site_at(site)->first_troop, k = 0; id && id <= 67 && k < 67; ++k) {
        Troop *p = &world.troops[id - 1];
        if (p != unit && rnd(4)) {
            p->flags |= 0x80;
            p->population = (uint8_t)(1 + rnd(rnd(2) ? 4 : 60));
        }
        id = p->next;
    }
    const Site *s = site_at(site);
    open_map(s->longitude, (int16_t)s->latitude, site);
    map_begin(0x173ef, t, site);
    ui_strike(t, site);
    map_end();
}

/* 18308: SI marching troop near the centre; 18326 moves, removes or
   spawns its marker. */
static void step_case(void)
{
    unsigned t = 0;
    for (unsigned n = 0; n < 16 && !t; ++n) {
        unsigned c = any_troop();
        if (c && (troop_at(c)->task & 0x40))
            t = c;
    }
    if (!t) {
        t = any_troop();
        if (!t || (troop_at(t)->flags & 0x80) || t == 0x8e0)
            return;
        troop_at(t)->task = (uint8_t)(troop_at(t)->task & 0x2f);
        if (!troop_depart((uint16_t)t, (uint16_t)any_site()) || !(troop_at(t)->task & 0x40))
            return;
    }
    Troop *unit = troop_at(t);
    if (rnd(2))
        unit->gear ^= 0x40;
    world.combat_cycle = (uint16_t)rnd(65536);
    int lat = (int16_t)unit->latitude + (int)rnd(41) - 20;
    if (lat < -98) lat = -98;
    if (lat > 98) lat = 98;
    open_map((uint16_t)(unit->longitude + rnd(rnd(4) ? 8000 : 65536) - 4000), lat, 0);
    if (rnd(3))
        ui_add_sprite(unit->id, (int)rnd(320), (int)rnd(152), 0);
    list_size = ui_sprite_list(list, 1);
    map_begin(0x18308, t, 0);
    troop_step(unit->id);
    map_end();
}

int main(void)
{
    static void (*const cases[])(void) = {
        lock_case, danger_case, companion_case, recruit_case, spare_case, close_case,
        retire_case, strike_case, step_case
    };
    if (!sim_begin())
        return 1;
    size_t n = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    size_t art_size;
    if (!regions || n != MAP_SIZE || !ui_onmap(&art_size) || art_size > 0xffff)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    free(regions);
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        time_advance(1 + rnd(24));
        for (unsigned k = 0; k < 2 * sizeof cases / sizeof cases[0]; ++k)
            cases[k % (sizeof cases / sizeof cases[0])]();
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

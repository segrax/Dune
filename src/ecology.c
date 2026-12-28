#include "ecology.h"
#include "economy.h"
#include "init.h"
#include "state.h"
#include "troops.h"
#include "map.h"

#include <stdlib.h>
#include <string.h>

static uint16_t terrain_seed = 1; /* CS:65B4 */

uint16_t ecology_seed(void)
{
    return terrain_seed;
}

void ecology_reset(void)
{
    terrain_seed = 1;
}

/* 163F0, 165B6. Visit 70 columns of the terrain on each new day. */
void ecology_day(void)
{
    if (!world_map || !session.day_change)
        return;
    for (unsigned i = 0; i < 70; ++i) {
        Site *place = &world.sites[i];
        unsigned tile = place->tile;
        if (!(place->flags & 0x20) || place->vegetation >= 250 || !tile || tile+4 >= world_map_size)
            continue;
        unsigned count = 0;
        for (unsigned j = tile-1; j <= tile+4; ++j)
            count += (world_map[j] & 0x30) == 0x10;
        unsigned value = place->vegetation + (count >> 1) + 1;
        place->vegetation = (uint8_t)(value < 250 ? value : 250);
    }
    int changed = 0;
    for (unsigned j = 0; j < 70; ++j) {
        terrain_seed = (uint16_t)((terrain_seed >> 1) ^ ((terrain_seed & 1) ? 0x402 : 0));
        for (size_t i = terrain_seed; i < world_map_size; i += 0x7ff)
            if ((world_map[i] & 0x30) == 0x10) {
                world_map[i] ^= 0x30;
                changed = 1;
            }
    }
    if (changed && (session.display_flags & 0x80))
        ++session.map_changes;
}

/* 17693. Vegetation advances as the ecology skill accumulator wraps. */
static void grow_vegetation(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if ((unit->task & 16) || !economy_work((uint16_t)t))
        return;
    session.morale_bonus = 255;
    unit->progress |= 1;
    if (!(place->flags & 1)) {
        place->flags |= 1;
        place->spice = 0;
        place->ecology_longitude = place->longitude;
        place->ecology_latitude = (int8_t)place->latitude;
        place->growth = 0;
        place->discovery = 4;
    } else {
        economy_daily_work(t, site);
        unsigned growth = unit->skill[2] >> 2;
        unsigned progress = place->growth + (growth ? growth : 1);
        place->growth = (uint8_t)progress;
        if (progress < 256)
            return;
        economy_improve_skill(t, 2, 1);
        if (place->vegetation < 12) {
            place->vegetation = 0;
            unit->task |= 16;
            refresh_troop_marker(unit->id); /* 1770E */
            return;
        }
        place->vegetation -= 12;
        if (place->discovery < 12)
            ++place->discovery;
        if ((int8_t)place->ecology_latitude >= -80)
            place->ecology_latitude -= 2;
    }
    mark_ecology(site);
}


/* 17711. Build a wind-trap until the progress byte overflows. */
static void build_windtrap(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!(place->flags & 32)) {
        /* 16F48 clamps after the byte addition, including on overflow. */
        ++unit->morale;
        if (unit->morale > 100)
            unit->morale = 100;
        unsigned skill = (uint8_t)(2 * economy_morale((uint16_t)t)) + unit->skill[0];
        if (skill > 255)
            skill = 255;
        unsigned amount = skill * unit->population >> 12;
        if (!amount && unit->population)
            amount = 1;
        unsigned progress = place->vegetation + amount;
        place->vegetation = (uint8_t)progress;
        if (progress < 256)
            return;
        place->flags |= 32;
        place->type |= 8;
        place->vegetation = 5;
    }
    /* 16AC5 clears just the special order within the occupation.
       The blocked bit affects the nursery check before eligibility. */
    clear_special_task(t);
}

void ecology_work(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!unit || !place || place == &world.retired_troop_site)
        return;
    switch (unit->task & 15) {
    case 8:
        grow_vegetation(t, site);
        break;
    case 9:
        build_windtrap(t, site);
        break;
    case 10:
        /* 1767D. A byte wrap produces sixteen bulbs at the nursery. */
        if (!place->equipment[6] && ++world.nursery_progress)
            break;
        if (!place->equipment[6])
            place->equipment[6] = 16;
        troop_assign(t, 8);
        break;
    }
}

/* 17F27, 18018. Count equipment that is neither assigned nor reserved
   by another arriving party. Keep the player's last ornithopter. */
static unsigned spare(unsigned site, unsigned item, int remote)
{
    Site *place = site_at(site);
    uint8_t available[7];
    economy_equipment(place,available);
    unsigned amount=available[item];
    if (remote)
        for (unsigned i = 0; amount && i < 67; ++i) {
            const Troop *unit = &world.troops[i];
            if ((unit->task & 0x43) == 0x43 && unit->location == site &&
                unit->destination != site && (uint8_t)unit->amount == item)
                --amount;
        }
    if (amount && item == 1 && site == world.last_site && (!remote || world.stage < 80))
        --amount;
    return amount;
}

/* 177D7 allocate_spare_equipment. 17F27 counts the free stock into
   46FE; the player's last ornithopter (1150) needs a second one. On
   success DS:003D holds the gear from before for 17D84. */
static int allocate_spare_equipment(Troop *unit, unsigned item)
{
    economy_equipment(site_at(unit->location), session.available_equipment);
    unsigned need = item == 1 && unit->location == world.last_site ? 2 : 1;
    if (session.available_equipment[item] < need)
        return 0;
    world.gear_added = unit->gear;
    unit->gear |= (uint8_t)(0x80 >> item);
    return 1;
}

/* 17F90. The distance cutoff applies before the preference for villages. */
static unsigned closest_supply(unsigned home, unsigned item)
{
    unsigned chosen = 0, best = 65535;
    const Site *origin = site_at(home);
    for (unsigned i = 2; i < 70; ++i) {
        const Site *supply = &world.sites[i];
        unsigned s = site_offset(supply);
        if (s == home || (supply->flags & 128) || supply->type >= 40)
            continue;
        unsigned dx = abs((int16_t)(supply->longitude - origin->longitude)) >> 8;
        unsigned dy = abs((int16_t)(supply->latitude - origin->latitude));
        unsigned d = dx > dy ? dx : dy;
        if (d >= 50)
            continue;
        if (supply->type >= 33)
            d >>= 2;
        if (d < best && spare(s, item, 1)) {
            chosen = s;
            best = d;
        }
    }
    session.best_distance = (uint16_t)(best);
    if (chosen)
        session.best_site = (uint16_t)(chosen);
    return chosen;
}

/* 17734, 1775C and 1776D search the first missing item for each job. */
int equipment_search(unsigned id, DialogueLine *line)
{
    if (!id || id > 67 || !line)
        return -1;
    memset(line, 0, sizeof(*line));
    Troop *unit = &world.troops[id - 1];
    unsigned t = troop_offset(unit), home = unit->location;
    if (!site_at(home) || site_at(home) == &world.retired_troop_site || (unit->task & 0xe0))
        return 0;
    unsigned group = unit->task & 12;
    unsigned item = group == 0 ? 0 : group == 4 ? 2 : 6;
    unsigned end = group == 0 ? 2 : group == 4 ? 6 : 7;
    while (item < end && (unit->gear & (0x80 >> item)))
        ++item;
    if (item == end)
        return chief_event(id, 15, line) < 0 ? -1 : 0;
    world.equipment_name_id = (uint16_t)(232 + item);
    unsigned mask = 0x80 >> item;
    if (allocate_spare_equipment(unit, item)) { /* 17789 */
        refresh_troop_marker(unit->id); /* 17D81 */
        uint8_t before = world.gear_added, changed = (uint8_t)(before ^ unit->gear);
        world.gear_added = unit->gear & changed;
        world.gear_removed = before & changed;
        world.ornithopter_assigned =
            (world.gear_added & 0x40) && home == world.last_site ? 0x40 : 0;
        if ((unit->task & 15) == 8)
            economy_work((uint16_t)t);
        return chief_event(id, 12, line) < 0 ? -1 : 1;
    }
    unsigned site = closest_supply(home, item);
    if (!site)
        return chief_event(id, 14, line) < 0 ? -1 : 0;
    unsigned old = unit->task;
    if (request_supply_trip(t, line) < 0)        /* 177A9 16A33 */
        return -1;
    if (!order_engine.no_reply())                 /* 177AF 1A1E2 */
        return 0;
    unit->amount = (uint16_t)((mask << 8) | item);
    unit->destination = (uint16_t)(home);
    if (!troop_depart((uint16_t)t, (uint16_t)site)) {
        troop_assign(t, old);
        return 0;
    }
    session.ecology_changed = 1;
    return 1;
}

/* 1841F. Pick up one item, turn around without attaching at the supply
   site, and let the ordinary arrival path assign it back at home. */
int equipment_arrive(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!unit || !place || place == &world.retired_troop_site)
        return 0;
    unsigned home = unit->destination;
    if (site == home || !site_at(home) || site_at(home) == &world.retired_troop_site) {
        unit->task &= 0xfc;
        return 0;
    }
    /* 18428 counts free stock into 46FE. No ornithopter is held back. */
    economy_equipment(place, session.available_equipment);
    unsigned item = (uint8_t)unit->amount;
    if (item < 7 && session.available_equipment[item]) {
        --place->equipment[item];
        unit->gear |= (uint8_t)(unit->amount >> 8);
        unit->amount = (uint16_t)item;
    }
    unit->location = (uint16_t)(home);
    return 1;
}

#include "economy.h"
#include "state.h"
#include "init.h"
#include "timegame.h"
#include "troops.h"
#include "map.h"
#include "combat.h"
#include "story.h"
#include "ecology.h"
#include <stdlib.h>
#include <string.h>

/* 12524. Both merchant settlements and imperial shipments change
   the stock and the day's expenditure by the agreed amount. */
void deduct_spice(unsigned amount)
{
    world.spice_stockpile = (uint16_t)(world.spice_stockpile - amount);
    world.spice_spent_today = (uint16_t)(world.spice_spent_today + amount);
}

static int valid_site(unsigned offset)
{
    const Site *site = site_at(offset);
    return site && site != &world.retired_troop_site;
}

static Troop *troop(unsigned id)
{
    return id >= 1 && id <= 67 ? &world.troops[id - 1] : NULL;
}

/* The table is one-based. Index zero aliases the number of goods. */
static unsigned harvester_risk(unsigned index)
{
    if (!index)
        return world.goods_count;
    return index <= sizeof world.harvester_risk ? world.harvester_risk[index - 1] : 0;
}

/* 16EFD */
unsigned economy_morale(uint16_t t)
{
    Troop *unit = troop_at(t);
    if (!unit)
        return 0;
    unsigned task = unit->task & 15;
    uint8_t m = unit->morale;
    if (world.ecology_active)
        m += 20;
    if (task == 6 && unit->location == world.location)
        m += 30;
    if (task == 8 || task == 9 || (m > 100 && (task != 6 || unit->location == world.location)))
        m = 100;
    if (world.stage >= 100 && world.stage < 104) {
        m -= 40;
        if ((int8_t)m < 10)
            m = 10;
    }
    return m;
}

/* 1342D. The four weapon bits have weights 2, 4, 8 and 16. */
unsigned troop_strength(unsigned t)
{
    Troop *unit = troop_at(t);
    if (!unit)
        return 0;
    unsigned skill = (uint8_t)(2 * economy_morale((uint16_t)t)) + unit->skill[1];
    if (skill > 255)
        skill = 255;
    unsigned base = skill * unit->population >> 4;
    unsigned score = base;
    for (unsigned i = 0; i < 4; ++i)
        if (unit->gear & (0x20 >> i))
            score += base << (i+1);
    if (score > 65535)
        return 255;
    return score >= 256 ? score >> 8 : unit->population != 0;
}

/* 134D0. Separate counters for stationary and en route troops. */
static void count_troop(const Troop *unit)
{
    unsigned order = unit->task;
    if (order & 0x20)
        return;
    int enemy = unit->flags & 0x80;
    if (!enemy && order == 0x80) {
        ++world.independent_troops;
        return;
    }
    unsigned task = order & 15;
    if ((task & 3) == 3)
        task &= 12;
    if (order & 0x40) {
        if (enemy)
            ++world.incoming_enemies;
        else
            ++world.incoming_allies;
        ++world.incoming_tasks[task];
    } else {
        if (enemy)
            ++world.stationed_enemies;
        else
            ++world.stationed_allies;
        ++world.stationed_tasks[task];
        /* 13513 indexes 71h by the low nibble: 13 to 15 count into
           7Eh..80h (incoming allies, enemies and the first task). */
        ++((uint8_t *)&world)[offsetof(World, stationed_regions) + (unit->terrain & 15)];
    }
}

/* 15133. Account for longitude wrap and quantize to eight directions. */
static unsigned bearing(const Site *origin, const Site *other)
{
    /* An empty record initially contains offset zero, reading the clock
       and player longitude as the other point in the CD version. */
    int x = other ? other->longitude : world.ticks;
    int y = other ? other->latitude : world.longitude;
    int dx = (int16_t)(x - origin->longitude);
    int dy = (int16_t)(y - origin->latitude);
    if (dy < -128 || dy >= 128) {
        dx >>= 1;
        dy >>= 1;
    }
    dy = (int8_t)dy * 256;
    if (!dx && !dy)
        return 0;
    int angle;
    if (abs(dx) >= abs(dy))
        angle = (dx < 0 ? 192 : 64) + 32 * dy / dx;
    else
        angle = (dy < 0 ? 0 : 128) - 32 * dx / dy;
    return ((uint8_t)(angle + 16)) >> 5;
}

/* 15274. Five records store distance, location pointer and compass octant. */
static void nearest_sites(const Site *origin)
{
    NearestSite *records[] = { &world.nearest_site, &world.nearest_known_site,
        &world.nearest_hidden_site, &world.nearest_known_fort, &world.nearest_hidden_fort };
    for (unsigned i = 0; i < 5; ++i)
        records[i]->distance = 0xffff;
    for (unsigned i = 0; i < 70; ++i) {
        const Site *candidate = &world.sites[i];
        if (candidate == origin)
            continue;
        unsigned dx = abs((int16_t)(candidate->longitude - origin->longitude)) >> 8;
        unsigned dy = abs((int16_t)(candidate->latitude - origin->latitude));
        uint16_t distance = (uint16_t)(dx > dy ? dx : dy);
        NearestSite *match;
        if (candidate->type >= 0x28)
            match = candidate->flags & 0x80 ? &world.nearest_hidden_fort : &world.nearest_known_fort;
        else if (!(candidate->flags & 0x80))
            match = &world.nearest_known_site;
        else if (world.stage >= candidate->discovery)
            match = &world.nearest_hidden_site;
        else
            continue;
        if (distance < match->distance) {
            match->distance = distance;
            match->site = (uint16_t)site_offset(candidate);
        }
        if (distance < world.nearest_site.distance) {
            world.nearest_site.distance = distance;
            world.nearest_site.site = (uint16_t)site_offset(candidate);
        }
    }
    for (unsigned i = 0; i < 5; ++i)
        records[i]->octant = (uint8_t)bearing(origin, site_at(records[i]->site));
    world.direction_text_id = (uint16_t)(0xda + world.nearest_hidden_site.octant);
}

/* 133BE. Combat refreshes strength separately from the selected site. */
void economy_strength(uint16_t site)
{
    Site *place = site_at(site);
    if (!valid_site(site))
        return;
    world.allied_status_flags = world.allied_skill_flags = 0;
    unsigned friendly = 0, hostile = 0;
    const Troop *t = troop(place->first_troop);
    for (unsigned n = 0; t && n < 67; ++n, t = troop(t->next)) {
        if (!(t->task & 0x20)) {
            if (t->flags & 0x80) {
                hostile += troop_strength(troop_offset(t));
            } else {
                friendly += troop_strength(troop_offset(t));
                world.allied_status_flags |= (uint16_t)(t->flags | t->progress << 8);
                world.allied_skill_flags |= (uint16_t)(t->terrain | t->status << 8);
            }
        }
    }
    world.hostile_strength = (uint16_t)(hostile);
    world.allied_strength = (uint16_t)(friendly);
    unsigned larger = friendly >= hostile ? friendly : hostile;
    unsigned smaller = friendly >= hostile ? hostile : friendly;
    unsigned ratio = smaller ? (larger << 7) / smaller : 252;
    if (ratio > 252)
        ratio = 252;
    world.force_ratio = (uint8_t)(friendly < hostile ? -(int)ratio : (int)ratio);
}

/* 17F27 subtracts assigned gear without underflow. The exterior
   callback at 14E04 counts only harvesting orders with a machine. */
unsigned economy_equipment(const Site *site,uint8_t available[7])
{
    memcpy(available,site->equipment,sizeof site->equipment);
    unsigned working=0;
    const Troop *unit=troop(site->first_troop);
    for (unsigned n=0;unit && n<67;++n,unit=troop(unit->next)) {
        if (!unit->task && (unit->gear&128)) ++working;
        for (unsigned j=0;j<7;++j)
            if ((unit->gear & (128>>j)) && available[j]) --available[j];
    }
    return working;
}

/* 1331E. Rebuild script variables for the selected location. */
void economy_location(uint16_t offset)
{
    if (!valid_site(offset))
        return;
    const Site *site = site_at(offset);
    world.summary_site = offset;
    world.site_type = site->type;
    world.site_suffix = site->name;
    world.site_name = site->region;
    world.site_risk = (uint8_t)harvester_risk(site->name);
    world.site_flags = site->flags;
    world.site_spice = site->spice;
    world.site_water = site->vegetation;
    memcpy(world.equipment_counts, site->equipment, sizeof site->equipment);
    economy_equipment(site,session.available_equipment);
    economy_strength(offset);
    world.stationed_allies = world.stationed_enemies = 0;
    world.incoming_allies = world.incoming_enemies = 0;
    world.independent_troops = 0;
    memset(world.stationed_tasks, 0, sizeof world.stationed_tasks);
    memset(world.stationed_regions, 0, sizeof world.stationed_regions);
    memset(world.incoming_tasks, 0, sizeof world.incoming_tasks);
    const Troop *t = troop(site->first_troop);
    for (unsigned n = 0; t && n < 67; ++n, t = troop(t->next)) {
        count_troop(t);
    }
    for (unsigned i = 0; i < 67; ++i) {
        t = &world.troops[i];
        if ((t->task & 0x40) && ((t->task & 3) == 3 ? t->destination : t->location) == offset)
            count_troop(t);
    }
    world.allied_count = world.stationed_allies + world.incoming_allies;
    world.hostile_count = world.stationed_enemies + world.incoming_enemies;
    world.available_equipment = 0;
    for (unsigned j = 0; j < 7; ++j)
        if (session.available_equipment[j])
            world.available_equipment |= (uint8_t)(0x80 >> j);
    world.site_actor_mask = 0;
    if (offset != world.last_site) {
        unsigned id = (unsigned)(site - world.sites) + 1;
        for (unsigned i = 4; i <= 7; ++i) {
            const Actor *actor = &world.actors[i];
            if (i != 6 && actor->mode == 0x80 && actor->site == id && actor->id < 8)
                world.site_actor_mask |= (uint8_t)(1 << actor->id);
        }
    }
    nearest_sites(site);
}

/* 1708A. Harvesters bypass the divide by four. XCHG AL,AH and ROL AX,1
   retain bits 7..15 of the product. */
static uint16_t spice_yield(Troop *unit,const Site *place)
{
    unsigned skill = (uint8_t)(economy_morale((uint16_t)troop_offset(unit)) + (unit->skill[0] & 0xf0));
    unsigned labor = skill * unit->population;
    if (!(unit->gear & 0x80))
        labor >>= 2;
    unsigned product = ((place->spice & 0xf0) + 1) * (labor >> 8);
    uint16_t amount = (uint16_t)((product >> 7) & 0x1ff);
    if (amount != unit->destination)
        unit->flags = (uint8_t)((unit->flags & 0xf3) | (amount > unit->destination ? 8 : 4));
    unit->destination = amount;
    return amount;
}

/* 1329D. The reporting path shares the trend update with mining.
   An exact half is rounded down. Other orders leave the mean alone. */
uint16_t economy_production(Troop *unit,const Site *place,uint16_t elapsed)
{
    if (unit->task) {
        unit->flags &= 0xf3;
        return 0;
    }
    unsigned amount = unit->amount;
    world.mean_yield = elapsed ? (uint16_t)(amount / elapsed + (2 * (amount % elapsed) > elapsed)) : 0;
    if (!place || place == &world.retired_troop_site) return 0;
    return spice_yield(unit,place);
}

/* 16BB6. Resuming a job restarts its clock and progress counters. */
static void set_blocked(unsigned t, int blocked)
{
    Troop *unit = troop_at(t);
    if (!!(unit->task & 16) == blocked)
        return;
    unit->task ^= 16;
    if (!blocked) {
        unit->started = world.ticks;
        unit->destination = 0;
        unit->amount = 0;
    }
}

void economy_improve_skill(unsigned t, unsigned field, unsigned amount)
{
    Troop *unit = troop_at(t);
    unsigned skill = unit->skill[field] + amount;
    if (skill > 95)
        skill = 95;
    if ((skill ^ unit->skill[field]) & 0xf0)
        unit->flags = (uint8_t)((unit->flags & 0xfc) | (field+1));
    unit->skill[field] = (uint8_t)skill;
}

/* 1714C. A harvester is exposed once per day, on the troop's own phase. */
static void check_harvester(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!(world.story_flags & 1) || !(unit->gear & 0x80) || (world.ticks & 15) != (unit->id & 15))
        return;
    if (world.stage >= 0x35 && (unit->terrain & 0x40)) {
        unsigned bits = world.combat_cycle;
        world.combat_cycle = (uint16_t)((bits << 3) | (bits >> 13));
        if (!(world.combat_cycle & 7)) {
            unit->progress |= 0x82;
            unit->task |= 16;
            place->flags |= 4;
            time_location_message(0x0f03, (uint16_t)site);
        }
    }
    unsigned risk = random_word() >> 8;
    if (risk > harvester_risk(place->region))
        return;
    unit->progress |= 0x40;
    if (unit->gear & 0x40)
        return;
    switch (risk & 3) {
    case 1:
        unit->progress |= 0x20;
        if (unit->population > 2)
            unit->population -= 2;
        break;
    case 2:
        unit->progress |= 2;
        unit->task |= 16;
        break;
    case 3:
        unit->progress |= 0x10;
        unit->gear &= 0x7f;
        --place->equipment[0];
        time_location_message(0x0f06, (uint16_t)site);
        break;
    }
}

/* 16CFC. Expand the radius of allied sietches once per daily worker. */
static void expand_allied_territory(Site *place)
{
    if (place->type >= 32 || place->discovery >= 12 || (place->flags & 1))
        return;
    ++place->discovery;
    mark_territory(site_offset(place));
}

/* 16E82, 16EA8. Rival groups must both be mining to start an argument.
   Once it starts the soldiers at the site can join in as well. */
static void check_rivalry(Site *place)
{
    unsigned sides = 0;
    if (site_offset(place) == world.location || place->type >= 33)
        return;
    Troop *p = troop(place->first_troop);
    for (unsigned n = 0; p && n < 67; ++n, p = troop(p->next))
        if (p->morale < 40 && !(p->task & 0xaf))
            sides |= p->terrain & 0x80 ? 2 : 1;
    if (sides != 3)
        return;
    p = troop(place->first_troop);
    for (unsigned n = 0; p && n < 67; ++n, p = troop(p->next))
        if (p->morale < 40 && !(p->task & 0xab)) {
            p->task |= 16;
            p->terrain |= 16;
        }
    time_location_message(0x302, (uint16_t)site_offset(place));
}

/* 16E20. During the two days of rebuilding the fort, neither morale
   nor territory changes. Dates are stored modulo 256 days. */
void economy_daily_work(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!session.day_change || !unit || !place)
        return;
    unsigned day = world.ticks >> 4;
    if (place->flags & 8) {
        if ((uint8_t)(day - place->discovery) >= 254)
            return;
        place->flags &= 0xf7;
        place->type &= 7;
        ++world.discovered_sietches;
        combat_liberate(site);
        place->discovery = 5;
    }
    expand_allied_territory(place);
    if ((uint8_t)(day - unit->last_day) > 8) {
        if (unit->morale > 5)
            --unit->morale;
        else {
            unit->morale = 4;
            unit->task |= 16;
            unit->terrain |= 0x20;
        }
    }
    if (unit->id == place->first_troop)
        check_rivalry(place);
}

/* 16FE5. Production is tracked both in tenths for the stockpile and
   modulo the region size for depletion at the current location. */
void economy_mine(Troop *unit, Site *place)
{
    unsigned t = troop_offset(unit), site = site_offset(place);
    economy_daily_work(t, site);
    int repair = unit->progress & 2;
    if (repair) {
        if ((world.ticks & 15) != (unit->id & 15)) {
            unit->destination = 0;
            unit->task |= 16;
            return;
        }
        unit->progress &= 0xfd;
    }
    if (!economy_work((uint16_t)t)) {
        if (repair)
            return;
        unit->destination = 0;
        unit->amount = 0;
        return;
    }
    if (!repair)
        check_harvester(t, site);
    unit->progress |= 1;
    unsigned amount = spice_yield(unit,place);
    unsigned old = unit->amount;
    unit->amount = (uint16_t)(old + amount);
    if ((old ^ unit->amount) & 0xff80)
        economy_improve_skill(t, 0, 1);
    unsigned spice = (uint16_t)(amount + session.spice_remainder);
    session.spice_remainder = (uint16_t)(spice % 10);
    world.spice_stockpile = (uint16_t)(world.spice_stockpile + spice / 10);
    if (place->area) {
        unsigned used = amount + place->water;
        unsigned depletion = used / place->area;
        place->water = (uint8_t)(used % place->area);
        if (depletion > (place->spice & 15u) && (session.display_flags & 0x40))
            ++session.map_changes; /* 1704E does not project through 15D50 */
        place->spice = (uint8_t)(depletion > place->spice ? 0 : place->spice - depletion);
    }
}

/* 170CC */
static int prospect(unsigned t, unsigned site)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (place->flags & 2)
        return 1;
    if (!(place->flags & 0x40)) {
        set_blocked(t, !!(place->flags & 1));
        if (unit->task & 16)
            return 0;
        unsigned duration = unit->destination;
        if (!duration) {
            unsigned skill = (uint8_t)(unit->morale + unit->skill[0]);
            if (!skill)
                return 0;
            duration = (place->area << 4) / skill;
            unit->destination = (uint16_t)(duration);
        }
        unsigned elapsed = (uint16_t)(world.ticks - unit->started);
        if (elapsed < duration) {
            if (elapsed)
                unit->amount = (uint16_t)(100 * elapsed / duration);
            return 1;
        }
        economy_improve_skill(t, 0, 2);
        place->flags |= 0x40;
        if (session.display_flags & 0x40)
            ++session.map_changes; /* 17122 */
    }
    int notify = !(unit->task & 16) && t != session.contact_troop && !world.prospector_route[0];
    set_blocked(t, 1);
    unit->amount = (uint16_t)(100);
    if (notify)
        time_location_message(0x0f0e, (uint16_t)site);
    /* 17149 continues any route, from the site just surveyed. */
    if (t != session.contact_troop && world.prospector_route[0])
        troop_depart((uint16_t)t, (uint16_t)site);
    return 1;
}

/* 16B96. A mine is blocked by injury, terrain, an empty or
   undiscovered field, or a site that is not held. */
static int spice_blocked(Troop *unit, const Site *place)
{
    return (unit->progress & 2) || (unit->terrain & 0x30) ||
           !place->spice || (place->flags & 0x41) != 0x40;
}

/* 16B8A. Prospecting stops once the site is known or held. Combat
   enters here directly for the prospector whatever its task. */
int economy_prospect(uint16_t t)
{
    Troop *unit = troop_at(t);
    int blocked = !!(site_at(unit->location)->flags & 0x41);
    set_blocked(t, blocked);
    return !blocked;
}

/* 16BD7. Ecology work needs a planted site and a bulb. */
static int ecology_blocked(Troop *unit, const Site *place)
{
    return (unit->terrain & 0x30) || !place->vegetation ||
           !(place->flags & 0x20) || !(unit->gear & 2);
}

/* 16C15 dispatches through CS:6BF5 to test a new assignment. It does
   not advance work until the next scheduled callback at 16CBA. */
int economy_work(uint16_t t)
{
    Troop *unit = troop_at(t);
    if (!unit)
        return 0;
    unsigned site = unit->location;
    if (!valid_site(site))
        return 0;
    int blocked;
    switch (unit->task & 15) {
    case 0:
        blocked = spice_blocked(unit, site_at(site));
        break;
    case 1:
        return economy_prospect(t);
    case 8:
        blocked = ecology_blocked(unit, site_at(site));
        break;
    default: return 1;
    }
    set_blocked(t, blocked);
    return !blocked;
}

/* 16D19. A small troop joins the smallest eligible group at its site. */
static int merge_troop(unsigned t, unsigned site)
{
    Troop *unit = troop_at(t);
    if (unit->population >= 20 || (unit->task & 0xe3) || (unit->flags & 0x80) || unit == &world.troops[2])
        return 0;
    Site *place = site_at(site);
    unsigned limit = 255 - unit->population;
    Troop *best = NULL;
    uint8_t *link = NULL, *next = &place->first_troop;
    for (unsigned n = 0; n < 67; ++n) {
        Troop *p = troop(*next);
        if (!p)
            break;
        if (p == unit)
            link = next;
        else if (p != &world.troops[2] && !(p->task & 0xa0) && p->population <= limit) {
            best = p;
            limit = p->population;
        }
        next = &p->next;
    }
    if (!link || !best)
        return 0;
    best->population += unit->population;
    uint8_t gear = unit->gear;
    unit->gear &= best->gear;
    best->gear |= gear;
    best->status |= 2;
    *link = unit->next;
    remove_troop_marker(unit->id); /* 16D5A -> 166B6 */
    unit->next = unit->population = 0;
    unit->task = 0xa0;
    unit->location = (uint16_t)site_offset(&world.retired_troop_site);
    return 1;
}

/* 171EF. Military training uses an equipment-dependent interval. */
void economy_train(Troop *unit,Site *place)
{
    unsigned t = troop_offset(unit), site = site_offset(place);
    economy_daily_work(t, site);
    unit->progress &= 0xfd;
    if (place->flags & 4) {
        uint8_t delay = (unit->amount >> 8) == 255 ? (uint8_t)unit->amount : (uint8_t)(64 - unit->skill[1]);
        if ((int8_t)--delay >= 0)
            unit->amount = (uint16_t)(0xff00 | delay);
        else {
            /* 1727D. Clear the disruption across the enlisted troops. */
            place->flags &= 0xfb;
            Troop *p = troop(place->first_troop);
            for (unsigned n = 0; p && n < 67; ++n, p = troop(p->next))
                if (p->task < 128 && (p->terrain & 0x40)) {
                    p->terrain &= 0xbf;
                    unit->status |= 1;
                }
            unit->amount = 0;
        }
        return;
    }
    unit->destination = (uint16_t)(unit->destination-1);
    if (!(unit->destination & 0x8000))
        return;
    unsigned target = 0;
    if (site == session.gurney_site) {
        unit->progress |= 8;
        target = 160;
    } else {
        /* 17298 averages only active military assignments. */
        unsigned count = 0;
        Troop *p = troop(place->first_troop);
        for (unsigned n = 0; p && n < 67; ++n, p = troop(p->next))
            if (p->task == 4) {
                target += p->skill[1];
                ++count;
            }
        if (count)
            target /= count;
    }
    unsigned rate = economy_morale((uint16_t)t);
    if (rate < 30)
        rate = 30;
    if (target > unit->skill[1])
        rate += 2 * (target - unit->skill[1]);
    unsigned gear = unit->gear;
    unsigned period = gear & 12 ? 200 : gear & 16 ? 250 : gear & 32 ? 300 : 400;
    unit->destination = (uint16_t)(period / rate);
    economy_improve_skill(t, 1, 1);
}


/* 16D7B. Rotate the two unused skill bits into the status mask. */
static void decay_unused_skills(Troop *unit)
{
    if (world.ticks & 63)
        return;
    unsigned group = (unit->task & 15) >> 2;
    unsigned mask = 0xc0u << group;
    for (unsigned j = 0; j < 3; ++j)
        if ((unit->status & mask & (0x80u >> j)) && unit->skill[2-j])
            --unit->skill[2-j];
}

/* 16C6F. Disrupted troops already on the march take the direct path
   at 16CD3. Otherwise the prisoner and inactive tests precede movement. */
void economy_update(void)
{
    session.gurney_site = (uint16_t)(world.actors[4].mode == 0x80 ? 0xe4 + 28 * world.actors[4].site : 0);
    story_economy();
    session.morale_bonus = 0;
    for (unsigned i = 0; i < 67; ++i) {
        Troop *unit = &world.troops[i];
        unsigned t = troop_offset(unit);
        int disrupted = (unit->terrain & 0x30) || (unit->status & 4);
        if (unit->task & 0x40) {
            if ((disrupted || !(unit->task & 0xa0)) && unit->id != ui.selected_troop)
                troop_step(unit->id);
            continue;
        }
        if (disrupted) {
            if (!world.ecology_active)
                continue;
            unit->terrain &= 0xcf;
            if (unit->status & 4)
                continue;
        }
        if (unit->task & 0xa0)
            continue;
        unsigned site = unit->location;
        if (!valid_site(site) || merge_troop(t, site))
            continue;
        switch (unit->task & 15) {
        case 0: economy_mine(unit, site_at(site)); break;
        case 1: prospect(t, site); break;
        case 4: economy_train(unit, site_at(site)); break;
        case 5: combat_scout((uint16_t)t); break;
        case 6: combat_round((uint16_t)t); break;
        case 8: case 9: case 10: ecology_work(t, site); break;
        }
        decay_unused_skills(unit);
    }
    world.ecology_active = session.morale_bonus;
}

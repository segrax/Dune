#include "combat.h"
#include "economy.h"
#include "init.h"
#include "map.h"
#include "state.h"
#include "timegame.h"
#include "troops.h"
#include "travel.h"

static int valid_site(unsigned offset)
{
    const Site *site = site_at(offset);
    return site && site != &world.retired_troop_site;
}

/* The eighth equipment bit addresses the byte after the seven stock counts. */
static uint8_t *stock_at(Site *site, unsigned item)
{
    return item == 7 ? &site->vegetation : &site->equipment[item];
}

static void move_actors(const Site *site, unsigned count, uint8_t room)
{
    unsigned id = (unsigned)(site - world.sites) + 1;
    for (unsigned i = 0; i < count; ++i) {
        Actor *actor = &world.actors[i];
        if (actor->mode != 0x80 || actor->site != id)
            continue;
        actor->type = site->type;
        actor->room = room ? room : actor->room == 1 ? 1 : 2;
    }
}

/* 16603. The callback runs before 16616 reads the next ID. In
   particular, 1858C clears the link and ends this pass. The return
   value accumulates the increments of CX made by the callback. */
static unsigned for_each_location_troop(unsigned site,unsigned (*visit)(Troop *,unsigned))
{
    unsigned count=0;
    const Site *place=site_at(site);
    if (!place) return 0;
    unsigned id=place->first_troop;
    for (unsigned n=0; id && id<=67 && n<67; ++n) {
        Troop *unit=&world.troops[id-1];
        count+=visit(unit,site);
        id=unit->next;
    }
    return count;
}

/* 1661D. Carry from 16912 indicates that the task is below 80h. */
static void visit_enlisted_troops(unsigned site,void (*visit)(Troop *))
{
    const Site *place=site_at(site);
    if (!place) return;
    unsigned id=place->first_troop;
    for (unsigned n=0; id && id<=67 && n<67; ++n) {
        Troop *unit=&world.troops[id-1];
        if (unit->task<0x80) visit(unit);
        id=unit->next;
    }
}

/* Port: snapshots for the remaining list consumers. */
static unsigned roster(unsigned site, Troop *list[67])
{
    Site *place = site_at(site);
    unsigned n = 0;
    if (!valid_site(site))
        return 0;
    unsigned id = place->first_troop;
    while (id && id <= 67 && n < 67) {
        Troop *unit = &world.troops[id - 1];
        list[n++] = unit;
        id = unit->next;
    }
    return n;
}

/* 15098 counts hostile groups and active friendly fighters separately. */
static unsigned fighters(unsigned site, unsigned *hostile)
{
    Troop *list[67];
    unsigned n = roster(site, list), count = 0;
    *hostile = 0;
    for (unsigned i = 0; i < n; ++i) {
        Troop *t = list[i];
        if (t->task & 0x20)
            continue;
        if (t->flags & 0x80)
            ++*hostile;
        else if (t->task == 6)
            ++count;
    }
    return count;
}

/* 12017. Pick the northernmost eligible site with a nearby hostile force. */
uint16_t combat_target(uint16_t *source)
{
    int best = 100;
    runtime.target = 0; /* 1201A leaves D818 alone */
    for (unsigned index = 0; index < 70 && world.sites[index].region < 8; ++index) {
        const Site *candidate = &world.sites[index];
        unsigned s = site_offset(candidate);
        int y = candidate->latitude;
        if (candidate->type >= 0x20 || (candidate->flags & 0x82) || y >= best)
            continue;
        Troop *list[67];
        unsigned n = roster(s, list), i;
        for (i = 0; i < n; ++i)
            if (list[i]->status & 4)
                break;
        if (i < n)
            continue;
        economy_location((uint16_t)s);
        if (world.stationed_allies == world.stationed_tasks[1])
            continue;
        unsigned base = world.nearest_hidden_fort.distance < 30 ? world.nearest_hidden_fort.site :
                        world.nearest_known_fort.distance < 30 ? world.nearest_known_fort.site : 0;
        unsigned hostile;
        if (!valid_site(base) || base == site_offset(&world.sites[1]) || fighters(base, &hostile) || !hostile)
            continue;
        best = y;
        runtime.target = (uint16_t)s;
        runtime.origin = (uint16_t)base;
    }
    if (source) *source = runtime.origin; /* 12085, even when DI is zero */
    return runtime.target;
}

/* 18403. A captive retains its orders. Prospectors stop working. */
static void defend_site(Troop *unit)
{
    if (unit->task & 0x20) return;
    unsigned job=unit->task & 15;
    if (job==1) unit->task |= 16;
    else if (job!=6) troop_assign(troop_offset(unit),6);
}

/* 183FD. */
static void engage(unsigned site)
{
    visit_enlisted_troops(site,defend_site);
}

/* 11F64. Move up to two enemy units immediately and post a location alert. */
void combat_check_attack(void)
{
    unsigned now = game_time();
    if (world.stage < 60 && now < world.stage_44_time + 112u)
        return;
    if (now & 16)
        return;
    if (world.recent_combat) {
        world.recent_combat = 0;
        return;
    }
    unsigned bits = world.combat_cycle;
    world.combat_cycle = (uint16_t)((bits << 1) | (bits >> 15));
    if (!(bits & 0x8000))
        return;
    uint16_t source;
    uint16_t site = combat_target(&source);
    if (!site)
        return;
    ++world.enemy_attack_count;
    Site *target = site_at(site), *origin = site_at(source);
    /* 11F9E restarts at the head after each immediate march. */
    for (unsigned sent=0;sent<2;++sent) {
        unsigned id=origin->first_troop;
        Troop *attacker=NULL;
        for (unsigned n=0;id && id<=67 && n<67;++n) {
            Troop *unit=&world.troops[id-1];
            if (unit->flags & 0x80) {
                attacker=unit;
                break;
            }
            id=unit->next;
        }
        if (!attacker) break;
        uint16_t offset=(uint16_t)troop_offset(attacker);
        attacker->task=0x8d;
        if (!troop_depart(offset,site)) break;
        attacker->flags &= 0xef;
        arrive_at_site(offset,site); /* 11FC3 */
    }
    target->flags |= 2;
    engage(site);
    move_actors(target, 9, 1);
    time_location_message(world.troops[2].location == site ? 0xf0d : 0xf0c, site);
    if (world.mode == 0x80 && world.site == (unsigned)(target - world.sites) + 1) {
        world.room = 1;
        world.type = target->type;
        world.last_room = world.battle = 1;
        session.combat_flags |= 1;
        world.battle_balance=(uint8_t)(combat_balance(site)|1); /* 16144 */
    } else {
        invalidate_map_location(site); /* 12014 */
    }
}

/* 1758D. Battle losses are capped at the defending force's current size. */
static unsigned losses(const Troop *unit, unsigned attack)
{
    unsigned damage = attack * (uint8_t)(255 - 2 * unit->skill[1]) >> 8;
    return damage < unit->population ? damage : unit->population;
}

static void change_support(int amount)
{
    int old = world.charisma, value = old + amount;
    if (value < 1)
        value = 1;
    if (value > 200)
        value = 200;
    world.charisma = (uint8_t)value;
    int bonus = value/4 - old/4 + (amount > 0);
    if (!bonus)
        return;
    for (Troop *p = world.troops; p < world.troops + 67; ++p)
        if (!(p->task & 0xa0)) {
            int morale = p->morale + bonus;
            /* Only 16F93 blocks an order on a loss. The 16F56 victory
               bonus raises even a demoralized troop without blocking it. */
            if (bonus < 0 && morale < 5) {
                morale = 4;
                p->task |= 16;
                p->terrain |= 32;
            }
            p->morale = (uint8_t)(morale > 100 ? 100 : morale);
        }
}

/* 174B6 */
static void enemy_victory(unsigned site)
{
    Site *place = site_at(site);
    place->flags &= 0xfd;
    if (site == world.location) {
        session.defeat = 6;
        return;
    }
    if (place->type < 0x28) {
        place->type = (place->type & 7) + 0x28;
        --world.discovered_sietches;
        move_actors(place, 9, 3);
    }
    Troop *list[67];
    unsigned n = roster(site, list);
    for (unsigned i = 0; i < n; ++i) {
        Troop *t = list[i];
        if (t->flags & 128)
            t->flags |= 16;
        else
            t->task |= 32;
    }
    mark_enemy_territory(site);
    place->flags &= 0xf6;
    if (world.flight&3) session.flight_map |= 1; /* 174FD jumps to 15D44 */
    invalidate_map_location(site);
}

/* 184D8. The departing fighter has already left the linked list. */
void combat_withdraw(unsigned site)
{
    Site *place = site_at(site);
    unsigned hostile;
    if (valid_site(site) && (place->flags & 2) &&
        fighters(site, &hostile) <= 1 && hostile)
        enemy_victory(site);
}

/* 1764D. A removal ends the 16603 walk; 16E02 starts over. */
static unsigned retire_enemy(Troop *unit,unsigned site)
{
    if (unit->task<0x80 || !(unit->flags&0x80)) return 0;
    troop_retire(troop_offset(unit),site);
    return 1;
}

static void remove_enemy_troops(unsigned site)
{
    /* Port: bound retries for a corrupt cyclic roster. */
    for (unsigned n=0;n<67;++n)
        if (!for_each_location_troop(site,retire_enemy)) break;
}

/* 16E0F. */
static unsigned acknowledge_liberation(Troop *unit,unsigned site)
{
    (void)site;
    if (unit->flags&32) {
        unit->flags &= 0xdf;
        unit->status |= 16;
    }
    return 0;
}

/* 16DBB. Rebuild the room coordinates when a fort becomes a sietch.
   The entrance is shared. Other rooms collapse into the chief's room. */
void combat_liberate(unsigned site)
{
    Site *place = site_at(site);
    if (!valid_site(site))
        return;
    unsigned type = place->type;
    move_actors(place, 12, 0);
    if (world.mode == 0x80 && world.site == (unsigned)(place - world.sites) + 1) {
        session.combat_flags |= 128;
        world.room = world.last_room = world.room == 1 ? 1 : 2;
        world.type = world.current_type = (uint8_t)type;
    }
    for_each_location_troop(site,acknowledge_liberation);
    remove_enemy_troops(site);
}

static Troop *prisoner(void)
{
    Troop *t = troop_at(session.captain);
    if (!(world.present & (1u << 12)) || !t ||
        !(t->flags & 128) || !(t->task & 32) || t->location != world.location)
        return 0;
    return t;
}

/* 19584. Each helper can reduce the prisoner's resistance once until
   1316E (131DB) clears EE again, i.e. once per conversation. The
   original tests the sign bit after subtracting 41. */
/* 19584 overpower_prisoner, the reply of the companion at 47A2. Each
   companion shakes the captain [4768] once (bit EE); when his morale ED
   turns negative he joins (task bit 10h, actor 12 flag 10h). The shared
   voice list 133 answers in every case. */
int overpower_prisoner(DialogueLine *line)
{
    const Actor *actor = (const Actor *)((const uint8_t *)&world + session.actor_offset); /* 19584 */
    unsigned bit = actor->id < 16 ? 1u << actor->id : 0; /* 1958D */
    if (!(world.captain_progress & bit)) {        /* 19590 */
        world.captain_progress = (uint16_t)(world.captain_progress | bit); /* 19596 */
        Troop *t = troop_at(session.captain);     /* 1959A */
        if (t) /* Port guard: 4768 holds a troop record. */
            t->morale -= 41;                      /* 195A0 */
        world.captain_morale -= 41;               /* 195A4 */
        if (world.captain_morale & 128) {         /* 195A9 */
            if (t)
                t->task |= 16;                    /* 195AB */
            world.actors[12].flags |= 16;         /* 195AF */
        }
    }
    ++session.shared_voice;                       /* 195B7 */
    int found = order_engine.event_line(133, line); /* 195B4, 195BB 1970B */
    session.shared_voice = 0;                     /* 195BE jmp 196EB */
    return found;
}

/* The port's entry for menu row 156: the speaker's record as 47C4 and
   47A2. 190BD offers the row to every companion but 12 while actor 12 is
   present ([12] bit 1000h) and [10A7] bit 10h is clear; 19584 then runs
   without testing the troop at 4768, so only those conditions apply. */
int combat_overpower(unsigned speaker, DialogueLine *line)
{
    if (!line)
        return -1;
    *line = (DialogueLine){0};
    if (speaker >= 16 || speaker == 12 ||                 /* 190BD */
        !(world.present & (1u << 12)) || (world.actors[12].flags & 16))
        return 0;
    session.speaker = (uint16_t)speaker;
    session.actor_offset = (uint16_t)(offsetof(World, actors) + speaker * sizeof(Actor));
    return overpower_prisoner(line);
}

/* 1932E. A prisoner remembers the fort he described even after it
   becomes visible. Actor 12's dialogue action 8 reveals that site. */
int combat_interrogate(void)
{
    Troop *t = prisoner();
    if (!t || !troop_select(t->id))
        return 0;
    uint16_t other = world.current_production;
    int remembered = other != 0;
    if (!remembered) {
        if (world.nearest_hidden_fort.distance >= 30)
            return 1;
        other = world.nearest_hidden_fort.site;
        t->destination = other;
    }
    if (!valid_site(other) || !valid_site(world.location))
        return 1;
    const Site *origin = site_at(world.location), *target = site_at(other);
    int bearing = travel_bearing(origin->longitude, origin->latitude,
                                 target->longitude, target->latitude);
    uint8_t octant = (uint8_t)(bearing+16) >> 5;
    if (remembered)
        world.accumulated_work = (uint16_t)((world.accumulated_work & 0xff00) | octant);
    else
        world.nearest_hidden_fort.octant = octant;
    economy_location(other);
    session.place = other;
    world.place_name_id = target->region;
    world.place_suffix_id = (uint16_t)(target->name + 12);
    world.direction_text_id = (uint16_t)(218+octant);
    return 1;
}

/* 175EA. Reuse captured troop slots as newly recruitable local groups. */
static void convert_defender(Troop *unit, unsigned site)
{
    unsigned t = troop_offset(unit);
    troop_detach(t, site);
    unit->flags &= 0x7f;
    if (!troop_attach(t, site) || unit->slot >= 8) {
        troop_retire(troop_offset(unit), site);
        return;
    }
    unit->task = 0xa0;
    unsigned value = random_masked(0x0f7f) + 0x1464;
    unit->population = (uint8_t)value;
    unit->morale = (uint8_t)(value >> 8);
    value = random_masked(0x1f1f) + 0xa0a;
    unit->skill[0] = (uint8_t)value;
    unit->skill[1] = (uint8_t)(value >> 8);
    unit->gear = 0;
    unit->flags &= 0xef;
}

/* 17429. An occupied fort remains in transition for two simulation days. */
static void finish_victory(unsigned site, int notify)
{
    Site *place = site_at(site);
    if (notify && site != world.location)
        time_location_message(0xf07, (uint16_t)site);
    int fort = place->type >= 0x28;
    if (fort) {
        place->discovery = 5;
        mark_territory(site);
        place->discovery = (uint8_t)((game_time() >> 4) + 2);
        change_support(4);
        place->flags |= 8;
        unsigned shift = place->region & 15;
        world.liberation_mask = (uint16_t)((0x8000u << shift) | (0x8000u >> (16-shift)));
    } else {
        place->flags &= 0xfd;
    }
    Troop *list[67];
    unsigned n = roster(site, list);
    for (unsigned i = 0; i < n; ++i) {
        Troop *t = list[i];
        if (t->task & 0x80)
            continue;
        if (t == &world.troops[2]) {
            t->task &= 0xdf; /* 175E3 */
            economy_prospect((uint16_t)troop_offset(t));
        } else if (t->task & 0x20) {
            t->task = 0x22;
        } else {
            t->progress |= 4;
            if (fort)
                t->flags |= 32;
            t->morale = (uint8_t)(t->morale > 96 ? 100 : t->morale + 4);
            unsigned prev = t->skill[1];
            t->skill[1] = (uint8_t)(prev > 92 ? 95 : prev + 3);
            if ((t->skill[1] ^ prev) & 0xf0)
                t->flags = (t->flags & 0xfc) | 2;
            if ((t->task & 15) != 4)
                troop_assign(troop_offset(t), 4);
        }
    }
    /* 16616 follows the updated next link after each callback. Moving
       the first defender to the tail ends the conversion pass. */
    int convert = fort;
    unsigned keep = !(world.combat_cycle & 3);
    for (unsigned i = 0; i < n; ++i) {
        Troop *t = list[i];
        if (!(t->task & 0x80) || !(t->flags & 0x80))
            continue;
        if (convert) {
            convert_defender(t, site);
            convert = 0;
        } else if (keep) {
            --keep;
            t->task = 0xac;
            t->flags |= 16;
            t->population = t->gear = 0;
            t->destination = 0;
        } else
            troop_retire(troop_offset(t), site);
    }
    unsigned forts = 0, total = 0;
    for (unsigned i = 0; i < 70; ++i)
        if (world.sites[i].type >= 0x28 && !(world.sites[i].flags & 8)) {
            ++forts;
            total += world.sites[i].spice >> 3;
        }
    world.estimated_enemy_production = (uint16_t)(total + random_range((uint16_t)(total >> 4)));
    if (forts <= 1) {
        world.final_assault_stage = 1;
        world.actors[1].flags &= 0xfd;
        world.actors[2].flags &= 0xfd;
        uint8_t stock = 0;
        for (unsigned i = 0; i < 70; ++i)
            stock += world.sites[i].equipment[5];
        if (stock >= 10)
            place->equipment[5] += stock - 10;
    }
}

/* 1658C enters directly at 17443 when greenery overtakes a fort. */
void combat_capture(uint16_t site)
{
    Site *place = site_at(site);
    if (valid_site(site) && place >= &world.sites[2] && place->type >= 0x28 && !(place->flags & 8))
        finish_victory(site, 0);
}

void combat_arrive(uint16_t t, uint16_t site, unsigned order)
{
    Site *place = site_at(site);
    Troop *unit = troop_at(t);
    if (!valid_site(site) || !unit)
        return;
    if (order == 5) {
        if (place->flags & 128) {
            place->flags &= 0x7f;
            if (world.flight&3) session.flight_map |= 1; /* 15D44 */
            invalidate_map_location(site);
            return;
        }
    } else if (unit->id == place->first_troop) {
        finish_victory(site, 1);
        return;
    }
    engage(site);
}

/* 1668F. A captive or enemy never costs another four charisma. */
static void disable_allied_troop(Troop *unit)
{
    if ((unit->task & 32) || (unit->flags & 128)) return;
    unit->task |= 32;
    unit->gear = 0;
    unit->started = game_time();
    change_support(-4);
}

/* 168DA. 1846C spawns directly: the hidden troop has no old sprite. */
static unsigned reveal_guard(Troop *unit,unsigned site)
{
    (void)site;
    if (!(unit->flags&16)) return 0;
    unit->flags &= 0xef;
    spawn_troop_marker(unit->id);
    return 1;
}

/* 168D2. */
static unsigned reveal_garrison(unsigned site)
{
    return for_each_location_troop(site,reveal_guard);
}

/* 172B0. First report the garrison count, then the average strength.
   A scout inside an occupied fort risks capture on each later turn. */
void combat_scout(uint16_t t)
{
    Troop *unit = troop_at(t);
    /* 16CAF strips the blocked bit before dispatching the occupation. */
    if (!unit || (unit->task & ~0x10) != 5)
        return;
    unsigned site = unit->location;
    if (!valid_site(site))
        return;
    uint16_t elapsed = (uint16_t)(game_time() - unit->started);
    int delay = (int8_t)(80 - unit->skill[1]) >> 1;
    if (!(unit->flags & 64) && (int16_t)elapsed > (delay >> 1)) {
        if (!unit->destination) {
            unit->destination = (uint16_t)reveal_garrison(site);
        }
        if (!unit->destination)
            unit->flags |= 64;
        else if ((int16_t)elapsed > delay) {
            economy_strength((uint16_t)site);
            unit->amount = (uint16_t)(world.hostile_strength / unit->destination);
            unit->flags |= 64;
        }
    }
    if (unit->id != site_at(site)->first_troop && elapsed > (unit->skill[1] >> 1) &&
        (random_word() & 63) >= unit->skill[1])
        disable_allied_troop(unit);
}

/* 173EF, 17552 */
static void strike_enemy(unsigned t, unsigned site)
{
    Troop *unit = troop_at(t);
    unsigned hostile;
    fighters(site, &hostile);
    unsigned attack = troop_strength(t);
    if (hostile)
        attack /= hostile;
    if (attack < 255)
        ++attack;
    Troop *list[67];
    unsigned n = roster(site, list), total = 0, alive = 0;
    for (unsigned i = 0; i < n; ++i) {
        Troop *p = list[i];
        if (!(p->flags & 128))
            continue;
        unsigned damage = losses(list[i], attack);
        total += damage;
        p->population -= (uint8_t)damage;
        if (p->population) {
            ++alive;
        } else {
            p->task |= 32;
            p->flags |= 16;
            if (!random_masked(3)) {
                p->gear &= 0xfb;
                for (unsigned j = 0; j < 8; ++j)
                    if ((p->gear & (0x80 >> j)) && *stock_at(site_at(site), j))
                        --*stock_at(site_at(site), j);
            }
            remove_troop_marker(p->id); /* 17581 */
        }
    }
    unit->destination = (uint16_t)(unit->destination + total);
    if (!alive)
        finish_victory(site, 1);
}

/* 1751D */
static void strike_allies(unsigned t, unsigned site)
{
    Troop *unit = troop_at(t);
    unsigned attack = world.hostile_strength;
    if (world.stationed_allies)
        attack /= world.stationed_allies;
    unsigned damage = losses(unit, attack);
    unit->amount = (uint16_t)(unit->amount + damage);
    unit->population -= (uint8_t)damage;
    if (!unit->population) {
        unit->population = (uint8_t)(random_masked(127) + 30);
        disable_allied_troop(unit);
        unsigned hostile;
        if (!fighters(site, &hostile))
            enemy_victory(site);
    }
}

/* 17399. */
static void resume_training(Troop *unit)
{
    unit->task=4;
}

/* 1739E */
void combat_round(uint16_t t)
{
    /* 16CAF dispatches on the low nibble, so a blocked attacker still
       fights. */
    Troop *unit = troop_at(t);
    if (!unit || (unit->task & 15) != 6)
        return;
    unsigned site = unit->location;
    if (!valid_site(site))
        return;
    world.recent_combat |= 1;
    if (site == site_offset(&world.sites[1])) {
        ++world.final_assault_stage;
        visit_enlisted_troops(site,resume_training);
        remove_enemy_troops(site);
        for (size_t i = 0; i < world_map_size; ++i)
            if ((world_map[i] & 0x30) == 0x30)
                world_map[i] &= 0xef;
        time_location_message(0xf0a, (uint16_t)site);
        return;
    }
    economy_strength((uint16_t)site); /* 173D9 */
    if (!world.hostile_strength)
        finish_victory(site, 1);
    else if ((uint8_t)random_word() < world.force_ratio)
        strike_enemy(t, site);
    else
        strike_allies(t, site);
}

/* 17419 and 17516. Only fighters act during a directed battle. */
static unsigned attack_enemy(Troop *unit,unsigned site)
{
    if (unit->task != 6)
        return 0;
    if (!world.hostile_strength)
        finish_victory(site, 1);
    else
        strike_enemy(troop_offset(unit), site);
    return 0;
}

static unsigned attack_allies(Troop *unit,unsigned site)
{
    if (unit->task==6) strike_allies(troop_offset(unit),site);
    return 0;
}

/* 17373..1738F. Each iteration selects one palette flash and
   returns the wait in IRQ ticks. Do not draw the next value until
   the animation callback has run during this wait. */
static unsigned flashes;
static uint16_t flash_draws[20];

/* Port: offscreen playback after combat_battle reuses the actual
   17373 selections without consuming another twenty random numbers. */
unsigned combat_flash_draw(unsigned i)
{
    return i<flashes ? flash_draws[i] : 0;
}

unsigned combat_flash(void)
{
    if (flashes==20) return 0;
    uint16_t r=random_masked(0x201);
    flash_draws[flashes++]=r;
    session.battle_effect=(r&1) ? 17 : 11;
    return 40+(r>>8);
}

int combat_end_battle(int display)
{
    if (!session.combat_active) return 0;
    /* Port: skipped presentation still issues every flash request. */
    while (flashes<20) combat_flash();
    session.combat_active=0; /* 17391 */
    return finish_battle_update(display); /* 17396 */
}

/* 17317. A player-directed engagement picks one side for all 16 passes. */
void combat_begin_battle(void)
{
    uint16_t site = (uint16_t)world.location;
    if (!valid_site(site))
        return;
    session.combat_active = 1;
    economy_strength(site);
    unsigned hostile = world.hostile_strength, friendly = world.allied_strength;
    int attack = (uint8_t)random_word() < world.force_ratio;
    for (unsigned pass = 0; pass < 16; ++pass) {
        economy_strength(site);
        for_each_location_troop(site,attack ? attack_enemy : attack_allies);
        if (!world.hostile_strength || !world.allied_strength)
            break;
    }
    economy_strength(site);
    hostile -= world.hostile_strength;
    friendly -= world.allied_strength;
    world.hostile_losses = (uint16_t)hostile;
    world.allied_losses = (uint16_t)friendly;
    flashes=0;
}

/* Port: direct simulation callers do not present the twenty waits. */
void combat_battle(void)
{
    combat_begin_battle();
    combat_end_battle(0);
}

/* 1627E and 160F8. The remote map query does not change Paul's battle
   state. Balance compares the fraction of each side that remains. */
int combat_balance(unsigned site)
{
    Site *place = site_at(site);
    if (!valid_site(site))
        return -1;
    if (!(place->flags & 2)) {
        unsigned hostiles;
        if (place->type < 0x28 || (place->flags & 8) || !fighters(site, &hostiles))
            return -1;
    }
    Troop *list[67];
    unsigned n = roster(site, list), a = 0, b = 0, lost_a = 0, lost_b = 0;
    for (unsigned i = 0; i < n; ++i) {
        Troop *t = list[i];
        if (t->flags & 128)
            b += t->population;
        else if (t->task == 6) {
            a += t->population;
            lost_a += t->amount;
            lost_b += t->destination;
        }
    }
    int x = a ? (int)((a << 8) / (a + lost_a)) : 0;
    int y = b ? (int)((b << 8) / (b + lost_b)) : 0;
    int high = x > y ? x : y;
    /* 16138 builds the dividend with CWD and two exchanges, so the low
       byte of a negative difference is 0xff rather than zero. */
    int diff = x - y;
    int balance = high ? (diff * 256 + (diff < 0 ? 255 : 0)) / high : 0;
    return (uint8_t)(128 + (balance >> 1));
}

/* 1503C and 16144. Only entering a fort can trigger the loss here. */
void combat_refresh(void)
{
    unsigned site = world.location;
    world.battle_balance = world.battle = 0;
    if (!valid_site(site))
        return;
    int balance = combat_balance(site);
    if (balance < 0) {
        unsigned hostiles;
        if (site_at(site)->type >= 0x28 && !(site_at(site)->flags & 8) &&
            !fighters(site, &hostiles) && hostiles)
            session.defeat = 4;
        return;
    }
    world.battle = 1;
    world.battle_balance = (uint8_t)(balance | 1);
    unsigned type = site_at(site)->type;
    world.battle_sprites[0] = type < 32 ? 0x2f : type < 40 || type == 48 ? 0x30 : 0x33;
}

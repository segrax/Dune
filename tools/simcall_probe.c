/* Direct calls for check_simcall.py. Each record names a DOS entry and its
   registers, then holds the state before and after the matching C routine
   and the registers or flags the DOS routine must return. The states are
   the varied mid-game positions of sim_state.h, advanced a few phases. */
#include "sim_state.h"
#include "combat.h"
#include "dos_image.h"
#include "economy.h"
#include "mixer.h"
#include "music.h"
#include "simcall.h"
#include "battle.h"
#include "play.h"
#include "tables.h"
#include "timegame.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 160 };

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

/* A marching troop with its destination; stationary troops start out
   through the C departure first. */
static unsigned marching_troop(void)
{
    for (unsigned n = 0; n < 16; ++n) {
        unsigned t = any_troop();
        if (!t)
            return 0;
        if (troop_at(t)->task & 0x40)
            return t;
        if (troop_at(t)->flags & 0x80 || t == 0x8e0)
            continue;
        troop_at(t)->task = (uint8_t)((troop_at(t)->task & 0x2f) | (rnd(3) ? 0 : 0x80));
        if (troop_depart((uint16_t)t, (uint16_t)any_site()) && (troop_at(t)->task & 0x40))
            return t;
    }
    return 0;
}

/* Orders, morale, flags and gear that select the departure branches. */
static void vary_troop(unsigned t)
{
    static const uint8_t tasks[] = { 0, 1, 2, 4, 5, 6, 6, 6, 7, 8, 9, 10, 0x26, 0x86, 0xa0 };
    Troop *unit = troop_at(t);
    if (rnd(2))
        unit->task = (uint8_t)(tasks[rnd(sizeof tasks)] | (unit->task & 0x40));
    unit->morale = (uint8_t)rnd(16);
    unit->flags ^= (uint8_t)(rnd(3) ? 0 : 0x10);
    unit->terrain = (uint8_t)rnd(256);
}

/* 184A6: SI troop, DI destination. */
static void depart_case(void)
{
    unsigned t = rnd(3) ? any_troop() : marching_troop();
    if (!t)
        return;
    vary_troop(t);
    unsigned target = any_site();
    Site *s = site_at(target);
    if (rnd(3) == 0) {
        s->flags ^= 2;
        site_at(troop_at(t)->location)->flags |= (uint8_t)(rnd(2) ? 2 : 0);
    }
    if (rnd(3) == 0 && site_at(troop_at(t)->location)) {
        /* A battle the troop leaves with one or no friendly fighter
           left ends at 184EB. */
        Site *source = site_at(troop_at(t)->location);
        source->flags |= 2;
        for (unsigned id = source->first_troop, n = 0; id && id <= 67 && n < 67;
             id = world.troops[id - 1].next, ++n) {
            Troop *other = &world.troops[id - 1];
            if (other == troop_at(t))
                continue;
            other->flags = (uint8_t)((other->flags & 0x7f) | (rnd(2) ? 0x80 : 0));
            if (rnd(2))
                other->task = 6;
        }
    }
    if (t == 0x8e0 && rnd(2)) {
        world.prospector_route[0] = (uint16_t)(rnd(2) ? troop_at(t)->location : target);
        world.prospector_route[1] = (uint16_t)(rnd(2) ? 0 : any_site());
        world.prospector_route[2] = 0;
    }
    begin(0x184a6, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)target, 0 } });
    call_depart(t, target);
    end(0, NULL);
}

/* A troop removed from its site list, as 1858C leaves it. */
static unsigned detached_troop(int march)
{
    unsigned t = any_troop();
    if (!t || (troop_at(t)->task & 0x40))
        return 0;
    if (!troop_detach(t, troop_at(t)->location))
        return 0;
    if (march)
        troop_at(t)->task |= 0x40;
    return t;
}

/* 1851F: SI troop, DI site. CL returns the slot. */
static void attach_case(void)
{
    unsigned t = detached_troop(0);
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    if (rnd(4) == 0)
        troop_at(t)->flags ^= 0x80;
    begin(0x1851f, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    troop_attach(t, site);
    end(1, (Reg[]){ { CX, troop_at(t)->slot, 0xff } });
}

/* 183BC: SI troop, DI site, on arrival. */
static void finish_march_case(void)
{
    unsigned t = detached_troop(1);
    if (!t)
        return;
    if (rnd(3) == 0)
        troop_at(t)->task ^= 0x80;
    unsigned site = troop_at(t)->location;
    begin(0x183bc, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    call_finish_march(t, site);
    end(0, NULL);
}

/* 18357: SI marching troop at its destination. */
static void arrive_case(void)
{
    unsigned t = marching_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    static const uint8_t orders[] = { 0, 2, 3, 4, 5, 6, 7, 8, 11 };
    unit->task = (uint8_t)((unit->task & 0xf0) | orders[rnd(sizeof orders)]);
    world.flight ^= (uint8_t)rnd(4); /* 15D44 marks the flight map */
    Site *s = site_at(unit->location);
    switch (rnd(4)) {
    case 0: s->flags ^= 2; break;
    case 1: s->flags ^= 0x80; break;
    case 2: s->first_troop = 0; break;
    }
    /* Carriers always hold a home site (17F90 sets it with the order). */
    if ((unit->task & 3) == 3) {
        unit->amount = (uint16_t)rnd(8) | (uint16_t)(0x80u >> rnd(8)) << 8;
        unit->destination = (uint16_t)(rnd(4) ? any_site() : unit->location);
    }
    begin(0x18357, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    arrive_at_site(t, unit->location);
    end(0, NULL);
}

/* 18308: SI marching troop, four or eight substeps. */
static void step_case(void)
{
    unsigned t = marching_troop();
    if (!t)
        return;
    if (rnd(2))
        troop_at(t)->gear ^= 0x40;
    world.combat_cycle = (uint16_t)rnd(65536);
    begin(0x18308, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    troop_step(troop_at(t)->id);
    end(0, NULL);
}

/* 16EBF: SI troop whose site resumes its suspended orders. */
static void resume_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    for (unsigned id = site_at(site)->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *unit = &world.troops[id - 1];
        unit->terrain ^= (uint8_t)(rnd(2) ? 0x10 : 0);
        id = unit->next;
    }
    begin(0x16ebf, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    call_resume_suspended_orders(site);
    end(0, NULL);
}

/* 183FD: DI site. */
static void engage_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    for (unsigned id = site_at(site)->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *unit = &world.troops[id - 1];
        if (rnd(2))
            vary_troop(troop_offset(unit));
        id = unit->next;
    }
    begin(0x183fd, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    call_engage(site);
    end(0, NULL);
}

/* 17429: SI arriving troop, DI site. Victory at a sietch or fort. */
static void victory_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    Site *s = site_at(site);
    if (rnd(2))
        s->type = (uint8_t)(0x28 + rnd(8));
    s->flags = (uint8_t)((s->flags & 0xf5) | (rnd(2) ? 2 : 0));
    for (unsigned id = s->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *unit = &world.troops[id - 1];
        if (unit != &world.troops[2] || rnd(2)) {
            if (rnd(3) == 0)
                unit->flags |= 0x80;
            vary_troop(troop_offset(unit));
            if (unit->flags & 0x80)
                unit->task |= 0x80;
            unit->skill[1] = (uint8_t)rnd(100);
        }
        id = unit->next;
    }
    if (rnd(4) == 0)
        for (unsigned i = 2; i < 70; ++i)
            if (world.sites[i].type >= 0x28 && &world.sites[i] != s && rnd(4))
                world.sites[i].flags |= 8;
    world.combat_cycle = (uint16_t)rnd(65536);
    begin(0x17429, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    call_finish_victory(site);
    end(0, NULL);
}

/* 16DBB: DI liberated site. */
static void liberate_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    Site *s = site_at(site);
    for (unsigned id = s->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *unit = &world.troops[id - 1];
        unit->flags ^= (uint8_t)(rnd(2) ? 0x20 : 0);
        if (rnd(3) == 0) {
            unit->flags |= 0x80;
            unit->task |= 0x80;
        }
        id = unit->next;
    }
    if (rnd(2)) {
        world.mode = 0x80;
        world.site = (uint8_t)((s - world.sites) + 1);
        world.location = (uint16_t)site;
        world.room = (uint8_t)(1 + rnd(4));
    }
    begin(0x16dbb, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    combat_liberate(site);
    end(0, NULL);
}

/* 12017: DI target and BP origin. */
static void target_case(void)
{
    uint16_t source = 0;
    for (unsigned i = 0; i < 67; ++i)
        if (world.troops[i].flags & 0x80 && rnd(2))
            world.troops[i].task = (uint8_t)(rnd(2) ? 0x80 : 0xa0);
    begin(0x12017, 0, NULL);
    uint16_t target = combat_target(&source);
    end(3, (Reg[]){ { DI, target, 0xffff }, { BP, source, 0xffff }, { ZF, !target, 1 } });
}

/* 16C15: SI troop. Carry clear for an eligible order. */
static void work_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    static const uint8_t orders[] = { 0, 0, 1, 2, 4, 8, 8, 9 };
    Troop *unit = troop_at(t);
    unit->task = (uint8_t)((unit->task & 0xf0) | orders[rnd(sizeof orders)]);
    unit->terrain = (uint8_t)(rnd(2) ? 0 : rnd(256));
    unit->gear = (uint8_t)rnd(256);
    begin(0x16c15, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    int eligible = economy_work((uint16_t)t);
    end(1, (Reg[]){ { CF, !eligible, 1 } });
}

/* 16D7B: SI troop on the daily skill boundary or not. */
static void decay_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    unit->status = (uint8_t)rnd(256);
    unit->terrain = (uint8_t)rnd(256);
    unit->task = (uint8_t)rnd(16);
    for (unsigned k = 0; k < 3; ++k)
        unit->skill[k] = (uint8_t)rnd(3);
    if (rnd(4))
        world.ticks &= 0xffc0;
    begin(0x16d7b, 1, (Reg[]){ { SI, (uint16_t)t, 0 } });
    call_decay_unused_skills(t);
    end(0, NULL);
}

/* 1767D: SI nursery worker, DI site. */
static void nursery_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    unit->task = 10;
    Site *s = site_at(unit->location);
    s->equipment[6] = (uint8_t)(rnd(2) ? 0 : rnd(4));
    world.nursery_progress = (uint8_t)(rnd(2) ? 255 : rnd(256));
    begin(0x1767d, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, unit->location, 0 } });
    ecology_work(t, unit->location);
    end(0, NULL);
}

/* 17F90: SI troop, BX item. */
static void supply_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned item = rnd(7);
    for (unsigned k = rnd(4); k--;) {
        unsigned c = marching_troop();
        if (!c)
            break;
        Troop *carrier = troop_at(c);
        carrier->task = (uint8_t)((carrier->task & 0xfc) | 3);
        carrier->amount = (uint16_t)(rnd(2) ? item : rnd(7));
        carrier->destination = (uint16_t)any_site();
    }
    if (rnd(2))
        world.last_site = (uint16_t)any_site();
    /* A nearby candidate whose stock 18018 reduces by carriers leaving
       it and, at the last site, by the aircraft (18059). */
    const Site *home = site_at(troop_at(t)->location);
    for (unsigned n = 0; n < 16 && rnd(4); ++n) {
        Site *c = &world.sites[2 + rnd(site_count() - 2)];
        int dx = abs((int16_t)(c->longitude - home->longitude)) >> 8;
        int dy = abs(c->latitude - home->latitude);
        if (c == home || (c->flags & 0x80) || c->type >= 0x28 || dx >= 50 || dy >= 50)
            continue;
        c->equipment[item] = (uint8_t)rnd(3);
        c->equipment[1] = (uint8_t)rnd(3);
        for (unsigned k = 1 + rnd(3); k--;) {
            unsigned id = 1 + rnd(67);
            Troop *carrier = &world.troops[id - 1];
            if (!carrier->id || carrier == troop_at(t))
                continue;
            /* Keep the site lists consistent: carriers march. */
            if (!(carrier->task & 0x40) && !troop_detach(troop_offset(carrier), carrier->location))
                continue;
            carrier->task = (uint8_t)((carrier->task & 0xbc) | 0x43);
            carrier->location = (uint16_t)site_offset(c);
            carrier->destination = (uint16_t)(rnd(4) ? any_site() : site_offset(c));
            carrier->amount = (uint16_t)(rnd(3) ? item : rnd(7));
        }
        if (rnd(2))
            world.last_site = (uint16_t)site_offset(c);
        break;
    }
    world.stage = (uint8_t)(rnd(2) ? 0x40 : 0x58);
    begin(0x17f90, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { BX, (uint16_t)item, 0 } });
    call_closest_supply(troop_at(t)->location, item);
    end(0, NULL);
}

/* 11C46 and 11D10 on the merchant and the hostile troop states. */
static void day_case(void)
{
    for (unsigned i = 0; i < 6 && world.merchants[i].region < 20; ++i) {
        Merchant *m = &world.merchants[i];
        m->flags ^= (uint8_t)(rnd(2) ? 8 : 0);
        for (unsigned j = 0; j < 10; ++j)
            m->inventory[j] = (uint8_t)(rnd(2) ? 0 : rnd(256));
    }
    world.previous_stage = (uint8_t)(rnd(2) ? world.stage : rnd(256));
    begin(0x11c46, 0, NULL);
    call_update_day();
    end(0, NULL);
    for (unsigned i = 0; i < 67; ++i)
        if (rnd(4) == 0)
            world.troops[i].population = (uint8_t)(rnd(2) ? 199 + rnd(3) : rnd(3));
    world.combat_cycle = (uint16_t)rnd(65536);
    begin(0x11d10, 0, NULL);
    call_grow_flagged_troops();
    end(0, NULL);
}

/* 1DA25 with BP period and SI handler, 1DA5F with SI handler, 1DA53. */
static void callback_case(void)
{
    static const uint16_t handlers[] = { 0x6b34, 0xc0b6, 0x3916, 0x0b45 };
    uint16_t handler = handlers[rnd(4)];
    unsigned op = rnd(5);
    runtime.callbacks.frame = 0;
    if (op < 3) {
        uint16_t period = (uint16_t)rnd(100);
        begin(0x1da25, 2, (Reg[]){ { BP, period, 0 }, { SI, handler, 0 } });
        add_timed_callback(period, handler, NULL);
    } else if (op < 4) {
        begin(0x1da5f, 1, (Reg[]){ { SI, handler, 0 } });
        remove_timed_callback(handler);
    } else {
        session.sky_delay = (uint8_t)rnd(64);
        begin(0x1da53, 0, NULL);
        clear_timed_callbacks();
    }
    end(0, NULL);
    /* The same calls from inside the callback at index i of 1D9D2, whose
       saved si (entry address) and cx (entries left) sit at DS:F000. */
    unsigned count = runtime.callbacks.count;
    if (!count)
        return;
    unsigned i = rnd(count), left = count - i, add = rnd(2);
    uint16_t period = (uint16_t)rnd(100);
    handler = runtime.callbacks.entries[rnd(count)].handler;
    if (rnd(4) == 0)
        handler = handlers[rnd(4)];
    runtime.callbacks.frame = 0xf000;
    Reg frame[] = { { BP, period, 0 }, { SI, handler, 0 },
                    { MEM, (uint16_t)(0xdc6c + 6 * i), 0xf000 }, { MEM, (uint16_t)left, 0xf002 } };
    begin(add ? 0x1da25 : 0x1da5f, 4, frame);
    call_in_dispatch((int)add, period, handler, 0xf000, &i, &left);
    end(2, (Reg[]){ { MEM, (uint16_t)(0xdc6c + 6 * i), 0xf000 }, { MEM, (uint16_t)left, 0xf002 } });
    runtime.callbacks.frame = 0;
}

/* 126DA with AX code reaches 1272F when the transmission queue is full. */
static void transmission_case(void)
{
    world.transmission_count = (uint8_t)(rnd(3) ? 10 : rnd(11));
    for (unsigned i = 0; i < 10; ++i)
        ((uint16_t *)world.transmissions)[i] = (uint16_t)(0x200 + rnd(40));
    world.story_flags |= 1;
    unsigned code = 0x200 + rnd(48);
    begin(0x126da, 1, (Reg[]){ { AX, (uint16_t)code, 0 } });
    queue_message(code, 0);
    end(0, NULL);
}

/* 180C8 clears the pending prospector route. */
static void route_case(void)
{
    for (unsigned i = 0; i < 3; ++i)
        session.route[i] = (uint16_t)any_site();
    session.route_count = (uint8_t)rnd(4);
    begin(0x180c8, 0, NULL);
    troop_route_clear();
    end(0, NULL);
}

/* 1D9D2 on entries whose handlers are the bare RET at 8326. CE7A holds
   the low word of the tick counter. */
static void dispatch_case(void)
{
    TimedCallbacks *list = &runtime.callbacks;
    list->count = (uint16_t)rnd(21);
    for (unsigned i = 0; i < list->count; ++i) {
        TimedCallback *entry = &list->entries[i];
        entry->period = (uint16_t)(rnd(4) ? rnd(200) : 0);
        entry->elapsed = (uint16_t)rnd(entry->period + 8u);
        entry->handler = 0x8326;
    }
    list->frame = 0;
    list->last_tick = (uint16_t)rnd(65536);
    runtime.ticks = (uint16_t)(list->last_tick + rnd(rnd(2) ? 8 : 400));
    begin(0x1d9d2, 1, (Reg[]){ { MEM, (uint16_t)runtime.ticks, 0xce7a } });
    call_dispatch();
    end(0, NULL);
}

/* 1B2B9 on the pause nesting byte. */
static void pause_case(void)
{
    ui.time_paused = (uint8_t)(rnd(2) ? rnd(3) : 255);
    begin(0x1b2b9, 0, NULL);
    pause_game_time();
    end(0, NULL);
}

/* 171EF: SI troop, DI site. Disrupted training reaches 1727D. */
static void train_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    Troop *unit = troop_at(t);
    Site *place = site_at(unit->location);
    if (rnd(4))
        place->flags |= 4;
    unit->amount = (uint16_t)(rnd(2) ? 0xff00 | rnd(3) : rnd(65536));
    unit->destination = (uint16_t)rnd(3);
    unit->skill[1] = (uint8_t)(rnd(2) ? 64 + rnd(3) : rnd(100));
    for (unsigned id = place->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *p = &world.troops[id - 1];
        p->terrain ^= (uint8_t)(rnd(2) ? 0x40 : 0);
        id = p->next;
    }
    begin(0x171ef, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, unit->location, 0 } });
    economy_train(unit, place);
    end(0, NULL);
}

/* 1627E: DI site. Carry set while a battle goes on there. */
static void balance_case(void)
{
    unsigned t = any_troop();
    unsigned site = t ? troop_at(t)->location : any_site();
    Site *s = site_at(site);
    switch (rnd(4)) {
    case 0: s->flags ^= 2; break;
    case 1: s->flags ^= 8; break;
    case 2: s->type = (uint8_t)(0x28 + rnd(8)); break;
    }
    for (unsigned id = s->first_troop, n = 0; id && id <= 67 && n < 67; ++n) {
        Troop *p = &world.troops[id - 1];
        if (rnd(3) == 0)
            p->task = (uint8_t)(rnd(2) ? 6 : 0x26);
        id = p->next;
    }
    begin(0x1627e, 1, (Reg[]){ { DI, (uint16_t)site, 0 } });
    int balance = combat_balance(site);
    end(1, (Reg[]){ { CF, balance >= 0, 1 } });
}

/* 129F0: AX code, DI site, on a full or partly full queue at 1190. */
static void location_message_case(void)
{
    world.story_flags ^= (uint8_t)(rnd(4) ? 0 : 1);
    world.location_message_count = (uint8_t)(rnd(2) ? 10 : rnd(11));
    for (unsigned i = 0; i < 40; i += 4) {
        uint16_t code = (uint16_t)(0xf00 + rnd(16)), site = (uint16_t)any_site();
        memcpy(world.location_messages + i, &code, 2);
        memcpy(world.location_messages + i + 2, &site, 2);
    }
    uint16_t code = (uint16_t)(0xf00 + rnd(16)), site = (uint16_t)any_site();
    if (rnd(4) == 0)
        memcpy(&code, world.location_messages + 4 * rnd(10), 2),
        memcpy(&site, world.location_messages + 2 + 4 * rnd(10), 2);
    begin(0x129f0, 2, (Reg[]){ { AX, code, 0 }, { DI, site, 0 } });
    time_location_message(code, site);
    end(0, NULL);
}

/* 16515: DI site. A wide ecology circle may reach another site and
   capture a fort (1656E). */
static void mark_case(void)
{
    unsigned site = any_site();
    Site *s = site_at(site);
    const Site *centre = site_at(any_site());
    if (rnd(2)) {
        s->ecology_longitude = centre->longitude;
        s->ecology_latitude = (int8_t)centre->latitude;
    }
    s->discovery = (uint8_t)rnd(rnd(2) ? 6 : 24);
    for (unsigned i = 2; i < 70; ++i)
        if (rnd(3) == 0)
            world.sites[i].flags &= 0xf7;
    session.trail_pattern = (uint8_t)rnd(256);
    if (rnd(2)) {
        /* Put another fort on a cell of the circle so 1656E captures it. */
        static uint8_t map_copy[MAP_SIZE];
        static World world_copy;
        static Session session_copy;
        memcpy(map_copy, world_map, MAP_SIZE);
        world_copy = world;
        session_copy = session;
        mark_ecology(site);
        unsigned cells[64], n = 0;
        for (unsigned i = 0; i < MAP_SIZE && n < 64; ++i)
            if (world_map[i] != map_copy[i])
                cells[n++] = i;
        memcpy(world_map, map_copy, MAP_SIZE);
        world = world_copy;
        session = session_copy;
        if (n) {
            unsigned pos = cells[rnd(n)];
            Site *fort = &world.sites[2 + rnd(68)];
            if (fort != s) {
                fort->tile = (uint16_t)pos;
                fort->type = (uint8_t)(0x28 + rnd(8));
                world_map[pos] = (uint8_t)((world_map[pos] & 0x8f) | 0x40 | (rnd(2) ? 0x20 : 0));
            }
        }
    }
    begin(0x16515, 1, (Reg[]){ { DI, (uint16_t)site, 0 } });
    mark_ecology(site);
    end(0, NULL);
}

/* 170CC: SI prospector, DI site. */
static void prospect_case(void)
{
    unsigned t = rnd(2) ? 0x8e0 : any_troop();
    if (!t || !world.troops[(t - 0x8aa) / 27].id || (troop_at(t)->task & 0x40))
        return;
    Troop *unit = troop_at(t);
    unsigned site = unit->location;
    if (!site_at(site) || site_at(site) == &world.retired_troop_site)
        return;
    Site *place = site_at(site);
    place->flags = (uint8_t)(place->flags & 0xbc) | (uint8_t)(rnd(4) == 0 ? 0x40 : 0) |
                   (uint8_t)rnd(2) | (uint8_t)(rnd(5) == 0 ? 2 : 0);
    unit->task = (uint8_t)((unit->task & 0xe0) | 1 | (rnd(3) ? 0 : 0x10));
    unit->destination = (uint16_t)(rnd(2) ? 0 : rnd(40));
    unit->started = (uint16_t)(world.ticks - rnd(60));
    session.display_flags ^= (uint8_t)(rnd(2) ? 0x40 : 0);
    if (rnd(2))
        session.contact_troop = (uint16_t)t;
    if (rnd(2)) {
        world.prospector_route[0] = (uint16_t)any_site();
        world.prospector_route[1] = (uint16_t)(rnd(2) ? any_site() : 0);
        world.prospector_route[2] = 0;
    }
    begin(0x170cc, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { DI, (uint16_t)site, 0 } });
    call_prospect(t, site);
    end(0, NULL);
}

/* 16AD4: SI troop, CL order, at the palace nursery 7C8 at times. */
static void assign_case(void)
{
    unsigned t = any_troop();
    if (!t || (troop_at(t)->task & 0x40))
        return;
    Troop *unit = troop_at(t);
    unsigned job = rnd(2) ? 8 : rnd(12);
    if (rnd(3) == 0 && troop_detach(t, unit->location)) {
        unit->location = 0x7c8;
        troop_attach(t, 0x7c8);
        site_at(0x7c8)->equipment[6] = (uint8_t)rnd(2);
    }
    if (rnd(3) == 0)
        ui.selected_troop = unit->id;
    begin(0x16ad4, 2, (Reg[]){ { SI, (uint16_t)t, 0 }, { CX, (uint16_t)job, 0 } });
    troop_assign(t, job);
    end(0, NULL);
}

/* 13EFE: DH location type, DL room. SI addresses the 5-byte link in the
   palace graph (world) or the static graphs at 1261 through 13C4. The
   palace exits change with the plot, so they are varied. */
static void room_link_case(void)
{
    unsigned type = rnd(49), rooms = 0;
    while (room_link(type, rooms + 1))
        ++rooms;
    if (!rooms)
        return;
    for (unsigned i = 0; i < 12; ++i)
        if (rnd(4) == 0)
            world.palace_rooms[i].exits[rnd(4)] = (int8_t)(rnd(14) - 1);
    unsigned room = 1 + rnd(rooms);
    begin(0x13efe, 1, (Reg[]){ { DX, (uint16_t)(type << 8 | room), 0 } });
    const RoomLink *link = room_link(type, room);
    uint16_t offset = (uint16_t)(room_graphs[type] + sizeof *link * (room - 1));
    end(2, (Reg[]){ { SI, offset, 0xffff },
                    { DATA, sizeof *link, 0, (const uint8_t *)link, 0x20000u + offset } });
}

/* 1388D on an outdoor draw, with a fade running or not and a sky bank
   that is or is not the current one. check_simcall.py replaces the
   palette writers: 1398C (apply now) sets DS:F604 and 139B9 (retarget
   the fade) sets DS:F605. */
static void sky_case(void)
{
    static const uint8_t delays[] = { 0, 0, 1, 17, 48, 64 };
    Session saved = session;
    session.sky_delay = delays[rnd(sizeof delays)];
    session.sky = (uint8_t)(rnd(2) ? game_sky() : rnd(32));
    unsigned delay = session.sky_delay, sky = session.sky;
    begin(0x1388d, 1, (Reg[]){ { MEM, 0, 0xf604 } });
    enable_outdoor_sky();
    unsigned retarget = delay && session.sky != sky;
    end(1, (Reg[]){ { MEM, (uint16_t)(!session.sky_delay | retarget << 8), 0xf604 } });
    time_sky_handler(NULL);
    session = saved;
}

/* The attack launch state: the DS:4856 record and the moving sprite list
   at 3CBE (count) and 3CC0 (11h-byte entries). ATTACK.HSQ is the sheet at
   9000:0000 through DBB0, as 1C13B would select it. */
enum { ATTACK_RECORD = 0x4856 - 0x46d6, ATTACK_SHEET = 0x90000 };

static uint16_t attack_list[1 + 17 * 8];

static void random_attack(unsigned n)
{
    uint8_t *r = (uint8_t *)&session + ATTACK_RECORD, *list = (uint8_t *)(attack_list + 1);
    for (unsigned i = 0; i < 8; ++i)
        r[i] = (uint8_t)rnd(256);
    if (rnd(4))
        r[1] = 0;
    else
        r[1] &= 7;
    r[0] &= 15;
    for (unsigned i = 0; i < 17 * n; ++i)
        list[i] = (uint8_t)rnd(256);
    for (unsigned i = 0; i < n; ++i) {
        uint8_t *e = list + 17 * i;
        e[8] = (uint8_t)rnd(46);
        e[9] = 0;
        e[12] = e[15] = e[16] = 0;
        e[13] &= 31;
        e[14] &= 31;
    }
    attack_list[0] = (uint16_t)n;
    call_attack_import(list, n);
}

static void attack_regs(Reg *regs, const uint8_t *sheet, size_t n)
{
    regs[0] = (Reg){ MEM, (uint16_t)(sheet[0] | sheet[1] << 8), 0xdbb0 };
    regs[1] = (Reg){ MEM, ATTACK_SHEET >> 4, 0xdbb2 };
    regs[2] = (Reg){ DATA, (uint16_t)n, 0, sheet, ATTACK_SHEET };
    regs[3] = (Reg){ DATA, (uint16_t)(2 + 17 * attack_list[0]), 0,
                     (const uint8_t *)attack_list, 0x23cbe };
}

/* 10C3B: SI 4856. A new salvo or the next shot of one, during combat
   (473A, 10C62) or not, on any combat cycle so the curving shots also
   clamp below zero (10CB7) and above 63 (10CC0). */
static void launch_case(void)
{
    size_t n;
    const uint8_t *sheet = call_attack_sheet(&n);
    if (!sheet || n > 0xffff)
        return;
    Session saved = session;
    uint16_t cycle = world.combat_cycle;
    session.combat_active = (uint8_t)rnd(2);
    world.combat_cycle = (uint16_t)rnd(0x10000);
    random_attack(rnd(4));
    if (rnd(3) == 0) {
        /* A curving salvo near either end of its arc. */
        uint8_t *r = (uint8_t *)&session + ATTACK_RECORD;
        r[1] = (uint8_t)(1 + rnd(7));
        r[2] |= 16;
        r[3] = (uint8_t)(rnd(2) ? 0xc0 | rnd(10) : 0x40 | (54 + rnd(10)));
        call_attack_import((const uint8_t *)(attack_list + 1), attack_list[0]);
    }
    Reg regs[5];
    attack_regs(regs, sheet, n);
    regs[4] = (Reg){ SI, 0x4856, 0 };
    begin(0x10c3b, 5, regs);
    call_launch();
    attack_list[0] = (uint16_t)call_attack_export((uint8_t *)(attack_list + 1));
    end(1, (Reg[]){ { DATA, (uint16_t)(2 + 17 * attack_list[0]), 0,
                      (const uint8_t *)attack_list, 0x23cbe } });
    session = saved;
    world.combat_cycle = cycle;
}

/* 10ACD on a live attack page, entered afresh or redrawn: the launch
   record is cleared and 10B45 reinstalled every three ticks. The tile,
   sprite, page and effect calls are drawn by check_attack.py and return
   here at once. */
static void attack_case(void)
{
    size_t n;
    const uint8_t *sheet = call_attack_sheet(&n);
    if (!sheet || n > 0xffff || runtime.callbacks.count >= 19)
        return;
    World world_saved = world;
    Session saved = session;
    TimedCallbacks callbacks = runtime.callbacks;
    static const uint8_t sprites[12] = { 0, 0, 76, 0, 0, 0, 1, 0, 0, 0, 134, 0 };
    memcpy(world.battle_sprites, sprites, sizeof sprites);
    world.battle_sprites[0] = (uint8_t)(47 + rnd(6));
    if (rnd(2))
        call_start_attack();
    random_attack(call_attack_fresh() ? 0 : rnd(3));
    Reg regs[4];
    attack_regs(regs, sheet, n);
    begin(0x10acd, 4, regs);
    int ok = call_start_attack();
    attack_list[0] = (uint16_t)call_attack_export((uint8_t *)(attack_list + 1));
    end(2, (Reg[]){ { MEM, ok ? 0xc827 : 0, 0x2786 },
                    { DATA, (uint16_t)(2 + 17 * attack_list[0]), 0,
                      (const uint8_t *)attack_list, 0x23cbe } });
    battle_close();
    world = world_saved;
    session = saved;
    runtime.callbacks = callbacks;
}

/* 17317 up to the 11B8D tail: sixteen rounds at 114E, then twenty
   flash draws. check_simcall.py returns from the waits at DDB0. */
static void battle_case(void)
{
    unsigned t = any_troop();
    if (!t)
        return;
    unsigned site = troop_at(t)->location;
    Site *place = site_at(site);
    for (unsigned id = place->first_troop, n = 0; id && id <= 67 && n < 67;
         id = world.troops[id - 1].next, ++n)
        if (rnd(3) == 0)
            world.troops[id - 1].flags ^= 0x80;
    world.location = (uint16_t)site;
    begin(0x17317, 0, NULL);
    combat_begin_battle();
    while (combat_flash())
        ;
    session.combat_active = 0; /* 17391 */
    end(0, NULL);
}

/* The mixer settings the speech and music drivers receive. DBC8 holds
   the device bits of both drivers (low byte speech, high byte music).
   check_simcall.py points the driver entry at DRIVER, which stores AX at
   DS:F600 and BX at DS:F602. */
enum { DRIVER = 0xf500, DRIVER_AX = 0xf600, DRIVER_BX = 0xf602 };

static unsigned control_word(const MixerControl *c)
{
    return c->level | c->enabled << 8;
}

/* The C side of DRIVER: the registers music.c passes to the driver. */
static uint16_t driver_ax, driver_bx;
static uint8_t record_start(const uint8_t *song, size_t size, uint8_t once)
{
    (void)song, (void)size, (void)once;
    return 0;
}
static uint8_t record_none(void) { return 0; }
static uint8_t record_fade(uint16_t duration, uint8_t level, uint8_t pan)
{
    driver_ax = duration, driver_bx = (uint16_t)(level | pan << 8);
    return 0;
}
static uint8_t record_tick(uint16_t *bar, uint16_t *left)
{
    (void)bar, (void)left;
    return 0;
}
static void record_volume(uint8_t level, uint8_t pan) { driver_ax = (uint16_t)(level | pan << 8); }
static const MusicDriver recorder = { record_start, record_none, record_none,
                                      record_fade, record_tick, record_volume };

static void mixer_case(void)
{
    static const uint8_t devices[] = { 0, 1, 5, 9, 13, 4, 12 };
    unsigned speech = devices[rnd(sizeof devices)], music = devices[rnd(sizeof devices)];
    unsigned bits = speech | music << 8, entry = rnd(5);
    Interface saved = ui;
    for (unsigned i = 0; i < 3; ++i) {
        ui.volume[i].level = (uint8_t)rnd(256);
        ui.volume[i].enabled = (uint8_t)rnd(2);
        ui.pan[i].level = (uint8_t)rnd(241);
    }
    mixer_devices(speech, music);
    music_set_driver(&recorder);
    driver_ax = driver_bx = 0;
    Reg common[] = { { MEM, (uint16_t)bits, 0xdbc8 },
                     { MEM, 0, DRIVER_AX }, { MEM, 0, DRIVER_BX },
                     { MEM, (uint16_t)control_word(&ui.volume[0]), 0x288e },
                     { MEM, (uint16_t)control_word(&ui.volume[1]), 0x2896 },
                     { MEM, (uint16_t)control_word(&ui.volume[2]), 0x289e },
                     { MEM, ui.pan[0].level, 0x28a6 }, { MEM, ui.pan[1].level, 0x28ae },
                     { MEM, ui.pan[2].level, 0x28b6 },
                     { MEM, DRIVER, 0 }, { MEM, 0x1000, 0 } };
    enum { N = sizeof common / sizeof common[0] };
    if (entry == 0) { /* 1A637 enters the speech driver at 39A5 */
        common[N - 2].mask = 0x39a5, common[N - 1].mask = 0x39a7;
        begin(0x1a637, N, common);
        set_speech_volume();
        end(2, (Reg[]){ { MEM, (uint16_t)control_word(&ui.volume[0]), 0x288e },
                        { MEM, (uint16_t)(ui.volume[0].level | ui.pan[0].level << 8), DRIVER_AX } });
    } else if (entry == 1) { /* 1A650 enters the music driver at 3985 */
        common[N - 2].mask = 0x3985, common[N - 1].mask = 0x3987;
        begin(0x1a650, N, common);
        set_music_volume();
        end(3, (Reg[]){ { MEM, (uint16_t)control_word(&ui.volume[1]), 0x2896 },
                        { MEM, (uint16_t)control_word(&ui.volume[2]), 0x289e },
                        { MEM, driver_ax, DRIVER_AX } });
    } else if (entry < 4) { /* 1ADE0 and 1ADED fade through 397D */
        common[N - 2].mask = 0x397d, common[N - 1].mask = 0x397f;
        begin(entry == 2 ? 0x1ade0 : 0x1aded, N, common);
        if (entry == 2) lower_music_for_speech();
        else restore_music_volume();
        end(2, (Reg[]){ { MEM, driver_ax, DRIVER_AX }, { MEM, driver_bx, DRIVER_BX } });
    } else { /* 1CFA0 on the language at CEEB */
        unsigned language = rnd(8), captions = rnd(3) | rnd(3) << 8;
        uint8_t saved_language = runtime.language;
        runtime.language = (uint8_t)language;
        ui.captions = (uint8_t)captions;
        ui.saved_captions = (uint8_t)(captions >> 8);
        begin(0x1cfa0, 3, (Reg[]){ { MEM, (uint16_t)bits, 0xdbc8 },
                                   { MEM, (uint16_t)language, 0xceeb },
                                   { MEM, (uint16_t)captions, 0x28e7 } });
        mixer_default_captions();
        end(1, (Reg[]){ { MEM, (uint16_t)(ui.captions | ui.saved_captions << 8), 0x28e7 } });
        runtime.language = saved_language;
    }
    ui = saved;
    music_set_driver(NULL);
    mixer_devices(MIXER_DEVICE | MIXER_GAIN | MIXER_PAN, MIXER_DEVICE | MIXER_GAIN | MIXER_PAN);
}

/* The save image: 1B42D (after its arena request) builds it at 7000:0100,
   1B4EA packs it to 8000:0000, 1B4BB unpacks that stream and 1B473
   restores a varied image. Runs of zero, F7h and random bytes vary the
   packing; the restored images change territory bits and the history. */
static void save_case(void)
{
    static uint8_t *image, *varied, *packed;
    size_t size = call_image_size();
    if (!image) {
        image = malloc(size + 1);
        varied = malloc(size + 1);
        packed = malloc(3 * size + 8);
        if (!image || !varied || !packed)
            exit(1);
    }
    static const uint8_t zeros[3] = { 0 };
    unsigned entry = rnd(4);
    if (entry == 0) {
        begin(0x1b42d, 2, (Reg[]){ { ES, 0x7000, 0 },
                                   { DATA, 3, 0, zeros, 0x4c5f9 } }); /* the cells after MAP */
        call_assemble_image(image);
        end(2, (Reg[]){ { DATA, (uint16_t)size, 0, image, 0x70100 }, { CX, 0x567a, 0xffff } });
        return;
    }
    call_assemble_image(varied);
    if (entry == 3) {
        for (unsigned k = 1 + rnd(64); k; --k)
            varied[rnd(0x317f)] ^= (uint8_t)rnd(256);
        for (unsigned k = rnd(4); k; --k)
            varied[0x317f + rnd(0xa2)] ^= (uint8_t)(1 << rnd(8));
        begin(0x1b473, 3, (Reg[]){ { DS, 0x7000, 0 }, { SI, 0, 0 },
                                   { DATA, (uint16_t)size, 0, varied, 0x70000 } });
        call_restore_image(varied);
        end(0, NULL);
        return;
    }
    for (unsigned k = rnd(12); k; --k) {
        static const uint8_t values[] = { 0, 0xf7, 0xf7, 0xff };
        size_t at = rnd((unsigned)size), length = 1 + rnd(rnd(2) ? 4 : 700);
        uint8_t value = rnd(2) ? values[rnd(4)] : (uint8_t)rnd(256);
        for (size_t i = at; i < size && i < at + length; ++i)
            varied[i] = value;
    }
    varied[size] = (uint8_t)rnd(256); /* 1B4F5 compares with the byte after */
    size_t n = call_pack_save_rle(packed, varied);
    if (n > 0xffff)
        return;
    if (entry == 1) {
        begin(0x1b4ea, 6, (Reg[]){ { DS, 0x7000, 0 }, { SI, 0x100, 0 }, { ES, 0x8000, 0 },
                                   { DI, 0, 0 }, { CX, (uint16_t)size, 0 },
                                   { DATA, (uint16_t)(size + 1), 0, varied, 0x70100 } });
        end(1, (Reg[]){ { DATA, (uint16_t)n, 0, packed, 0x80000 } });
        return;
    }
    begin(0x1b4bb, 5, (Reg[]){ { DS, 0x8000, 0 }, { SI, 0, 0 }, { ES, 0x7000, 0 }, { DI, 0, 0 },
                               { DATA, (uint16_t)n, 0, packed, 0x80000 } });
    if (!call_unpack_save_rle(image, packed, n) || memcmp(image, varied, size))
        exit(1);
    end(3, (Reg[]){ { DATA, (uint16_t)size, 0, image, 0x70000 }, { CX, (uint16_t)size, 0xffff },
                    { DI, 0, 0xffff } });
}

/* 10169 on the load image, MAP.HSQ and the MAP2.HSQ regions at 6000:0000
   (DBB0). Later runs move the sites a little. */
static void init_case(unsigned k, const uint8_t *regions, const uint8_t *terrain)
{
    world = world_image;
    memcpy(world_map, terrain, MAP_SIZE);
    for (unsigned i = 0; k && i < 70 && world.sites[i].region != 0xff; ++i) {
        Site *site = &world.sites[i];
        if (site->longitude < 0xf000)
            site->longitude = (uint16_t)(site->longitude + rnd(0x400));
        int y = site->latitude + (int)rnd(5) - 2;
        if (y > -99 && y < 99)
            site->latitude = (int16_t)y;
        site->region = (uint8_t)((site->region & 0xf0) | rnd(16));
    }
    begin(0x10169, 2, (Reg[]){ { MEM, 0, 0xdbb0 }, { MEM, 0x6000, 0xdbb2 } });
    call_init_locations(regions);
    end(0, NULL);
}

int main(void)
{
    static void (*const cases[])(void) = {
        depart_case, attach_case, finish_march_case, arrive_case, step_case, resume_case,
        engage_case, victory_case, liberate_case, target_case, work_case, decay_case,
        nursery_case, supply_case, day_case, callback_case, transmission_case, route_case,
        dispatch_case, pause_case, train_case, balance_case,
        location_message_case, mark_case, prospect_case, assign_case,
        battle_case, mixer_case, save_case, room_link_case,
        sky_case, launch_case, attack_case
    };
    if (!sim_begin())
        return 1;
    size_t n = 0, m = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n), *terrain = archive_load("MAP.HSQ", &m);
    if (!regions || !terrain || n != MAP_SIZE || m != MAP_SIZE)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    for (unsigned k = 0; k < 24; ++k)
        init_case(k, regions, terrain);
    free(terrain);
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

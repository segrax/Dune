#include "troops.h"
#include "actors.h"
#include "combat.h"
#include "dispatch.h"
#include "map.h"
#include "play.h"
#include "portrait.h"
#include "ecology.h"
#include "economy.h"
#include "init.h"
#include "state.h"
#include "story.h"
#include "text.h"
#include <stdlib.h>
#include <string.h>

enum { FIRST = offsetof(World, troops), STRIDE = sizeof(Troop), TOTAL = 67 };

static unsigned troop(unsigned id)
{
    return id && id <= TOTAL ? FIRST + (id - 1) * STRIDE : 0;
}

static int valid(unsigned t)
{
    if (t < FIRST || t >= FIRST + TOTAL * STRIDE || (t - FIRST) % STRIDE)
        return 0;
    unsigned site = troop_at(t)->location;
    return site >= 0x100 && site < 0x8a8 && (site - 0x100) % 28 == 0 &&
           troop(troop_at(t)->id) == t;
}

/* 168EB and 19373. Independent Fremen and chiefs have distinct slots. */
unsigned troop_for_actor(unsigned actor)
{
    unsigned t;
    if (actor == 14 && (world.present & 0x4000))
        t = session.fremen;
    else if (actor == 15 && (world.present & 0x8000) && session.chief_count) {
        unsigned slot = session.chief_slot < session.chief_count ? session.chief_slot : 0;
        if (slot >= 8)
            return 0;
        t = session.chiefs[slot];
    } else
        return 0;
    return valid(t) && troop_at(t)->location == world.location ? troop_at(t)->id : 0;
}

unsigned troop_current(void)
{
    unsigned id = world.troop_id;
    if (id && (id == troop_for_actor(14) || id == troop_for_actor(15)))
        return id;
    id = troop_for_actor(14);
    return id ? id : troop_for_actor(15);
}

/* 131F6..1331D. Export the selected troop's status to CONDIT and to
   the text substitution slots. The game counts days without a +3 bias here. */
int troop_select(unsigned id)
{
    unsigned t = troop(id);
    if (!valid(t))
        return 0;
    Troop *unit = troop_at(t);
    uint16_t site = unit->location;
    unsigned task = unit->task, job = task & 15, group = job >> 2;
    uint16_t elapsed = (uint16_t)(world.ticks - unit->started);
    world.troop_site = site;
    world.troop_id = (uint8_t)id;
    world.troop_order = (uint8_t)task;
    world.troop_job = (uint8_t)job;
    world.job_text_id = (uint16_t)(job + 24);
    world.assignment_ticks = elapsed;
    world.assignment_days = (uint8_t)(elapsed >> 4);
    world.occupation_age_text_id = (uint16_t)((task & 16) ? 116 : elapsed < 3 ? 112 :
          elapsed < 16 ? 113 : elapsed < 32 ? 114 : 115);
    world.estimated_yield = economy_production(unit,site_at(site),elapsed);
    world.troop_status_flags = (uint16_t)(unit->flags | unit->progress << 8);
    world.troop_skill_flags = (uint16_t)(unit->terrain | unit->status << 8);
    world.troop_region = unit->terrain & 15;
    world.region_name_id = world.troop_region;
    world.effective_morale = (uint8_t)economy_morale((uint16_t)t);
    world.selected_skill = group < 3 ? unit->skill[group] : unit->gear;
    for (unsigned i = 0; i < 3; ++i) {
        world.troop_skills[i] = unit->skill[i];
        world.skill_text_ids[i] = (uint16_t)(209 + (world.troop_skills[i] >> 4));
    }
    world.current_production = unit->destination;
    world.accumulated_work = unit->amount;
    world.item_text_id = (uint16_t)((uint8_t)unit->amount + 232);
    world.troop_equipment = unit->gear;
    world.troop_size = unit->population;
    world.days_since_contact = (uint8_t)((world.ticks >> 4) - unit->last_day);
    economy_location(site);
    return 1;
}

/* 16B25. New assignments start a new production interval. */
static void reset_work(unsigned t)
{
    troop_at(t)->started = world.ticks;
    troop_at(t)->destination = 0;
    troop_at(t)->amount = 0;
}

/* 1653A. Spread vegetation, exhausting spice under the new growth. */
static uint8_t ecology_cell(unsigned pos, uint8_t cell)
{
    if (cell & 0x40) {
        for (unsigned i = 0; i < 70; ++i) {
            Site *site = &world.sites[i];
            if (site->tile != pos)
                continue;
            site->spice = 0;
            if (i >= 2 && site->type >= 0x28 && !(site->flags & 8)) {
                site->flags &= 0x7f;
                combat_capture((uint16_t)site_offset(site));
            }
            break;
        }
    }
    unsigned flag = 0x20;
    if ((cell & 14) < 8) {
        unsigned bit = session.trail_pattern >> 7;
        session.trail_pattern = (uint8_t)(session.trail_pattern << 1 | bit);
        if (bit)
            flag = 0x10;
    }
    return (uint8_t)((cell & 0xcf) | flag);
}

/* CS:64ED row handler (1646F or 1653A) and D81C centre longitude. A
   fort captured inside an ecology circle redraws its own territory,
   so the rest of the outer circle continues with that handler and
   centre, as in DOS. */
static int trace_ecology;
static unsigned trace_longitude;

/* 1646F and 1653A. Keep the existing 10h territory type and wrap longitude. */
static void territory_row(int dy, int half)
{
    int ecology = trace_ecology;
    int row = (int16_t)runtime.origin + dy;
    if (abs(row) > (ecology ? 86 : 93))
        return;
    int width = latitude[abs(row)][1] * 2;
    int start = 0x62fc + (row < 0 ? -1 : 1) * latitude[abs(row)][0];
    if (!width || start < 0 || (size_t)(start + width) > world_map_size)
        return;
    int x = (int)(((unsigned)width * trace_longitude + 32768) >> 16);
    int pos = (x - half) % width;
    if (pos < 0)
        pos += width;
    for (int i = 0; i <= 2 * half; ++i) {
        uint8_t *tile = world_map + start + pos;
        if ((*tile & 0x30) != 0x10)
            *tile = ecology ? ecology_cell((unsigned)(start + pos), *tile) :
                              (uint8_t)((*tile & 0xcf) | session.trail_color);
        if (++pos == width)
            pos = 0;
    }
}

/* 16447, 1644E, 16515 and 164B2. The two halves of the circle stepper
   emit symmetric spans. The second loop uses carry from the original
   16-bit ADD. A zero radius still marks two rows three cells wide. */
static void mark_circle(unsigned site, int ecology, int enemy)
{
    if (!world_map || site < 0x100 || site >= 0x8a8)
        return;
    if (ecology)
        session.trail_pattern = 0x44;
    else
        session.trail_color = enemy ? 0x30 : 0x20;
    int c = enemy ? 5 : site_at(site)->discovery, error = c, y = -c, x = 0, step = 0;
    /* 16469 and 16533 keep the centre latitude in D818. */
    runtime.origin = (uint16_t)(ecology ? site_at(site)->ecology_latitude : site_at(site)->latitude);
    trace_longitude = ecology ? site_at(site)->ecology_longitude : site_at(site)->longitude;
    trace_ecology = ecology;
    for (;;) {
        while ((error -= step) >= 0) {
            ++x;
            ++step;
        }
        territory_row(y, x);
        territory_row(-y - 1, x);
        ++y;
        error += c;
        if (error < 0 || !--c)
            break;
        ++step;
        ++x;
    }
    ++step;
    --c;
    for (;;) {
        territory_row(y, x);
        territory_row(-y - 1, x);
        ++y;
        unsigned sum = (unsigned)(uint16_t)error + (uint16_t)c;
        error = (int16_t)sum;
        if (sum <= 0xffff && --c != 0)
            continue;
        if (--c < 0)
            return;
        ++x;
        error -= step++;
    }
}

void mark_territory(unsigned site)
{
    mark_circle(site, 0, 0);
}

void mark_enemy_territory(unsigned site)
{
    mark_circle(site, 0, 1);
}

void mark_ecology(unsigned site)
{
    invalidate_map_location(site); /* 16515 */
    mark_circle(site, 1, 0);
}

/* 16F78. Each group of four points lifts the morale of allied troops. */
static void gain_support(void)
{
    unsigned previous = world.charisma;
    world.charisma = (uint8_t)(previous < 200 ? previous + 1 : 200);
    if (previous / 4 >= world.charisma / 4u)
        return;
    for (unsigned t = FIRST; t < FIRST + TOTAL * STRIDE; t += STRIDE)
        if (!(troop_at(t)->task & 0xa0) && troop_at(t)->morale < 100)
            ++troop_at(t)->morale;
}

/* 166CE recruit_troop, which 19620 calls on an accepted request. Only
   a hostile-free (task 80h) troop that is not an enemy joins. */
void recruit_troop(unsigned t)
{
    Troop *unit = troop_at(t);
    if (!(unit->task & 0x80) || (unit->flags & 0x80))
        return;
    if (++world.troops_recruited >= world.recruitment_threshold)
        story_step(0x4c);
    gain_support(); /* 166F0 */
    unit->task = (unit->task & 0x20) | TROOP_WAITING;
    reset_work(t);
    unit->last_day = (uint8_t)(world.ticks >> 4);
    unsigned site = unit->location;
    if (!site_at(site)->discovery) {
        site_at(site)->discovery = 2;
        mark_territory(site); /* 16711 */
    }
}

/* 195C1. A recruitment request is an actor-14 list-five dialogue. The
   response flag is authoritative even when the line is short. */
int troop_recruit(DialogueLine *line)
{
    if (!line)
        return -1;
    memset(line, 0, sizeof *line);
    unsigned id = troop_for_actor(14), t = troop(id);
    if (!t || !(troop_at(t)->task & 0x80) || (troop_at(t)->flags & 0x80))
        return 0;
    if (!troop_select(id))
        return -1;
    world.event = 0;
    if (world.enemy_population >= 1000 && world.charisma <= 100 &&
        (100u - world.charisma) / 4 > world.effective_morale)
        world.event = 2;
    session.response = 0xff;
    int result = dialogue_event(14, 5, line);
    world.event = 0;
    if (result < 0)
        return -1;
    ++world.command_count;
    if (session.response != 0xff)
        return 0;
    recruit_troop(t); /* 19620 */
    actors_refresh();
    if (t == 0x8e0) {
        troop_at(t)->morale += 24;
        world.effective_morale += 24;
    }
    for (unsigned i = 0; i < 8; ++i)
        if (session.chiefs[i] == t) {
            session.chief_slot = (uint8_t)i;
            break;
        }
    session.actor_offset = (uint16_t)offsetof(World, actors[15]);
    if (!troop_select(id))
        return 0;
    /* 1964C SI=10C8 190BD: the conversation table 1F7E is rebuilt for
       actor 15, so its second row becomes 93h (147) at once, and 19652
       jmp 1D280 slides it in. */
    play_actor_commands(15);
    animate_pending_menu_transition();
    return 1;
}

/* 16AD4. The assignment checks task eligibility before resetting
   elapsed time and the two production counters. */
void troop_assign(unsigned t, unsigned job)
{
    unsigned site = troop_at(t)->location;
    if (job == TROOP_ECOLOGY && site == 0x7c8 && !site_at(site)->equipment[6])
        job = 10;
    troop_at(t)->task = (uint8_t)job;
    troop_at(t)->terrain &= 0xcf;
    troop_at(t)->progress &= 0xfe;
    if (economy_work((uint16_t)t))
        troop_at(t)->progress |= 1;
    refresh_troop_marker(troop_at(t)->id); /* 16B00 */
    reset_work(t);
    /* 1693B selects the skill group from the low nibble after the
       eligibility check, even if the new occupation is blocked. */
    unsigned task = troop_at(t)->task;
    if (task != TROOP_WAITING)
        troop_at(t)->status |= (uint8_t)(0x20u << ((task & 15) >> 2));
    if (ui.selected_troop == troop_at(t)->id)
        update_troop_command_flags(troop_at(t)); /* 16B21 */
}

/* The dialogue and menu entries of the order routines below: 196F1
   check_actor_event (actor 15's event list 4), 1970B (a shared list),
   19EFD start_dialogue_voice, the 1A1E2 reply test, 1D2E2 close and
   18770. The play layer presents the returned line after the routine
   (play_react), so the port's 19EFD and 18770 do nothing here.
   check_dialoguecall.py replaces them with recorders. */
static int actor_event(unsigned ax, DialogueLine *line)
{
    return dialogue_event(ax, 4, line);
}

static int shared_event_line(unsigned ax, DialogueLine *line)
{
    return scan_dialogue_list(ax, line);
}

static void start_voice(const DialogueLine *line)
{
    (void)line;
}

static int no_reply(void)
{
    return session.response == 0xff;
}

static void close_orders_menu(void)
{
    if (orders_menu_open())
        close_menu(0);
}

static void keep_menu(void)
{
}

OrderEngine order_engine = { actor_event, shared_event_line, start_voice, no_reply,
                             close_orders_menu, keep_menu };

static int depart(unsigned t, unsigned target);

/* 16ACB. The low nibble of the old task is compared against the whole
   proposed byte before 16AD4. */
static void change_task(unsigned t, unsigned task)
{
    if ((troop_at(t)->task & 15u) != task)
        troop_assign(t, task);
}

/* 16AC5. Preserve the upper task bits. */
void clear_special_task(unsigned t)
{
    change_task(t, troop_at(t)->task & 0xfc);
}

/* 17BBE, entered from 17BB9 and 182DA: SI troop, AL event. The reply
   of actor 15's list 4 starts its voice; 17C56 clears the previous phrase
   on the map. 17BCB select_front_buffer and 17C60 jmp select_back_buffer
   pick the drawing page, which the port passes to the presenter. */
static int report_order_event(unsigned t, unsigned event, DialogueLine *line)
{
    session.moving_troop = (uint16_t)t;           /* 17BBE */
    world.event = (uint8_t)event;                 /* 17BC2 */
    session.next_line = 0;                        /* 17BC5 */
    int found = order_engine.check_actor_event(15, line); /* 17BD1 196F1 */
    if (found < 0)
        return -1;
    if (found)
        order_engine.start_voice(line);           /* 17BD6 19EFD */
    if (session.display_flags & 0x80)             /* 17C56 */
        clear_previous_phrase();                  /* 17C5D 19901 */
    return found;
}

/* 17BB9 ask_chief_about_order. Both occupation requests and the supply
   search report through actor 15. The caller presents the returned line. */
int chief_event(unsigned id, unsigned event, DialogueLine *line)
{
    if (!troop_select(id))                        /* 17BBA 131F6 */
        return -1;
    return report_order_event(troop(id), event, line);
}

/* 16A89 request_troop_order: CL the proposed task. A reply puts back
   the status word 12h and, through 16ACB, the old task byte. */
static int request_troop_order(unsigned t, unsigned task, DialogueLine *line)
{
    Troop *unit = troop_at(t);
    if ((unit->task & 15u) != task) {             /* 16A91 */
        uint8_t old = unit->task, terrain = unit->terrain, status = unit->status; /* 16A95 */
        change_task(t, task);                     /* 16A9C 16ACB */
        session.response = 0xff;                  /* 16A9F 1A1C4 */
        if (chief_event(unit->id, 10, line) < 0)  /* 16AA4 17BB9 */
            return -1;
        if (order_engine.no_reply()) {            /* 16AA7 1A1E2 */
            if ((unit->task & 15) >> 2)           /* 16AB8 1693B */
                unit->gear &= 0x7f;               /* 16ABF */
        } else {
            unit->terrain = terrain;              /* 16AAF */
            unit->status = status;
            change_task(t, old);                  /* 16AB2 16ACB */
        }
    }
    order_engine.close_menu();                    /* 16AB5 jmp 1D2E2 */
    return 0;
}

/* 16A35 request_specialist_task. AL=1 for scouts or wind traps, 2 for
   attack, 3 for supplies. The group comes from the current task. */
int request_specialist_task(unsigned t, unsigned variant, DialogueLine *line)
{
    return request_troop_order(t, (troop_at(t)->task & 12) | variant, line); /* 16A3A jmp 16A89 */
}

/* 16A33. The supply trip of 177A9. */
int request_supply_trip(unsigned t, DialogueLine *line)
{
    return request_specialist_task(t, 3, line);   /* 16A33 mov al,3 */
}

/* 16A45. The scout order, then the march to the nearest hidden fort (E4,
   kept in DI across 182DA) through the chief's move event. Even a refused
   order asks for the march; a refused march clears the special task. */
int request_scouting(unsigned t, DialogueLine *line)
{
    if (request_specialist_task(t, 1, line) < 0)  /* 16A47 */
        return -1;
    Troop *unit = troop_at(t);
    session.skip_panel_close = 1;                 /* 16A4A */
    unit->flags &= 0xbf;                          /* 16A52 */
    economy_location(unit->location);             /* 16A59 1331E */
    unsigned target = world.nearest_hidden_fort.site; /* 16A5C */
    int approved = validate_troop_move(t, target, line); /* 16A60 182DA */
    if (approved < 0)
        return -1;
    if (!approved) {
        clear_special_task(t);                    /* 16A63 jne 16AC5 */
        return 0;
    }
    order_engine.restore_strategy_menu();         /* 16A65 18770 */
    return depart(t, target) ? 1 : -1;            /* 16A68 jmp 184A6 */
}

/* 16A71. Mining, which is prospecting for troop 8E0. Its 16A80 jmp
   set_scripted_scene_menu follows the reply in play_troop_command. */
int request_mining(unsigned t, DialogueLine *line)
{
    return request_troop_order(t, t == 0x8e0 ? TROOP_PROSPECTING : TROOP_MINING, line); /* 16A74..16A7D */
}

/* 16A83. */
int request_military(unsigned t, DialogueLine *line)
{
    return request_troop_order(t, TROOP_MILITARY, line);
}

/* 16A87. */
int request_ecology(unsigned t, DialogueLine *line)
{
    return request_troop_order(t, TROOP_ECOLOGY, line);
}

/* The order menus of 169B3 (play.c occupation_menu) offer only the orders
   below; these port guards keep the same limits for direct callers. Job 5
   is 16A45, the variants of 95..97 are 16A2B and 16A2F into 16A35, and the
   rows 117..119 are 16A71, 16A83 and 16A87. Returns 1 for an accepted
   order, 0 for a refusal and -1 for invalid input. */
int troop_order(unsigned id, unsigned job, DialogueLine *line)
{
    unsigned t = troop(id);
    if (!line || !valid(t))
        return -1;
    memset(line, 0, sizeof *line);
    if ((troop_at(t)->task & 0xc0) || (troop_at(t)->flags & 0x80))
        return 0;
    if (troop_at(t)->task & 0x20) {
        unsigned site = troop_at(t)->location;
        if ((site_at(site)->flags & 2) || (site_at(site)->type >= 40 && !(site_at(site)->flags & 8)))
            return 0;
    }
    if (job == TROOP_MINING && id == 3)
        job = TROOP_PROSPECTING;
    if ((job == TROOP_PROSPECTING && id != 3) ||
        ((job == 5 || job == 6) && (troop_at(t)->task & 12) != TROOP_MILITARY) ||
        (job == TROOP_WINDTRAP && (troop_at(t)->task & 12) != TROOP_ECOLOGY) ||
        (job == TROOP_ECOLOGY && !(world.story_flags & 0x20)))
        return 0;
    if (job == 5) {
        const NearestSite *fort = &world.nearest_hidden_fort;
        if (fort->distance >= 30 || !site_at(fort->site) || fort->site < 0x100)
            return 0; /* 169F1 disables row 95 */
        return request_scouting(t, line);
    }
    int same = (troop_at(t)->task & 15u) == job, status;
    switch (job) {
    case TROOP_MINING: case TROOP_PROSPECTING: status = request_mining(t, line); break;
    case TROOP_MILITARY: status = request_military(t, line); break;
    case TROOP_ECOLOGY: status = request_ecology(t, line); break;
    case TROOP_WAITING: case 6: case TROOP_WINDTRAP:
        status = (troop_at(t)->task & 12u) == (job & 12) ?
            request_specialist_task(t, job & 3, line) : request_troop_order(t, job, line);
        break;
    default: return -1;
    }
    if (status < 0)
        return -1;
    return same || order_engine.no_reply();
}

/* 1858C. A marching troop is already unlinked. Even a failed search
   clears its next byte, but only 18508 in depart clears the slot. */
int troop_detach(unsigned t, unsigned source)
{
    Troop *unit=troop_at(t);
    Site *site=site_at(source);
    if (!unit || !site) return 0;
    int found=0;
    if (!(unit->task & 0x40)) {
        uint8_t *link=&site->first_troop;
        for (unsigned n=0; *link && n<TOTAL; ++n) {
            if (*link==unit->id) {
                *link=unit->next;
                found=1;
                break;
            }
            unsigned next=troop(*link);
            if (!next) break;
            link=&troop_at(next)->next;
        }
    }
    unit->next=0;
    return found;
}

/* 1851F. Append the one-based ID and claim the first free slot. */
int troop_attach(unsigned t, unsigned site)
{
    uint8_t *link = &site_at(site)->first_troop;
    unsigned slots = 0;
    for (unsigned n = 0; *link; ++n) {
        unsigned next = troop(*link);
        if (!next || n >= TOTAL || next == t)
            return 0;
        unsigned pos = troop_at(next)->slot;
        if (pos < 31)
            slots |= 1u << pos;
        link = &troop_at(next)->next;
    }
    unsigned pos = troop_at(t)->flags & 0x80 ? 9 : 1;
    while (pos < 31 && (slots & (1u << pos)))
        ++pos;
    *link = troop_at(t)->id;
    troop_at(t)->next = 0;
    troop_at(t)->slot = (uint8_t)pos;
    return 1;
}

/* 166B1. A retired record keeps its previous slot number. */
void troop_retire(unsigned t, unsigned site)
{
    Troop *unit=troop_at(t);
    troop_detach(t,site);
    remove_troop_marker(unit->id); /* 166B6 */
    unit->location=(uint16_t)site_offset(&world.retired_troop_site);
    unit->task=0xa0;
    unit->population=0;
}

/* 185CC. The first eight map positions are reserved for allies.
   On overflow, remove the arrival before scanning the resident chain
   so it cannot retire itself. Preserve roster order when no slot opens. */
void troop_reclaim_slot(unsigned t, unsigned site)
{
    Troop *arrival=troop_at(t);
    if ((arrival->flags&0x80) || arrival->slot<=8 || !troop_detach(t,site))
        return;
    unsigned id=site_at(site)->first_troop;
    for (unsigned n=0;id && id<=TOTAL && n<TOTAL;++n) {
        Troop *resident=troop_at(troop(id));
        if (!(resident->flags&0x80) && (resident->task&0x20)) {
            troop_retire(troop(id),site);
            break;
        }
        id=resident->next;
    }
    troop_attach(t,site);
}

/* 17F5F and 17F75. The equipment bits correspond to site inventory
   counters in descending order, beginning with the harvester. */
static void transfer_gear(unsigned t, unsigned site, int incoming)
{
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t *count = i < 7 ? &site_at(site)->equipment[i] : &site_at(site)->vegetation;
        if (!(troop_at(t)->gear & (0x80 >> i)))
            continue;
        if (incoming)
            ++*count;
        else if (*count)
            --*count;
    }
}

unsigned troop_destination(unsigned id)
{
    unsigned t = troop(id);
    if (!valid(t) || !(troop_at(t)->task & 0x40))
        return 0;
    return (troop_at(t)->location - 0xe4u) / 28;
}

static void consume_stop(void)
{
    world.prospector_route[0] = world.prospector_route[1];
    world.prospector_route[1] = world.prospector_route[2];
    world.prospector_route[2] = 0;
}

/* 183BC. Only the room menu in the chief's room needs a refresh.
   183EA CMP 2B,1 contributes the carry to AL: 2 at peace, 1 in battle. */
static int finish_march(unsigned t,unsigned site)
{
    Troop *unit=troop_at(t);
    if (!troop_attach(t,site)) return 0;
    unit->task &= 0xbf;
    troop_reclaim_slot(t,site);
    transfer_gear(t,site,1);
    if (unit->task & 0x80) return 1;
    troop_assign(t,unit->task & 15);
    if (unit->location==world.location && get_active_menu_table()==MENU_ROOM &&
        world.last_room==(world.battle ? 1 : 2))
        session.combat_flags |= 1;
    return 1;
}

/* 18357. The prospector consumes its stop before snapping to the
   destination. Even a scout finishes marching before entering 1839A. */
void arrive_at_site(unsigned t,unsigned site)
{
    Troop *unit=troop_at(t);
    Site *place=site_at(site);
    if (t==0x8e0 && site==world.prospector_route[0]) consume_stop();
    unsigned order=unit->task & 15;
    unit->longitude=place->longitude;
    unit->latitude=place->latitude;
    if ((place->flags & 2) || (place->type>=0x28 && !(place->flags & 8))) {
        if (finish_march(t,site)) combat_arrive((uint16_t)t,(uint16_t)site,order);
        return;
    }
    if (order==5 || order==6) clear_special_task(t); /* 183B0 */
    else if ((order & 3)==3 && equipment_arrive(t,site)) {
        refresh_troop_marker(unit->id); /* 1844B */
        return;
    }
    finish_march(t,site);
}

/* 18604. Compare wrapped longitude in local map cells with latitude.
   Rotate the low state word to choose whether to step on the minor axis. */
static void advance(unsigned t, unsigned steps)
{
    unsigned site = troop_at(t)->location;
    for (unsigned i = 0; i < steps; ++i) {
        int x = troop_at(t)->longitude, y = (int16_t)troop_at(t)->latitude;
        int dx = (int16_t)(site_at(site)->longitude - x);
        int dy = (int16_t)site_at(site)->latitude - y;
        if (abs(y) >= 99 || !reciprocal[abs(y)])
            return;
        int unit = reciprocal[abs(y)], columns = abs(dx) / unit;
        if (columns < 7 && abs(dy) < 7) {
            arrive_at_site(t, site);
            return;
        }
        int sx = dx < 0 ? -unit : unit;
        int sy = (dy > 0) - (dy < 0);
        if (!columns) {
            sx = dx;
        } else {
            unsigned seed = world.combat_cycle;
            world.combat_cycle = (uint16_t)((seed << 1) | (seed >> 15));
            if (!(seed & 0x8000)) {
                if (columns >= abs(dy))
                    sy = 0;
                else
                    sx = 0;
            }
        }
        troop_at(t)->longitude = (uint16_t)((unsigned)(x + sx));
        troop_at(t)->latitude = (uint16_t)((unsigned)(y + sy));
    }
    move_troop_marker(troop_at(t)->id); /* 18326 */
}

/* 18308. Ornithopters double the number of substeps per work tick. */
void troop_step(unsigned id)
{
    unsigned t = troop(id);
    if (valid(t) && (troop_at(t)->task & 0x40))
        advance(t, troop_at(t)->gear & 0x40 ? 8 : 4);
}

/* 16EBF. Splitting up a quarrelling group releases the suspended orders
   at its old site, including the assignment of the departing troop. */
static void resume_suspended_orders(unsigned site)
{
    unsigned t = troop(site_at(site)->first_troop);
    for (unsigned n = 0; t && n < TOTAL; ++n, t = troop(troop_at(t)->next))
        if (!(troop_at(t)->task & 0x80) && (troop_at(t)->terrain & 16) && valid(t))
            troop_assign(t, troop_at(t)->task & 15);
}

/* 1848F. A marching prospector keeps the first stop even if the
   destination is unchanged. Stationary prospectors skip their site. */
static unsigned skip_current_stop(unsigned t)
{
    while (world.prospector_route[0] && world.prospector_route[0]==troop_at(t)->location &&
           !(troop_at(t)->task & 0x40))
        consume_stop();
    return world.prospector_route[0];
}

/* 184A6. Redirecting an active march keeps the current coordinates.
   The prospector always heads for its first remaining stop and stays
   put when the route is empty. */
static int depart(unsigned t, unsigned target)
{
    if (t==0x8e0) {
        target=skip_current_stop(t);
        if (!target) return 1;
        if (!site_at(target) || target==0xfbc) return 0;
    }
    if (troop_at(t)->task & 0x40) {
        troop_at(t)->location = (uint16_t)target;
        if ((troop_at(t)->task & 3) == 3)
            troop_at(t)->task &= 0xfc;
        refresh_troop_marker(troop_at(t)->id); /* 184C8 */
        return 1;
    }
    unsigned source = troop_at(t)->location;
    resume_suspended_orders(source);
    troop_detach(t, source); /* 184CE leaves even when not in the site list */
    if (troop_at(t)->task == 6) {
        combat_withdraw(source);
        if (site_at(target)->type < 40) {
            if (site_at(target)->flags & 2) return 1; /* 184FA */
            if (troop_at(t)->morale >= 8)
                troop_at(t)->morale -= 3;
            else {
                troop_at(t)->morale = 4;
                troop_at(t)->task |= 16;
                troop_at(t)->terrain |= 32;
            }
        }
    }
    troop_at(t)->location = (uint16_t)target;
    troop_at(t)->task |= 0x40;
    troop_at(t)->slot = 0; /* 18508 */
    transfer_gear(t, source, 0);
    refresh_troop_marker(troop_at(t)->id);
    if (!(troop_at(t)->flags & 0x10))
        advance(t, 7);
    return 1;
}

int troop_depart(uint16_t troop_offset, uint16_t site_offset)
{
    if (!valid(troop_offset) || site_offset < 0x100 || site_offset >= 0x8a8 ||
        (site_offset - 0x100) % 28 != 0)
        return 0;
    return depart(troop_offset, site_offset);
}

static int known_site(unsigned site)
{
    return site >= 0x100 && site < 0x8a8 && (site - 0x100) % 28 == 0 &&
           site_at(site)->region && site_at(site)->region != 0xff && !(site_at(site)->flags & 0x80);
}

/* 18082, 180C8 and 18256. The scratch list is separate from the six
   bytes in the save image. Cancelling simply discards the edits. */
void troop_route_begin(void)
{
    memcpy(session.route, world.prospector_route, sizeof session.route);
    session.route_count = 0;
    while (session.route_count < 3 && session.route[session.route_count])
        ++session.route_count;
}

void troop_route_clear(void)
{
    session.route_count = 0;
    memset(session.route, 0, sizeof session.route);
}

int troop_route_add(unsigned site_id)
{
    if (!site_id || site_id > 70)
        return 0;
    unsigned site = 0xe4 + 28*site_id;
    if (!known_site(site) || (site_at(site)->type >= 32 && !(site_at(site)->flags & 8)))
        return 0;
    if (session.route_count >= 3)
        troop_route_clear();
    session.route[session.route_count] = (uint16_t)site;
    ++session.route_count;
    return 1;
}

/* 18214. Only the first waypoint goes through the chief's move event.
   1848F skips any leading stops already reached by a resting troop. */
int troop_route_commit(DialogueLine *line)
{
    unsigned t = troop(3), count = session.route_count;
    if (!line || !valid(t) || count > 3)
        return -1;
    memset(line, 0, sizeof *line);
    /* 18221..1822B copy 4718 to 11D3 before 1822D tests the first stop,
       so an empty route clears the saved one. */
    if (!count)
        memcpy(world.prospector_route, session.route, sizeof session.route);
    if (!count || (troop_at(t)->task & 0xa0) || (troop_at(t)->flags & 0x80))
        return 0;
    for (unsigned i = 0; i < count; ++i)
        if (!known_site(session.route[i]))
            return 0;
    memcpy(world.prospector_route, session.route, sizeof session.route);
    int status = validate_troop_move(t, world.prospector_route[0], line);
    if (status != 1)
        return status;
    return depart(t, world.prospector_route[0]) ? 1 : -1;
}

int troop_move(unsigned id, unsigned site_id, DialogueLine *line)
{
    unsigned t = troop(id);
    if (!line || !valid(t) || !site_id || site_id > 70)
        return -1;
    memset(line, 0, sizeof *line);
    unsigned target = 0xe4 + 28 * site_id;
    int scout = (troop_at(t)->task & 15) == 5 && target == world.nearest_hidden_fort.site && world.nearest_hidden_fort.distance < 30;
    if ((!known_site(target) && !scout) ||
        (troop_at(t)->task & 0xa0) || (troop_at(t)->flags & 0x80))
        return 0;
    unsigned stop = 0;
    if (id == 3) {
        /* 1848F removes a stationary prospector's current site.
           A single such stop would leave no route to dispatch. */
        if (!world.prospector_route[0] && !(troop_at(t)->task&0x40) &&
            troop_at(t)->location==target) return 0;
        while (stop < 3 && world.prospector_route[stop]) {
            if (world.prospector_route[stop] == target)
                return 0;
            ++stop;
        }
        if (stop == 3)
            return 0;
    }
    int status = validate_troop_move(t, target, line);
    if (status != 1)
        return status;
    if (id == 3) {
        world.prospector_route[stop] = (uint16_t)target;
        if (stop)
            return 1;
    }
    if (!depart(t, target)) {
        if (id == 3)
            world.prospector_route[0] = 0;
        return -1;
    }
    return 1;
}

/* 182DA validate_troop_move: SI troop, DI destination. Event 16 for a
   non-prospector already at DI bypasses the temporary destination export
   and the place name change. Returns 1 for the FFh reply (ZF). */
int validate_troop_move(unsigned t, unsigned target, DialogueLine *line)
{
    Troop *unit = troop_at(t);
    unsigned source = unit->location, event = 16; /* 182DC, 182E5 */
    if (t == 0x8e0 || target != source) {         /* 182DF, 182E7 */
        unit->location = (uint16_t)target;        /* 182EC */
        troop_select(unit->id);                   /* 182EF 131F6 */
        dialogue_place(target);                   /* 182F2 12E98 */
        unit->location = (uint16_t)source;        /* 182F5 */
        event = 11;                               /* 182F8 */
    }
    select_dialogue_font();                       /* 182FA 19F82 */
    session.response = 0xff;                      /* 182FD 1A1C4 */
    if (report_order_event(t, event, line) < 0)   /* 18300 17BBE */
        return -1;
    return order_engine.no_reply();               /* 18305 jmp 1A1E2 */
}

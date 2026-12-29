#include "story.h"
#include "state.h"
#include "play.h"
#include "portrait.h"
#include "dialogue.h"
#include "economy.h"
#include "timegame.h"
#include "troops.h"
#include "finale.h"
#include "dispatch.h"
#include "game.h"
#include "transition.h"
#include <string.h>

enum {
    CHANI = 7, HARKONNEN_PALACE = 1, FIRST_FORT = 2,
    SITE_COUNT = 70, TROOP_COUNT = 67
};

/* 1425B. Both travel sightings and scripted discoveries use this path. */
void story_reveal(unsigned number)
{
    if (!number || number>SITE_COUNT) return;
    Site *site=&world.sites[number-1];
    if (!(site->flags & 0x80)) return;
    site->flags &= 0x7f;
    site->discovery=0;
    if (site->type>=0x20) return;
    ++world.discovered_sietches;
    if (site->region==3 && site->name==6) story_step(16);
}

/* 16F78, 16F56. Each fourth charisma point raises allied morale. */
void story_raise_charisma(unsigned increment)
{
    uint8_t old = world.charisma, value = (uint8_t)(old + increment);
    if (value > 200) value = 200;
    world.charisma = value;
    unsigned bonus = (uint8_t)((value & 0xfc) - (old & 0xfc)) >> 2;
    if (!bonus) return;
    for (unsigned i = 0; i < TROOP_COUNT; ++i) {
        Troop *troop = &world.troops[i];
        if (troop->task & 0xa0) continue;
        uint8_t morale = (uint8_t)(troop->morale + bonus);
        troop->morale = (uint8_t)(morale > 100 ? 100 : morale);
    }
}

/* 111CB. The last cure calls this directly, bypassing the reminder scan. */
static void abduct_chani(void)
{
    world.stage_days = 0;
    world.stage = 96;
    Actor *chani = &world.actors[CHANI];
    chani->room = 2;
    chani->type = world.sites[HARKONNEN_PALACE].type;
    chani->mode = 0x80;
    chani->site = HARKONNEN_PALACE + 1;
}

/* 1121F. Milestones dispatch through CS:11E7 in steps of four. */
void story_step(unsigned stage)
{
    stage=(uint8_t)stage;                          /* 1121F AL */
    if (stage <= world.stage)
        return;
    world.stage = (uint8_t)stage;
    world.stage_days = 0;
    update_reminder();
    /* 11230 reloads the stage after the reminder. Stage one is
       the initial conversation at 1A0F1, outside the four-step table. */
    stage=world.stage;
    if (stage>0x6c) return;
    switch (stage) {
    case 1: world.actors[3].site = 1; break;
    case 4:
        --world.palace_rooms[1].variant;
        story_reveal(11);
        story_reveal(18);
        world.actors[1].room = 9;
        break;
    case 8:
        world.palace_rooms[1].exits[3] &= 0x7f;
        break;
    case 12:
        world.palace_rooms[7].exits[1] &= 0x7f;
        world.palace_rooms[6].exits[3] &= 0x7f;
        world.palace_overlays[3].sprite = 0xffff;
        start_story_scene(0x1321); /* 11042 jmp 11771 */
        break;
    case 16:
        world.actors[0].room=5;
        world.actors[1].room=9;
        queue_message(0x10b,0);
        break;
    case 20:
        world.actors[0].room=10;
        for (unsigned i = 22; i <= 24; ++i) story_reveal(i);
        break;
    case 28:
        world.palace_rooms[6].exits[1] &= 0x7f;
        world.palace_overlays[2].sprite = 0xffff;
        break;
    case 32: world.actors[2].site=1; break;
    case 40: story_reveal(65); break;
    case 44: {
        world.stage_44_time = world.ticks;
        world.actors[4].room = 6;
        world.actors[4].type = 0x20;
        world.actors[2].room = 8;
        world.actors[2].type = 0x20;
        world.actors[2].mode = 0x80;
        world.actors[2].site = 1;
        world.actors[1].room=10;
        world.actors[1].mode = 0x80;
        world.actors[1].site = 1;
        world.player_name_id = 0x109;
        story_raise_charisma(20);
        world.story_flags|=16;
        static const unsigned sites[] = {46,45,47,49,50};
        for (int i = 0; i < 5; ++i) story_reveal(sites[i]);
        break;
    }
    case 48:
        queue_message(4,1);
        queue_message(0x1409,0);
        break;
    case 52:
        if (world.actors[1].room!=8) {
            world.actors[1].room=10;
            world.actors[1].mode = 0x80;
            world.actors[1].site = 1;
        }
        queue_message(0x280a,0);
        break;
    case 56: world.actors[0].site=255; break;
    case 64: world.actors[8].flags|=2; break;
    case 68: story_reveal(27); break;
    case 72:
        story_raise_charisma(10);
        start_story_scene(0x1313); /* 11141 */
        world.actors[7].flags=(world.actors[7].flags|16)&0xfd;
        world.recruitment_threshold=world.troops_recruited+2;
        story_reveal(28);
        story_reveal(29);
        story_reveal(26);
        story_reveal(70);
        break;
    case 76:
        ++world.goods_count;
        world.actors[1].room=2;
        world.actors[1].mode = 0x80;
        world.actors[1].site = 1;
        queue_message(0x105,1);
        break;
    case 80:
        world.story_flags|=64;
        story_raise_charisma(40);
        world.actors[1].room=9;
        break;
    case 84:
        world.palace_rooms[10].exits[1] &= 0x7f;
        world.palace_overlays[1].sprite = 0xffff;
        break;
    case 88: {
        world.story_flags|=32;
        start_story_scene(0x12fb); /* 1119E */
        static const unsigned sites[] = {64,61,62,68,66};
        for (int i = 0; i < 5; ++i) story_reveal(sites[i]);
        break;
    }
    case 92:
        world.actors[6].room=5;
        world.map_popup_height[0] += 12;
        world.plague_day = (world.ticks>>4)+3;
        ++world.goods_count;
        break;
    case 96:
        abduct_chani();
        break;
    case 100:
        story_hide_chani();
        break;
    }
}

static Troop *unit(unsigned id)
{
    return id && id <= TROOP_COUNT ? &world.troops[id - 1] : 0;
}

/* 16C46. Gurney must be stationed with troops, away from the party. */
void story_economy(void)
{
    if (world.stage >= 45 && world.stage < 48 && !(world.followers & 16) &&
        session.gurney_site) {
        economy_location(session.gurney_site);
        if (world.stationed_tasks[TROOP_MILITARY])
            story_step(48);
    }
}

/* 11E43. Select the most populous eligible site. The counting callback
   tests the entire task byte. The marking pass accepts all tasks below 80h. */
void story_day(void)
{
    if (world.stage != 92 || game_time() >> 4 < world.plague_day ||
        world.location == site_offset(&world.sites[62]))
        return;
    unsigned best = 0;
    Site *site = 0;
    for (unsigned i = 0; i < SITE_COUNT; ++i) {
        Site *candidate = &world.sites[i];
        if (i == 16 || candidate->type >= 0x28 || (candidate->flags & 0x80))
            continue;
        unsigned count = 0;
        Troop *t = unit(candidate->first_troop);
        for (unsigned n = 0; n < TROOP_COUNT && t; ++n, t = unit(t->next))
            if (t->task < 8)
                ++count;
        if (count > best) {
            best = count;
            site = candidate;
        }
    }
    if (!site)
        return;
    world.infected_site = (uint16_t)site_offset(site);
    ++world.plague_count;
    Troop *t = unit(site->first_troop);
    for (unsigned n = 0; n < TROOP_COUNT && t; ++n, t = unit(t->next))
        if (t->task < 0x80) {
            t->status |= 4;
            t->task |= 16;
        }
    time_location_message(0xf08, world.infected_site);
}

static int infected(const Site *site)
{
    Troop *t = unit(site->first_troop);
    for (unsigned i = 0; i < TROOP_COUNT && t; ++i, t = unit(t->next))
        if (t->status & 4)
            return 1;
    return 0;
}

/* 11E01. Move Chani to the troop room even if no treatment is required. */
static Site *treatment_site(void)
{
    Actor *chani = &world.actors[CHANI];
    if (world.stage != 93 || chani->id != CHANI || chani->mode != 0x80)
        return 0;
    chani->room = 2;
    if (!chani->site || chani->site > SITE_COUNT)
        return 0;
    Site *site = &world.sites[chani->site - 1];
    return infected(site) ? site : 0;
}

void story_dismiss(unsigned actor)
{
    if (actor == CHANI && treatment_site())
        world.healing_clock += 16;
}

/* 11D9F, 11EDA. Healing completes when the eight-bit clock wraps. */
void story_tick(void)
{
    if (world.present & (1 << CHANI))
        return;
    Site *site = treatment_site();
    if (!site)
        return;
    world.healing_clock += 8;
    if (world.healing_clock)
        return;
    Troop *t = unit(site->first_troop);
    for (unsigned i = 0; i < TROOP_COUNT && t; ++i, t = unit(t->next))
        t->status = (t->status & 0xfb) | 8;
    time_location_message(0x709, (uint16_t)site_offset(site));
    --world.plague_count;
    for (unsigned i = 0; i < SITE_COUNT; ++i) {
        if (infected(&world.sites[i])) {
            world.infected_site = (uint16_t)site_offset(&world.sites[i]);
            return;
        }
    }
    world.infected_site = 0;
    abduct_chani();
}

/* 11F13. The search stops at the first location with region ID >= 8.
   Exclude enemy forts already under attack by a friendly troop. */
void story_hide_chani(void)
{
    int latitude = -100;
    unsigned index = 0;
    for (unsigned i = FIRST_FORT; i < SITE_COUNT && world.sites[i].region < 8; ++i) {
        Site *candidate = &world.sites[i];
        int y = (int16_t)candidate->latitude;
        if (y <= latitude || candidate->type < 0x28 || (candidate->flags & 8))
            continue;
        Troop *t = unit(candidate->first_troop);
        for (unsigned n = 0; n < TROOP_COUNT && t; ++n, t = unit(t->next))
            if (!(t->flags & 0x80) && t->task == 6)
                break;
        if (!t) {
            latitude = y;
            index = i;
        }
    }
    Actor *chani = &world.actors[CHANI];
    chani->room = 3;
    chani->type = world.sites[index].type;
    chani->mode = 0x80;
    chani->site = (uint8_t)(index + 1);
    world.prison_name = world.sites[index].name;
    world.prison_region = world.sites[index].region;
    queue_message(0x2b0a, 0);
}

/* 11258. Both Hawat's readiness check and the final assault inspect
   the same three sites. Only the first seven qualifying units depart. */
static unsigned assault_force(Troop **list)
{
    unsigned strength = 0, count = 0;
    for (unsigned i = FIRST_FORT; i < FIRST_FORT + 3; ++i) {
        Troop *t = unit(world.sites[i].first_troop);
        for (unsigned n = 0; n < TROOP_COUNT && t; ++n, t = unit(t->next)) {
            if (t->task != TROOP_MILITARY || !(t->gear & 4))
                continue;
            strength += t->population;
            if (list && count < 7)
                list[count++] = t;
        }
    }
    return strength;
}

void story_contact(unsigned actor)
{
    if (actor == 2 && world.final_assault_stage == 4 && assault_force(0) >= 1000)
        ++world.final_assault_stage;
    if (actor == 15 && unit(world.troop_id))
        ask_about_chani(unit(world.troop_id));
}

/* 11EBE. A troop that knows where Chani is held, while the search for
   her runs (stages 60h..63h), moves the story to 64h. */
void ask_about_chani(const Troop *t)
{
    if ((t->status & 8) && (unsigned)(world.stage - 96) < 4) /* 11EC2, 11EC9 */
        story_step(100);                          /* 11ED0 1121F */
}

void story_assault(void)
{
    Troop *list[7] = {0};
    uint16_t palace = (uint16_t)site_offset(&world.sites[HARKONNEN_PALACE]);
    ++world.final_assault_stage;
    assault_force(list);
    for (unsigned i = 0; i < 7 && list[i]; ++i)
        if (troop_depart((uint16_t)troop_offset(list[i]), palace))
            troop_step(list[i]->id);
}

/* 1C108 draw_with_transition with BP=10F66 nullsub_1: the back page is
   left as it is and DNVGA 2607 runs palette transition TYPE (38h 26B0
   fades the DAC out, 36h 2628 brings it back) while it spins on CE7A.
   1C12A presents the unchanged page and 1C12D's 3935h writes no entry,
   so 38h leaves the screen black. The window paints PAGE through
   PALETTE, the DAC here, on each tick; FROM is the outgoing DAC and TO
   the 5BF copy. */
static void fade_palette(unsigned type,unsigned length,
                         const unsigned *from,const unsigned *to)
{
    static uint8_t outgoing[320*200];
    memcpy(outgoing,page,sizeof outgoing);
    runtime.menu_transition=0x80;                      /* 1C108 */
    uint16_t origin=(uint16_t)runtime.ticks;
    for (;;) {
        unsigned age=5u*(uint16_t)((uint16_t)runtime.ticks-origin);
        if (age>=length) break;
        memcpy(palette,to,256*sizeof *palette);
        transition_draw(type,age,0,outgoing,from,page,palette); /* 1C124 3921h */
        wait_irq();
    }
    if (type==0x38) memset(palette,0,256*sizeof *palette); /* 26B0 ends black */
    else memcpy(palette,to,256*sizeof *palette);
    runtime.menu_transition=0;                         /* 1C131 */
}

/* 12CCF drink_water_of_life. Selection is deferred until the player
   answers the question. Paul falls unconscious: 12D04 fades to black,
   12D0A holds it for 1000 ticks, 12D0D clears the caption and 12D15
   fades the room back in before three phases pass (12D1B). */
void story_water(int accept)
{
    world.story_flags |= 8;
    if (!accept)                                      /* 12CD4 */
        return;
    hide_cursor();                                    /* 12CDB 1DBB2 */
    if (test_voice_active()) wait_for_voice();        /* 12CEB */
    else wait_for_ticks_or_input(600);               /* 12CE6 */
    if (world.charisma < 100) {                       /* 12CEE */
        session.defeat = 3;                           /* 12D26 46D9 */
        return;
    }
    world.story_flags |= 2;                           /* 12CF5 */
    world.reminder_counter = 0xff;                    /* 12CFA D5 */
    static unsigned colors[256], black[256];
    memcpy(colors,palette,sizeof colors);
    fade_palette(0x38,BLACKOUT_MS,colors,colors);     /* 12D04 1C108 */
    wait_ticks(1000);                                 /* 12D0A 1E387 */
    erase_previous_phrase(page);                      /* 12D0D 18C8A */
    fade_palette(0x36,TITLE_FADE_MS,black,colors);    /* 12D15 1C108 */
    time_advance(3);                                  /* 12D1B 10FD9 */
    world.event = 17;                                 /* 12D1E */
    /* 12D23 jmp 135AD: the port scans event 17 on the next 135AD. */
}

#include "actors.h"
#include "portrait.h"
#include "troops.h"
#include "combat.h"
#include "init.h"
#include "travel.h"
#include "messages.h"
#include "state.h"
#include "play.h"
#include "economy.h"
#include "finale.h"
#include "room.h"
#include "map.h"
#include "story.h"
#include "trade.h"
#include "slots.h"
#include "game.h"
#include "hud.h"
#include "dispatch.h"
#include <string.h>

enum { LOCAL_COMPANION = 2, FOLLOWING = 0x40 };

static int here(unsigned id)
{
    const Actor *actor = &world.actors[id];
    return actor->room == world.room && actor->type == world.type &&
           actor->mode == world.mode && actor->site == world.site;
}

static Site *current_site(void)
{
    Site *site = site_at(world.location);
    return site == &world.retired_troop_site ? NULL : site;
}

/* 136EE, 130B9, 13120. Followers come last in the command menu. */
int actors_in_room(uint8_t ids[16])
{
    int n = 0;
    if (!ids)
        return 0;
    for (int pass = 0; pass <= FOLLOWING; pass += FOLLOWING)
        for (unsigned i = 0; i < 16; ++i)
            if (here(i) && (world.actors[i].flags & FOLLOWING) == pass)
                ids[n++] = (uint8_t)i;
    return n;
}

/* 130E7. Chiefs share one actor record and have separate menu entries.
   At stage 5 the prospector's command replaces its numbered entry. */
static unsigned chief_command(unsigned slot)
{
    return world.stage >= 5 && session.prospector_slot == slot + 1 ? 143 : 135 + slot;
}

int actor_commands(unsigned commands[23])
{
    uint8_t ids[16];
    int count = actors_in_room(ids), n = 0;
    if (!commands)
        return 0;
    for (int i = 0; i < count; ++i) {
        if (ids[i] != 15) {
            commands[n++] = 120 + ids[i];
            continue;
        }
        unsigned chiefs = session.chief_count;
        if (!chiefs || chiefs > 8)
            chiefs = 1;
        for (unsigned slot = 0; slot < chiefs; ++slot)
            commands[n++] = chief_command(slot);
    }
    return n;
}

/* 19285, 192C9, 1D523. The playfield has a slot per figure. Companion
   portraits use the open rectangles at DS:1C0C and DS:1C1A. */
unsigned actor_command(int x, int y)
{
    if ((unsigned)x >= 320 || (unsigned)y >= 200)
        return 0;
    if (y >= 152) {
        for (unsigned i = 0; i < 2; ++i) {
            unsigned id = world.companions[i];
            const PanelBounds *rect = &ui.companion_slots[i].bounds;
            if (id == 255)
                break;
            if (id < 16 && point_inside_panel_rectangle(rect,x,y))
                return 120 + id;
        }
        return 0;
    }
    /* 19285 tests the drawn slots, including standing troops during
       battle. A second test of the actor presence mask can reject a
       visible figure during a scripted move. */
    int id = room_pick(x, y);
    if (id < 0 || id >= 23)
        return 0;
    if (id < 15)
        return 120u + id;
    unsigned slot = id - 15;
    return slot < session.chief_count ? chief_command(slot) : 0;
}

/* 19285 pick_room_actor_or_aircraft, DX=X and BX=Y. On the panel it is
   192C9. Each of the 23 anchors at 47F8 with a non-negative x holds the
   figure drawn to its right and below, X in [ax+1,ax+32] and Y in
   [ay+1,ay+80]; CX is the anchor. Then the parked aircraft at 472D,
   X in [ax+1,ax+78] and Y in [ay,ay+59], answers 2Fh. */
int pick_room_actor_or_aircraft(int x, int y, unsigned *cx)
{
    uint16_t dx = (uint16_t)x, bx = (uint16_t)y;
    if (bx >= 0x98)
        return pick_companion_portrait(x, y, cx);
    for (unsigned i = 0; i < 23; ++i) {
        const ActorAnchor *anchor = &session.anchors[i];
        if ((int16_t)anchor->x < 0)
            continue;
        if ((uint16_t)(anchor->x - dx) < 0xffe0)
            continue;
        if ((uint16_t)(anchor->y - bx) >= 0xffb0) {
            *cx = i;
            return 1;
        }
    }
    *cx = 0;
    uint16_t ax = session.aircraft_x;
    if (!ax)
        return 0;
    if ((uint16_t)(ax - dx) < 0xffb2)
        return 0;
    if ((uint16_t)(bx - session.aircraft_y) >= 0x3c)
        return 0;
    *cx = 0x2f;
    return 1;
}

/* 192C9 pick_companion_portrait. CX is the first companion (1152), then
   the second (1153); an empty slot (FFh) ends the search. */
int pick_companion_portrait(int x, int y, unsigned *cx)
{
    *cx = world.companions[0];
    if (*cx == 0xff)
        return 0;
    if (point_inside_panel_rectangle(&ui.companion_slots[0].bounds, x, y))
        return 1;
    *cx = world.companions[1];
    if (*cx == 0xff)
        return 0;
    return point_inside_panel_rectangle(&ui.companion_slots[1].bounds, x, y);
}

/* 1937E. Selecting a chief updates the slot read by troop_for_actor. */
int actor_from_command(unsigned command)
{
    if (command < 120 || command > 143)
        return -1;
    if (command < 135)
        return (int)command - 120;
    uint8_t slot = (uint8_t)(command - 135);
    if (slot >= 9)                              /* 19381 */
        slot = 0;
    /* 19387: slot eight denotes the one-based prospector entry.
       A zero (or negative) entry falls back to the first chief. */
    if (slot == 8) {
        slot = (uint8_t)(session.prospector_slot - 1);
        if (slot & 0x80)                        /* 19390 */
            slot = 0;
    }
    session.chief_slot = slot;                  /* 19394 */
    return 15;
}

static void place_actor(Actor *actor, uint8_t room, uint8_t type, uint8_t mode, uint8_t site)
{
    actor->room = room;
    actor->type = type;
    actor->mode = mode;
    actor->site = site;
}

/* 1316E. Attach the room's troop representatives to temporary actor slots.
   A troop's next field is a one-based number, not a segment address. */
static void assign_representatives(const Site *site)
{
    unsigned troop = site->first_troop;
    for (unsigned n = 0; n < 67 && troop && troop <= 67; ++n) {
        const Troop *t = &world.troops[troop - 1];
        uint16_t offset = (uint16_t)troop_offset(t);
        unsigned task = t->task, hostile = t->flags & 0x80;
        unsigned room = 2, id;
        troop = t->next;
        if (task & 0x20)
            room += site->type >= 0x28;
        else if (hostile)
            continue;
        else if (world.battle)
            --room;
        if (world.room != room)
            continue;
        if (hostile) {
            id = 12;
            Actor *captain = &world.actors[id];
            captain->flags = (uint8_t)((captain->flags & 0xef) | (task & 0x10));
            if (!(world.present & (1u << id)) || session.captain != offset)
                world.captain_progress = 0;
            world.captain_morale = task & 0x10 ? 0xff : t->morale;
            session.captain = offset;
        } else if (task >= 0x80) {
            id = 14;
            session.fremen = offset;
        } else {
            id = 15;
            session.chief_count &= 7;
            session.chiefs[session.chief_count++] = offset;
            if (t == &world.troops[2])
                session.prospector_slot = session.chief_count;
        }
        place_actor(&world.actors[id], world.room, world.type, world.mode, world.site);
    }
    if (site->type == 0x21) {
        place_actor(&world.actors[13], world.room, world.type, world.mode, world.site);
        trade_visit(world.location);
    }
}

void actors_refresh(void)
{
    unsigned present = 0;
    session.chief_count = session.prospector_slot = 0;
    for (unsigned id = 12; id < 16; ++id) {
        world.actors[id].mode = 0x80;
        world.actors[id].site = 0x7f;
    }
    Site *site = current_site();
    if (world.mode == 0x80 && site) {
        assign_representatives(site);
        economy_location(world.location);
    }
    for (unsigned i = 0; i < 16; ++i)
        if (here(i))
            present |= 1u << i;
    world.present = (uint16_t)present;
}

/* 13EFE and 13020. FCh..FFh are world exits. Earlier negative values
   represent unavailable links, e.g. the initially concealed palace rooms. */
int actors_exit(unsigned direction)
{
    if (direction>=4 || world.mode!=0x80) return 0;
    const RoomLink *link=room_link(world.type,world.room);
    if (!link) return 0;
    int dest=link->exits[direction];
    return dest < -5 ? 0 : dest;
}

/* 140C3. Only companions present in the old room move with Paul. */
void actors_relocate_followers(unsigned dx, unsigned bx)
{
    uint8_t room = (uint8_t)dx, type = (uint8_t)(dx >> 8);
    uint8_t mode = (uint8_t)bx, site = (uint8_t)(bx >> 8);
    for (unsigned id = 0; id < 16; ++id) {
        Actor *actor = &world.actors[id];
        if (here(id) && (actor->flags & FOLLOWING))
            place_actor(actor, room, type, mode, site);
    }
}

/* 14057. Room changes also update the history and check the throne.
   1 unless 14078 jumped to 116FC, whose result it then is. */
int actors_relocate(unsigned dx, unsigned bx)
{
    uint8_t room = (uint8_t)dx, type = (uint8_t)(dx >> 8);
    uint8_t mode = (uint8_t)bx, site = (uint8_t)(bx >> 8);
    actors_relocate_followers(dx,bx);
    world.room = room;
    world.type = type;
    world.mode = mode;
    world.site = site;
    world.previous_room = world.last_room;
    world.last_room = room;
    if (session.display_flags & 0x80)
        return 1;
    if (dx == 0x3002)
        return finale_begin();
    world.current_type = mode == 0x80 ? type : 0xff;
    world.current_site = mode == 0x80 ? site : 0xff;
    world.location = mode == 0x80 ? (uint16_t)(0xe4 + sizeof(Site) * site) : 0;
    actors_refresh();
    return 1;
}

/* 19556..19583. Time in a party and time apart use separate stamps. */
static void set_following(unsigned id, int follow)
{
    Actor *actor = &world.actors[id];
    if (follow) {
        if ((uint16_t)(world.ticks - actor->left) >= 2)
            actor->joined = world.ticks;
        actor->flags |= FOLLOWING;
        world.followers |= (uint16_t)(1u << id);
    } else {
        if ((uint16_t)(world.ticks - actor->joined) >= 2)
            actor->left = world.ticks;
        actor->flags &= (uint8_t)~FOLLOWING;
        world.followers &= (uint16_t)~(1u << id);
    }
}

/* 19655 remove_companion_icon. A character who is not in a slot
   returns without drawing. */
static void remove_companion_icon(unsigned id)
{
    uint8_t *slots = world.companions;
    unsigned i = 1;
    uint8_t next = 0xff;
    if (slots[1] != id) {
        i = 0;
        if (slots[0] != id)
            return;
        next = slots[1];   /* 19666 xchg al,[di+1] */
        slots[1] = 0xff;
    }
    slots[i] = next;
    ui.companion_timer[i] = 0;
    hud_companion_icons(page);   /* 19670 jmp 1D763 */
}

/* 19673 insert_companion_icon. The first of two companions makes room
   for a third. 196B2 then draws both slots on the screen at once, over
   whatever view is showing; 1D7B7 blinks the new one afterwards. */
static void insert_companion_icon(unsigned id)
{
    uint8_t *slots = world.companions;
    unsigned i = 0;
    if (slots[0] == id)
        return;
    if (slots[0] != 0xff) {
        i = 1;
        if (slots[1] == id)
            return;
        if (slots[1] != 0xff) {
            /* 1968C. The first companion stops following. */
            if (slots[0] < 16) {
                world.event = (uint8_t)(100 + slots[0]);
                set_following(slots[0], 0);
            }
            slots[0] = slots[1];
        }
    }
    slots[i] = (uint8_t)id;
    ui.companion_timer[i] = 16;
    hud_companion_icons(page);   /* 196B2 jmp 1D763 */
}

/* 19825, the normal close of 1980C close_room_conversation: a follower
   gets the icon (1982B jmp insert_companion_icon) and 197CF returns,
   anyone else loses it (1982E remove_companion_icon) and 19831 goes on.
   Returns 1 on the second. */
int update_companion_icon(unsigned id)
{
    if (id >= 16)
        return 0;
    if (world.actors[id].flags & FOLLOWING) {
        insert_companion_icon(id);   /* 1982B */
        return 0;
    }
    remove_companion_icon(id);       /* 1982E */
    return 1;
}

/* 19849 leave_dialogue_closeup: 19855 inserts a follower's icon and
   never removes one. Its 1C06, 4540, 479E, 47C8 and 47A4 stores are the
   callers' (play.c close_room_conversation and play_reset). */
void leave_dialogue_closeup(unsigned id)
{
    if (id < 16 && (world.actors[id].flags & FOLLOWING))
        insert_companion_icon(id);   /* 19855 */
}

/* 197D9..197E5: record contact, clear the flag for characters who had
   to catch up with Paul, and clear 47E1. */
void actor_close_dialogue(unsigned id)
{
    if (id >= 16)
        return;
    uint8_t *flags = &world.actors[id].flags;
    *flags = (uint8_t)((*flags | 0x20) & 0xfb);  /* 197DD */
    session.action = 0;                          /* 197E5 */
}

/* 197CF close_conversation, from 197D2: nothing without a speaker (47C4
   FFFFh). 197D9 records contact and clears the flag for characters who
   had to catch up with Paul, 197E5 clears 47E1. In flight 197F2 redraws
   the cockpit (the window's); on the ground 1980C takes the close-up
   exit (47A4 bit 7, 19818) or the normal close 19825. */
void actor_end_dialogue(unsigned id)
{
    if (session.speaker == 0xffff)
        return;                      /* 197D2 */
    if (id >= 16)
        return;
    actor_close_dialogue(id);        /* 197D9 */
    if (world.flight)
        return;                      /* 197EB */
    if (session.room_flags & 0x80)
        leave_dialogue_closeup(id);  /* 19818 */
    else
        update_companion_icon(id);   /* 19825 */
}

/* 195E2 invite_follower, ending at the RET 1961A it shares with the
   companion icon routines: the script may decline (47A5 not FFh).
   Actor 14 goes on at 1961B, which troop_recruit translates. */
int invite_follower(unsigned id, DialogueLine *line)
{
    session.response = 0xff;                 /* 195E2 1A1C4 */
    int result = dialogue_event(id, 5, line); /* 195E8 19F31, 195EB 19F8B */
    if (result < 0)
        return -1;
    ++world.command_count;                   /* 195EE */
    world.event = 0;                         /* 195F2 */
    if (session.response != 0xff)
        return 0;                            /* 195FA jne 1961A */
    /* 19608..19616 only change the flag; 1982B/1982E update the
       slots when the conversation closes. */
    set_following(id, 1);
    return 1;
}

/* 19533 dismiss_follower: list six, then 1954C 11E01 adds the
   treatment time for Chani before 19556 clears the flag. */
int dismiss_follower(unsigned id, DialogueLine *line)
{
    session.response = 0xff;                 /* 19533 1A1C4 */
    int result = dialogue_event(id, 6, line); /* 19539 19F31, 1953C 19F8B */
    if (result < 0)
        return -1;
    ++world.command_count;                   /* 1953F */
    if (session.response != 0xff)
        return 0;                            /* 19546 jne 1956C */
    story_dismiss(id);                       /* 1954C */
    set_following(id, 0);                    /* 19556..19568 */
    return 1;
}

/* The port's guards for the invite (195E2) or dismiss (19533) command. */
int actor_follow(unsigned id, int follow, DialogueLine *line)
{
    if (!line || id >= 16)
        return -1;
    memset(line, 0, sizeof *line);
    if (!here(id) || id >= 12 || (world.actors[id].flags & 0x80) ||
        !!(world.actors[id].flags & FOLLOWING) == !!follow)
        return 0;
    return follow ? invite_follower(id, line) : dismiss_follower(id, line);
}

/* 196F1. The independent Fremen uses the fixed slot, even with
   another chief in the same room. */
int check_actor_event(unsigned actor, DialogueLine *line)
{
    if (!line || actor>=16) return -1;
    session.speaker=(uint16_t)actor;                 /* 196F1 */
    if (actor==14) {
        const Troop *unit=troop_at(session.fremen);
        if (unit) troop_select(unit->id);            /* 196FC 131F6 */
    }
    return scan_actor_event_list(actor,line);        /* 19702 */
}

/* 13520 room_event_reaction, the 136EE handler of 136D3 and 135AD.
   Nothing after the first reaction (47A7). 1352D 196F1 and the
   reminder of 12AAF..12B00 are message_room_event, which clears the
   speaker's reminders (13542); then E7 and falls into 13551
   show_reaction_menu, which counts the reaction. */
int room_event_reaction(unsigned id, DialogueLine *line)
{
    if (session.reaction) return 0;                     /* 13525 */
    int result=message_room_event(id,line);
    if (result<=0) return result;                       /* 13531..1353D */
    world.desert_rescue=0;                              /* 1354C */
    return show_reaction_menu()<0 ? -1 : 1;             /* 13551 */
}

/* 13551 show_reaction_menu, after 13520's event (13542..1354C) or
   13633's flight remark. A sighting (23h=3) puts 1F92 up, a danger
   warning (4) 1F9E with What? enabled, both closing through 197CF;
   otherwise outside a scene (4774) and below event 100 the speaker 47C4
   begins its dialogue (193DF, whose 190BD installs 1F7E) and 1D280
   slides it in. Returns 2 where 13592 goes on to 12FFB
   configure_room_arrows, -1 without the scripts. */
int show_reaction_menu(void)
{
    ++session.reaction;                                 /* 13551 47A7 */
    if (world.event==3) {
        show_command_menu(MENU_SIGHTING,CLOSE_CONVERSATION); /* 1355C 1D323 */
        ui.caption.flags=ui.portrait.flags=0;           /* 13565 1BEA, 1356B 1BF8 */
        return 1;
    }
    if (world.event==4) {
        ui.danger_menu[2].text&=(uint16_t)~MENU_DISABLED; /* 1357C */
        show_command_menu(MENU_DANGER,CLOSE_CONVERSATION); /* 13583 1D323 */
        ui.caption.flags=ui.portrait.flags=0;           /* 13586, 1358C */
        return 2;                                       /* 13592 jmp 12FFB */
    }
    if (!session.scripted_scene && world.event<100) {   /* 13595, 1359C */
        if (!dialogue_begin(session.speaker)) return -1; /* 135A3, 135A6 193DF */
        animate_pending_menu_transition();              /* 135A9 1D280 */
    }
    return 1;
}

/* 136EE with BP=3520. Only the first match can react. */
static int scan_room_events(DialogueLine *line)
{
    int reacted=0;
    for (unsigned id=0;id<16;++id) {
        if (!here(id)) continue;                        /* 136FE */
        int result=room_event_reaction(id,line);        /* 1370E */
        if (result<0) return result;
        if (result) reacted=1;
    }
    return reacted;
}

/* 136D3. Explicit events consume 23h after scanning. */
static int room_event(unsigned kind, DialogueLine *line)
{
    world.event=(uint8_t)kind;
    if (!world.event) return 0;
    erase_current_portrait();
    session.reaction=0;
    int result=scan_room_events(line);
    world.event=0;
    return result;
}

/* 136D3 with the event already in 23h, as 1989E calls it. */
int actors_room_event(DialogueLine *line)
{
    if (!line)
        return -1;
    memset(line, 0, sizeof *line);
    return room_event(world.event, line);
}

/* 135AD. A location refresh consumes 47A6 even on the skipped path.
   The airborne branch runs 140F9 and 14182 in travel.c. */
int begin_reactions(void)
{
    world.offer_index=session.reaction=0;
    if (world.flight) world.event=0;
    unsigned skip=session.skip_reactions;
    session.skip_reactions=0;
    if (skip) return 0;
    if (!world.flight) {
        ++world.offer_index;                            /* 135C4 */
        if (world.last_room==8 && (world.selected_shipment & world.pending_shipment)
            && (world.present&8)) shipment_commit();
    }
    return 1;
}

/* 140E6. 1256A also calls this directly for Duncan on a shipment. */
void actors_dismiss_temporary(unsigned id)
{
    unsigned mask=FOLLOWING|LOCAL_COMPANION;
    if (id<16 && (world.actors[id].flags&mask)==mask) {
        set_following(id,0);
        remove_companion_icon(id);   /* 140F5 */
    }
}

/* 140D5. The event sees the whole party, including the companions who
   cannot travel. Dismissal bypasses the voluntary stay request at 19533. */
int actors_depart(DialogueLine *line)
{
    if (!line) return -1;
    memset(line,0,sizeof *line);
    int result=room_event(7,line);
    world.flight_panel_lock=0;
    for (unsigned id=0;id<16;++id)
        if (here(id)) actors_dismiss_temporary(id);
    return result;
}

/* 135AD dispatches the current event. Only a room-to-room move at
   13FCA explicitly sets event 5. Walking outside carries no such event. */
int actors_enter(DialogueLine *line)
{
    if (!line)
        return -1;
    memset(line, 0, sizeof *line);
    world.contacted = 0;
    return begin_reactions() && scan_room_events(line)<0 ? -1 : 1;
}

/* 121FA. Closed palace rooms are rejected before the plot opens them. */
static uint8_t choose_palace_room(void)
{
    for (;;) {
        uint8_t room=(uint8_t)(2+random_range(10));
        if (world.stage<84 && room==3) continue;
        if (world.stage<36 && (room==6 || room==11)) continue;
        return room;
    }
}

/* 1221D. An actor left outside carries a longitude and signed latitude
   in the four bytes otherwise used for room, type, mode and site. */
static void return_to_nearest_site(Actor *actor)
{
    int x=actor->room+256*actor->type;
    int y=(int16_t)(actor->mode+256*actor->site);
    int site=travel_nearest_to(x,y);
    if (!site) return;
    place_actor(actor,1,world.sites[site-1].type,128,(uint8_t)site);
    if (site==world.current_site) actor->flags|=4;
}

/* 12170. Move the nine principal characters before the travelling
   party enters the new site. Companions still follow Paul at 14057. */
static void redistribute_characters(void)
{
    for (unsigned i=0;i<9;++i) {
        Actor *actor=&world.actors[i];
        if (actor->flags & FOLLOWING) continue;
        if (i==3 && actor->mode==128 && actor->site==1) actor->room=4;
        if (actor->mode!=128) {
            return_to_nearest_site(actor);
        } else if (actor->room!=1) {
            if (i>=5 && actor->site==1) actor->room=choose_palace_room();
        } else if (actor->type<33 && actor->site!=world.current_site &&
                   actor->site && actor->site<=70 && !(world.sites[actor->site-1].flags&2)) {
            actor->room=2;
            if (actor->site==1 && actor->id<9) {
                actor->room=palace_home_rooms[actor->id];
                actor->flags&=(uint8_t)~4;
                if (actor->room==6 && world.stage<36) actor->room=10;
            }
        }
    }
}

/* 1401F. Refresh the battle and discovery state before moving followers. */
void actors_enter_site(unsigned id)
{
    if (id<1 || id>70) return;
    Site *site=&world.sites[id-1];
    session.journey_count=0;
    world.location=world.last_site=(uint16_t)site_offset(site);
    combat_refresh();
    world.hostile_losses=world.allied_losses=0;
    story_reveal(id);
    world.current_type=site->type;
    world.current_site=(uint8_t)id;
    if (site->type>=32) site->flags|=16;
    redistribute_characters();
}

int actors_arrive(DialogueLine *line)
{
    if (!line)
        return -1;
    actors_refresh();
    world.event = 5;
    return actors_enter(line);
}

int actors_move(unsigned direction, DialogueLine *line)
{
    int dest, event;
    Site *site;
    if (!line || direction >= 4)
        return -1;
    memset(line, 0, sizeof *line);
    dest = actors_exit(direction);
    if (dest <= 0)
        return 0;
    /* 13F32, 13F72. Snapshot before changing the first-visit flag.
       A scripted interruption can still veto movement afterwards. */
    session.interruption = world.discovery = 0;
    if (world.last_room == 1)
        slot_save(SLOT_ENTRY);
    site = current_site();
    if (site && !(site->flags & 0x10)) {
        site->flags |= 0x10;
        if (world.type < 0x20)
            ++world.visits;
        world.discovery = 0xff;
        slot_save(SLOT_DISCOVERY);
    }
    world.next_room = (uint8_t)dest;
    session.response = 0xff;
    event = room_event(1, line);
    if (event < 0)
        return -1;
    if (session.response != 0xff)
        return 0;
    wait_for_voice();                                /* 13FC5 */
    world.event = 5;
    if (actors_relocate((unsigned)dest | (unsigned)world.type << 8,
                        world.mode | (unsigned)world.site << 8) < 0)
        return -1;
    /* 1406B. A suppressed redraw leaves the current room's contact
       and character lists intact and the entry event pending. */
    if ((session.display_flags & 0x80) || world.stage == 200)
        return 1;
    world.contacted = 0;
    /* 135C8. Accounting precedes the room-entry reaction. */
    if (begin_reactions() && !event && scan_room_events(line)<0)
        return -1;
    return 1;
}

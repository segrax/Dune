#include "play.h"
#include "effects.h"
#include "danger.h"
#include "actors.h"
#include "harvester.h"
#include "ripple.h"
#include "game.h"
#include "events.h"
#include "combat.h"
#include "battle.h"
#include "economy.h"
#include "story.h"
#include "stars.h"
#include "ecology.h"
#include "globe.h"
#include "globe_zoom.h"
#include "transition.h"
#include "init.h"
#include "flight.h"
#include "messages.h"
#include "settings.h"
#include "transmission.h"
#include "mirror.h"
#include "music.h"
#include "mixer.h"
#include "menu_motion.h"
#include "slots.h"
#include <stdio.h>
#include "hud.h"
#include "panel.h"
#include "location.h"
#include "room.h"
#include "map.h"
#include "state.h"
#include "text.h"
#include "variant.h"
#include "timegame.h"
#include "transition.h"
#include "travel.h"
#include "dispatch.h"
#include "troops.h"
#include "trade.h"
#include "visions.h"
#include "book_turn.h"
#include "portrait.h"
#include "phrase.h"
#include "finale.h"
#include <string.h>

static const PlayWaits *waits;
int heading;
int selected_site, speaker = -1;
/* Port: 12E02 and 12E52 block through landing and the panel rise. */
static enum { CRUISING, APPROACHING } flight_phase;
unsigned menu[5];
static DialogueLine line;
static struct {
    unsigned actor, voice, section, place_voice;
    int speaker;
} recording;
static int overlay;
static int closeup_x=-1, closeup_y;
static unsigned remote;
static unsigned report_ms;
static int chief_panel(void);
static int begin_report(unsigned id);
static void install_strategy_commands(void);
static int redraw_dune_map(int selection);

/* 168EB. On the map (46EB bit 7) the selected troop 1954, otherwise the
   troop record that 4758 holds for the chief slot 476C, unvalidated. */
static unsigned chief(void)
{
    if (session.display_flags>=0x80) return ui.selected_troop;  /* 168EE 16906 */
    unsigned slot=session.chief_slot;                           /* 168F5 */
    unsigned p=slot<8 ? session.chiefs[slot] : session.captain; /* 168FE */
    return p<sizeof world ? ((const uint8_t *)&world)[p] : 0;  /* 16902 */
}
static unsigned section;
static int defer_panel_rise; /* Port: 1189A raises the panel after 1C108. */
static int reaction_only, transmission;
static unsigned room_commands[32], command_count;

void play_new(void)
{
    /* 102B4 places one ornithopter at the palace after the intro. */
    ui.music_mode=0;                                  /* 10019 */
    world.ticks=2;                                    /* 1001E */
    ui.opening=0;
    mixer_default_captions();
    hud_prepare_initial_panel(page,palette);            /* 10083..10086 */
    ++world.sites[0].equipment[1];
    world.current_view=0xff;                           /* 1186E negates FB */
    actors_refresh();
    time_reset();
    slot_save(0);
}

void play_reset(void)
{
    flight_phase=CRUISING;
    session.flight_updates=0; /* Port: a reset also abandons a flight before 14FCB. */
    time_sky_handler(NULL);
    if (options_open()) ui.saved_captions=ui.captions;
    recording.voice=0;
    message_finish();
    battle_close();
    harvester_close();
    ripple_stop();
    visions_close();
    globe_close();
    event_stop();
    rescue_stop();
    finale_leave();
    mirror_close();
    transmission_reset();
    if (transmission) message_close();
    transmission=0;
    if (remote) {
        ui.selected_troop=0;
        end_troop_contact(NULL);
    }
    map_drop_report_panel();
    remote=0;
    session.local_orders=0;
    /* [FB] in the location is 1: 1186E negates the map's FFh (15A3D) to
       1, and the next 1186E on row 152 negates it back into the map. */
    world.current_view=1;
    if (!(world.flight&3)) world.flight=0;
    overlay=0;
    session.display_flags=0; /* Port: abandoning a view also releases 46EB. */
    if (speaker >= 0) actor_end_dialogue((unsigned)speaker);
    speaker = -1;
    closeup_x=-1;
    session.room_flags&=0x7f;   /* 19868 close_conversation */
    flight_close();
    portrait_close();
    session.phrase_next=0;
}

void play_more(void)
{
    /* The More row of the top table: 1D423 next_menu_page while DCE4
       has bit 7, 1D429 first_menu_page on a later page. */
    uint16_t handler;
    get_command_row(runtime.more_row,&handler);
    if (handler) call_near(handler,0);
}

/* 19285 answers CX=2Fh only inside the parked-aircraft rectangle at
   472D (draw_location_view sets it at 13A5F and clears it at 137B8);
   the wings drawn outside it are not clickable. */
int play_aircraft(int x,int y)
{
    if (!play_in_room() || world.battle || session.room_flags) return 0;
    unsigned cx;
    return pick_room_actor_or_aircraft(x,y,&cx) && cx==0x2f && travel_available()>0;
}

/* 12FFB. Local conversations keep the direction panel installed by
   the room. Use the same exits for drawing, cursor feedback and input. */
static unsigned room_exits(void);
/* The panel under a speaker's 1F7E: none for a chief or a notification,
   nor while a scene, the obituary, a battle or a flight holds the view.
   A transmission's line keeps the room's: 1283A..1298B never redraw the
   panel, so 1B8E holds the exits 12FFB gave the room, and a move there
   closes 1FF2 through 12997 first (13F28 1D2BD). */
static unsigned conversation_exits(void)
{
    if (transmission) return room_exits();
    if (speaker<0 || remote) return 0;
    if (session.scripted_scene || session.defeat || world.battle || world.flight) return 0;
    return room_exits();
}

unsigned play_exits(void)
{
    if (play_in_room()) return room_exits();
    if (!play_actor_menu() && !play_speaking()) return 0;
    return conversation_exits();
}

static unsigned room_exits(void)
{
    /* 12FFB: while 2B holds a fight at Paul's location the blank panel
       1D1E replaces the arrows. */
    if (world.battle || (world.flight&3)) return 0; /* 12FFB..1301D */
    if (world.mode!=128) return 15;
    unsigned exits=0;
    for (unsigned i=0;i<4;++i)
        if (actors_exit(i)) exits|=1u<<i;
    return exits;
}

static void update_sky(unsigned bank,unsigned remaining)
{
    static unsigned target[256], cached_bank;
    static int cached_desert;
    int desert=room_desert_sky();
    if (!remaining) {
        room_sky(palette,(int)bank,desert);
        return;
    }
    if (bank!=cached_bank || desert!=cached_desert) {
        if (!room_sky(target,(int)bank,desert)) return;
        cached_bank=bank;
        cached_desert=desert;
    }
    room_fade_sky(palette,target,desert,1,remaining);
}

/* 1388D. The same outdoor palette applies on a location draw,
   a resumed flight and the first frame of 14913. */
void enable_outdoor_sky(void)
{
    time_sky_handler(update_sky);
    if (!session.sky_delay) update_sky(session.sky,0); /* 138B0 */
}

/* 12F69. The communications room uses three consecutive SAL scenes. */
static void transmission_scene(void)
{
    if (world.mode==128 && world.site==1 && world.room==8 && world.transmission_count)
        world.palace_rooms[7].variant=session.interruption ? 40 :
                                      world.unread_transmissions ? 39 : 38;
}

/* 12EFB. Room commands precede the actor slots at 12EDA. Unavailable
   actions retain their row and use the disabled ink and input mask. */
unsigned play_location_commands(unsigned commands[5])
{
    unsigned n=0;
    unsigned ride=168 | (world.stage<79 ? COMMAND_DISABLED : 0);
    commands[n++]=152;
    if (world.mode!=128) {
        commands[n++]=ride;
        commands[n++]=game_phase()<11 ? 165 : 166;
    } else if (world.room==1) {
        if (world.battle) {
            commands[n++]=154;
            commands[n++]=155;
            commands[n++]=ride;
        } else {
            /* 12F3E. Keep the seven free counts for 14863 as well
               as testing the ornithopter count here at 12F4A. The
               counts are those of the location record at 114E. */
            Site *location=site_at(world.location);
            if (location) economy_equipment(location,session.available_equipment); /* 12F42 */
            commands[n++]=167 | (location && session.available_equipment[1] ? 0 : COMMAND_DISABLED);
        }
    } else if (world.site==1 && world.room==9) {
        commands[n++]=153;
    } else if (world.site==1 && world.room==8 && world.transmission_count) {
        transmission_scene();
        commands[n++]=215 | (world.unread_transmissions ? 0 : COMMAND_DISABLED);
        commands[n++]=216 | (world.unread_transmissions<world.transmission_count ? 0 : COMMAND_DISABLED);
    }
    commands[n++]=158;
    return n;
}

/* The handler words 12EFB copies from the templates at 21DC..2218 with
   each location command. */
static uint16_t location_command_handler(unsigned text)
{
    switch (text&COMMAND_ID) {
    case 152: return 0x186b;  /* 220C */
    case 149: return 0x18ee;  /* 2210 */
    case 168: return 0x42d1;  /* 2214 */
    case 154: return 0x7317;  /* 2218 */
    case 155: return 0x0fc5;  /* 221C */
    case 167: return 0x42e9;  /* 21DC */
    case 165: return 0x0f48;  /* 21E0 */
    case 166: return 0x0f67;  /* 21E4 */
    case 215: return 0x283a;  /* 21E8 */
    case 216: return 0x283e;  /* 21EC */
    case 153: return 0x0ea6;  /* 21F0 */
    case 158: return 0xa3f0;  /* 21F4 */
    }
    return 0;
}

/* 13096, the rows of 13090: each character's entry (78h plus its id,
   the handler [si+4]) after the location commands; the chiefs share
   actor 15's record (130E7). */
static void room_character_rows(void)
{
    unsigned ids[23];
    int count=actor_commands(ids);
    session.first_room_actor=0;                         /* 12DCA */
    if (count) {
        unsigned actor=ids[0]-120;
        if (actor>=15) actor=15;
        if (!(world.actors[actor].flags&0x40))
            session.first_room_actor=(uint16_t)(0xfd8+actor*sizeof(Actor)); /* 130C6 */
    }
    for (int i=0;i<count;++i) room_commands[command_count++]=ids[i];
    MenuEntry *di=ui.active_menu;
    unsigned n=command_count<27 ? command_count : 26;
    for (unsigned i=0;i<n;++i) {
        unsigned text=room_commands[i], id=(text&COMMAND_ID)-120;
        di[i].text=(uint16_t)text;
        di[i].handler=id<16 ? world.actors[id].callback :
                      id<24 ? world.actors[15].callback : location_command_handler(text);
    }
    di[n].text=0;                /* 130B5: the terminator is one word */
    ui.room_menu_header.page=0;  /* 12EFD */
}

/* 12EDA append_room_characters. Then 12EF2 installs 1F0E:
   set_command_menu(1F0E,0F66,FFh), whose 1D397 draws the first page. */
static void append_room_characters(void)
{
    room_character_rows();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
}

/* 1186B, inside enter_game_view. Leaving the map turns FB from FF into
   1. A positive FB is turned negative and opens the map (11874). */
static void leave_strategy_map(void);
static int show_game_view(void);
static int enter_dune_map(int selection);
static int enter_game_view(void)
{
    clear_cursor_rectangle();
    world.current_view=(uint8_t)-world.current_view;
    if (world.current_view&128) return enter_dune_map(0); /* 11874 */
    return show_game_view();
}

/* 11860. Only the startup path enters before the 11C9 gate.
   The 1186B back edge and direct redraws skip the dip. */
int initial_game_view(void)
{
    if (world.flight) return 1;
    hud_view_capture(page,palette,world.panel_frame);   /* 11868 */
    if (!enter_game_view() || !hud_view_begin(page,palette)) {
        hud_view_cancel();
        return 0;
    }
    while (hud_view_frame(NULL)) {
        wait_irq();
        hud_view_advance(5);
    }
    poll_pending_music();
    runtime.message_time=(uint16_t)runtime.ticks;
    return 1;
}

/* 117E6. Check 11C9 again after every wait. The final pose
   also waits eight IRQ ticks before returning. */
static int advance_panel_animation(void)
{
    while (!world.flight && world.panel_frame!=10) {
        if (!hud_panel_step(page,world.panel_frame+1)) return 0;
        wait_ticks(8);
    }
    return 1;
}

static int enter_current_location(int defer_ripple);

/* Port: 12E36 compares DBD6 and DBD8. Keep the old view separately
   only on entries which actually rendered into the DOS back page. */
static uint8_t entry_view[320*200];
static unsigned entry_colors[256];

void save_entry_view(void)
{
    memcpy(entry_view,page,sizeof entry_view);
    memcpy(entry_colors,palette,sizeof entry_colors);
}

/* 12E29..12E52. A change of outdoor lighting takes transition 10h
   before processing any entry event. */
void present_entry_view(unsigned previous)
{
    static uint8_t destination[320*200];
    static unsigned colors[256];
    if (previous==session.animate_sky || world.battle) return;
    memcpy(destination,page,sizeof destination);
    memcpy(colors,palette,sizeof colors);
    for (unsigned t=0;t<=DISSOLVE_MS;t+=5) {
        memcpy(page,destination,sizeof destination);
        memcpy(palette,colors,sizeof colors);
        if (t==DISSOLVE_MS) break;
        transition_draw(0x10,t,0,entry_view,entry_colors,page,palette);
        wait_irq();
    }
    poll_pending_music();                              /* 12E47 */
}

/* 11877, where 1186B and 1B18B close_book go on: the menus, the map and
   the companion items, then the location. The 11898 dissolve is the
   caller's (hud_view_capture/hud_view_begin). */
static int show_game_view(void)
{
    int approach=flight_phase==APPROACHING;
    unwind_menus_without_transition(); /* 11877 */
    leave_strategy_map();              /* 1187A */
    ui.captions=ui.saved_captions; /* 1187D: the mixer's mode */
    ui.companion_slots[0].flags=0x80; /* 11886 */
    ui.companion_slots[1].flags=0x80;
    play_reset();
    reset_menu_stack();
    if (!enter_current_location(!approach && !hud_view_captured())) return 0;
    /* 12E52 on approach handles the reaction before the rise. */
    if (approach || hud_view_captured()) return 1;
    if (!advance_panel_animation()) return 0;
    /* 13A7C follows the completed room transition, including 117E6. */
    if (!world.battle && world.mode==128 && world.type<32 && world.room==4)
        return ripple_start(page);
    return 1;
}

/* 137B5 from 14D00: the location, the attack or the desert, then the
   panel and the sky. */
static int draw_current_location(void)
{
    int outside=world.mode!=128;
    if (world.battle) {
        if (!battle_draw(page,palette)) return 0;
    } else if (outside) {
        session.room_flags|=1;                       /* 137DF */
        if (!travel_background(page,palette)) return 0;
    } else if (!location_draw(page,palette,world.site,world.room,-2)) return 0;
    if (!hud_draw(page,palette,play_exits(),world.room)) return 0;
    if (!world.battle && (outside || world.room==1 ||
        (world.room==5 && (world.type==16 || world.type==32))))
        enable_outdoor_sky();
    return 1;
}

/* 12DCD..12E2E, the drawing in 12DB1 enter_location: 12EB2
   prepare_location_panel, the attack (12DD3..12DF5: 11BC bit 0, 46DF,
   10ACD) or 12E05..12E26 (DS:14, 46DF, 137B2 the location, 1AD5E
   select_scene_music, 11834 and 11797 the panel). While 4774 is set
   12EB9 draws the blank panel 1D1E, 12EBC closes the portrait and 12EBF
   installs the scene menu instead of the commands and characters.
   Port: hud_draw composites 1D717 and the panel; the commands are
   drawn after it. show_game_view (play_room) redraws through here
   without 12DB1's 12DBA and the 12E29 tail. */
static int draw_location_entry(int defer_ripple)
{
    int scene=session.scripted_scene!=0;
    /* Port: hud_view_begin animates the captured pages separately.
       Its interactive destination needs the final pose immediately. */
    if (hud_view_captured() && !world.flight && !defer_panel_rise) world.panel_frame=10;
    session.room_flags=0;                            /* 12DC7 */
    time_sky_handler(NULL);                           /* 12DE7, 12E0A */
    if (scene) portrait_close();                     /* 12EBC 198E6 */
    harvester_close();                               /* 137B5 */
    room_clear_hits();
    if (!scene) {
        dialogue_place(world.location);              /* 12ECD 12E98 */
        actors_refresh();
        command_count=play_location_commands(room_commands); /* 12ED0 12EFB */
    }
    int outside=world.mode!=128;
    if (world.battle) world.recent_combat|=1;      /* 12DE2 */
    if (scene) {
        if (world.battle ? !battle_draw(page,palette) :
            outside ? !travel_background(page,palette) :
            !location_draw(page,palette,world.site,world.room,-2)) return 0;
        if (!world.battle && (outside || world.room==1 ||
            (world.room==5 && (world.type==16 || world.type==32))))
            enable_outdoor_sky();
        if (!world.battle) finale_request_music();   /* 12E20 1AD5E */
        if (!hud_draw(page,palette,0,world.room)) return 0; /* 12EB9 1D1E */
        set_scripted_scene_menu();                   /* 12EBF */
    } else {
        if (!draw_current_location()) return 0;
        append_room_characters();                    /* 12EDA, 12EF2 */
        /* 137B2's 198E6 follows 13090, clearing its 47AA. */
        if (!world.battle) portrait_close();
    }
    /* 13A7C installs the water callback only in the fourth sietch room. */
    if (!scene && !defer_ripple && !world.battle && !outside && world.type<32 && world.room==4)
        ripple_start(page);
    return 1;
}

static int enter_current_location(int defer_ripple)
{
    reset_input_handlers();                          /* 12DB7 */
    if (!draw_location_entry(defer_ripple)) return 0;
    if (!world.battle) session.room_state=session.animate_sky; /* 12E2E */
    return 1;
}

/* Port: callers requesting a location redraw enter the positive
   branch directly. Only the view toggle at 1186B negates FB. */
int play_room(void)
{
    clear_cursor_rectangle();
    world.current_view=1;
    return show_game_view();
}

/* 137B2: 198E6, then 137B5 redraws the location. */
static int redraw_location(void)
{
    portrait_close();                                /* 137B2 198E6 */
    harvester_close();                               /* 137B5 */
    room_clear_hits();
    return draw_current_location();
}

/* 19879, the end of 197CF close_conversation. 12EFB and 13090 rewrite
   the rows of 1F0E under the conversation menu, which 1D2FD shows
   again; 137B2 redraws the location and 1C412 keeps it as the backdrop.
   1C0F4 and 1C4DD publish the pages, which is the window's. */
static int rebuild_conversation_room(void)
{
    command_count=play_location_commands(room_commands); /* 19879 12EFB */
    if (!world.flight) {
        portrait_close();                            /* 13090 198E6 */
        actors_refresh();                            /* 13093 13127 */
        room_character_rows();                       /* 13096 */
    }
    if (!redraw_location()) return 0;                /* 19886 137B2 */
    portrait_save_backdrop(page);                    /* 19889 1C412 */
    hud_save_panel_background(page);                 /* 1188F 11834 */
    return advance_panel_animation();                /* 19895 117E6 */
}

/* 1980C..19898, the ground tail of 197CF close_conversation. 19818
   takes the close-up exit 19849 (47A4 bit 80h), otherwise 19825 updates
   the speaker's icon; 19831 rebuilds the room only for one who lost it,
   indoors and outside an attack, where 19840 restores the view. */
int play_close_room_conversation(void)
{
    unsigned id=(unsigned)speaker;
    erase_previous_phrase(page);                     /* 1980C */
    speaker=-1;   /* Port: 47A2 is kept, the port's speaker ends here. */
    closeup_x=-1;
    if (session.room_flags&0x80) {                   /* 19818 */
        ui.viewport.flags=0;                         /* 19849 */
        leave_dialogue_closeup(id);                  /* 1984F */
        leave_portrait_closeup();                    /* 19858 */
        /* 19870..198AD: a companion displaced at 1968C left event
           100+id, which 19898 scans at once (136D3) before 19858 again.
           Port: its remark is a line for the window, so the event waits
           for 135AD on the next entry. */
        return rebuild_conversation_room();          /* 19879 */
    }
    int status=1;
    if (update_companion_icon(id) && !world.battle &&
        !(session.room_flags&1))                     /* 19825, 19831 */
        status=rebuild_conversation_room();          /* 19879 */
    if (world.battle) {                              /* 1981A, 19840 */
        portrait_stop_animation();                   /* 19B8B */
        if (!battle_backdrop(page)) return 0;        /* 19843 1C43E */
    }
    return status;
}

/* 12E52 finish_location_entry, the tail of 12DB1 and the entry of
   14F52 and 12E4A. 135AD process_room_entry_reactions (which returns
   on the FFh that 12DBA leaves in 47A6), DC5A takes CE7A. A pending
   reaction (47A7) returns; a new desert step (the sign of 4735) goes to
   13723; outside a location (DS:8 FFh) 12E84 presents the first
   character's face (47AA) unless flying; 4774 returns; otherwise
   12E7A raises the panel (117E6). */
int finish_location_entry(void)
{
    begin_reactions();                                /* 12E52 135AD */
    runtime.message_time=(uint16_t)runtime.ticks;     /* 12E55 */
    if (session.reaction) return 1;                   /* 12E5B */
    if (session.journey_count&128) {                  /* 12E62 */
        unsigned hold=travel_exhaustion();            /* 13723 */
        return hold ? event_sun(hold)>0 : 1;
    }
    if (world.current_type==255) {                    /* 12E6C */
        if (world.flight || !session.first_room_actor) return 1; /* 12E7D, 12E88 */
        unsigned at=(session.first_room_actor-0xfd8)/sizeof(Actor);
        if (at>=16) return 0;
        unsigned id=world.actors[at].id;              /* 12E8E [SI+0Eh] */
        session.speaker=(uint16_t)id;                 /* 12E91 47C4 */
        suspend_flight_view();                        /* 12E94 1978E 14ACA */
        if (!portrait_open((int)id,-1,0,0,page,palette)) return 0;
        /* 197C8 1C0F4, 197CB 1C4DD: the face is presented with 1C517's
           panel figure (11797) over its lower rows. */
        return present_view_rect(page,page);
    }
    if (session.scripted_scene) return 1;             /* 12E73 */
    return defer_panel_rise || advance_panel_animation(); /* 12E7A 117E6 */
}

/* 12DB1 enter_location, from 11BCF, 1189A, 113DB, 113E4 and 137AA.
   12DB4 draws the panel (1D717, here hud_draw), 12DB7
   reset_input_handlers, 12DBA 47A6=FFh, which 135AD consumes. 12DBF
   12D74 caches the SAL layout (port: room_draw_sal loads it), DCE6,
   47A4 and 47AA are cleared. The attack branch ends at 12DF8 in 117E6
   without the 12E52 tail. 12DFB runs 1488A only for 4732 bit 0, which
   the port's approach_frame has already played. 12E29 swaps 46DF into
   46E0: a change takes the 10h dissolve from the old view (12E36,
   1C108), the same lighting 1C0F4 and 1C4CD. */
int enter_location(void)
{
    reset_input_handlers();                           /* 12DB7 */
    session.skip_reactions=0xff;                      /* 12DBA */
    runtime.menu_transition=0;                        /* 12DC4 */
    session.room_flags=0;                             /* 12DC7 */
    session.first_room_actor=0;                       /* 12DCA */
    unsigned previous=session.room_state;
    /* Port: 12E36 compares DBD6 and DBD8; a captured view is the
       caller's dissolve. */
    if (!hud_view_captured()) save_entry_view();
    ripple_stop();
    /* 12E05 clears DS:14 before 137B2, whose 13090 marks the cast
       again; the port builds the rows once, after it. */
    if (!world.battle) world.contacted=0;
    if (!draw_location_entry(0)) return 0;            /* 12DCD..12E26 */
    if (world.battle) return defer_panel_rise || advance_panel_animation(); /* 12DF8 */
    session.room_state=session.animate_sky;           /* 12E2E */
    if (!hud_view_captured()) present_entry_view(previous); /* 12E32..12E4F */
    return finish_location_entry();                   /* 12E52 */
}

/* 1189A. With 46D9 set, 118A4 jumps directly to the redraw.
   Otherwise finish 1C108 before 1AE04, DC5A and the 117E6 rise. */
static int show_initial_location(unsigned transition)
{
    if (session.defeat) return enter_location();
    hud_view_capture(page,palette,0);
    defer_panel_rise=1;
    int ok=enter_location();
    defer_panel_rise=0;
    if (!ok || !hud_view_transition(transition,0,page,palette)) {
        hud_view_cancel();
        return 0;
    }
    while (hud_view_frame(NULL)) {
        wait_irq();
        hud_view_advance(5);
    }
    poll_pending_music();                               /* 118AE */
    runtime.message_time=(uint16_t)runtime.ticks;       /* 118B1 */
    return advance_panel_animation();
}

/* 10FA7, shared by 10F95, 10FC5 and 11BE6. */
int redraw_after_wait(void)
{
    if (!show_initial_location(0x2a)) return 0;
    return hud_companion_icons(page);                /* 10FAF */
}

/* Rebuild commands and actors without replacing a running DAC fade. */
int play_refresh_room(void)
{
    if (!session.animate_sky || !session.sky_delay) return play_room();
    unsigned previous[256];
    memcpy(previous,palette,sizeof previous);
    int desert=room_desert_sky();
    if (!play_room()) return 0;
    if (session.animate_sky && desert==room_desert_sky())
        room_fade_sky(palette,previous,desert,1,1);
    return 1;
}

/* 19FEF 13AF9 prepare_dialogue_backdrop and 19FF3 191A0
   load_portrait_animation: the speaker's sheet is loaded over the view,
   which 188AF then draws the phrase on. Port: the view is drawn again
   (message, travel or room page), which DOS keeps on its page, and
   1978E's 14ACA is taken first because the panel redraw reads it. */
static int load_portrait(unsigned actor)
{
    suspend_flight_view();                              /* 1978E 14ACA */
    if (actor==0xffff) return 1;
    /* 13AF9. Save the standing figure's position before drawing the
       empty room clears its hit boxes. All pages share this view. */
    if ((play_in_room() || play_actor_menu()) && speaker>=0 && world.mode==128 && !world.battle && !(session.room_flags&128)) {
        unsigned slot=speaker==15 ? 15u+session.chief_slot : (unsigned)speaker;
        if (slot<23) {
            int x=session.anchors[slot].x, y=session.anchors[slot].y;
            if (x<0x8000) {
                session.room_flags|=0x80;   /* 13B28 */
                closeup_x=x>240 ? 240 : x;
                closeup_y=y>113 ? 113 : y;
            }
        }
    }
    if (message_active()) {
        if (!message_background(page,palette)) return 0;
    } else if (world.mode!=128) {
        if (!travel_background(page,palette)) return 0;
    } else if (!location_draw(page,palette,world.site,world.room,-1)) return 0;
    if (closeup_x>=0 && !remote && !transmission && !message_active())
        if (!portrait_closeup(page,closeup_x,closeup_y)) return 0; /* 13B43 */
    if (actor==14 || (actor==15 && world.stage!=200)) {
        unsigned id=message_active() ? message_troop() : remote ? remote : troop_for_actor(actor);
        /* The acceptance line still belongs to actor 14 after the
           recruit has already moved into the chief list. */
        if (!id && speaker==15) id=troop_for_actor(15);
        if (id) return portrait_load(14,id,page,palette);
    }
    return portrait_load((int)actor,0,page,palette);
}

/* 1A0AA 1978E present_actor_portrait: 19908 starts the strip, 19BAC
   draws the first pose over the phrase; then 1A0D3 19EFD the voice. */
static int present_portrait(unsigned actor,unsigned voice,unsigned suffix)
{
    if (actor==0xffff) return 1;
    return portrait_present(voice,suffix,page,palette);
}

/* Port: a face drawn again without its phrase (back to the actor's
   commands). */
static int portrait(unsigned actor)
{
    return load_portrait(actor) && present_portrait(actor,0,0);
}

/* The selected troop (1954) with its chief menu 210A, 2122 or 214A (close
   18751, 1780A) on the menu stack, over the strategy map: the report, its
   order menus and the chief's replies. */
int play_reporting(void)
{
    return ui.selected_troop && menu_stack_holds_close(CLOSE_CHIEF) &&
           play_map_screen() && !dispatch_open();
}

/* 182A0 test_dispatch_overview's menu: the inset 212E or 2136 with its
   close 824D (18079, 180A6) over the map, a report's included. */
int dispatch_open(void)
{
    return play_map_screen() && menu_stack_holds_close(CLOSE_INSET);
}

/* The blocking loops that DOS runs over the game that the port still
   runs over the window: 13723's sun, 10E77's rescue and the story scene
   (1C8FB's HNM is running only inside its own loop). Their own state
   says which loop owns the display. */
int play_sequence(void)
{
    return event_clip_running() ||
           rescue_sun_running() || rescue_running() || finale_running();
}

/* 1A3F0 show_mixer_panel's record 1AD6 over the room, until 1A541
   close_mixer_panel resets it: the options panel 2886 with 201A. */
int options_open(void)
{
    return !play_sequence() && play_input_record()==INPUT_MIXER;
}

/* The room's state, which the screens below run in, without a sequence
   or the options panel over it. */
static int room_state(void)
{
    return !play_sequence() && play_input_record()!=INPUT_MIXER && !play_in_flight();
}

/* The view of a room (record 2572 and FB clear): no sequence, mirror,
   console, obituary, globe, picker, map or book over it. A held story
   scene keeps 479E, so it must not read as a phrase in the room. */
static int room_view(void)
{
    return room_state() && !mirror_open() && !transmissions_open() && !defeat_open() &&
           !globe_open() && !destination_open() && !play_map_screen() &&
           !book_open();
}

/* 479E: a phrase is up, in the room (1888F, 18F28; 12C74 for a
   notification) or in a report (18F28 with 2244h). 197CF, 198E6 and
   17C5D take it down. */
int play_speaking(void)
{
    return session.phrase_shown && (room_view() || play_reporting());
}

/* 193DF's 1F7E for the speaker 47C4 in the room view. */
static int conversation_menu(void)
{
    return speaker>=0 && !remote && get_active_menu_table()==MENU_CONVERSATION && room_view();
}

/* The strategy screen: FB=FFh (15A3D) with 15AD3's record 1A9E or the
   inset's 1AAC (18064), the inset included. The console, the mirror and
   the obituary run in the room's state over it. */
int play_map_screen(void)
{
    uint16_t record=play_input_record();
    return room_state() && (world.current_view&128) &&
           (record==INPUT_MAP || record==INPUT_INSET) &&
           !mirror_open() && !transmissions_open() && !defeat_open();
}

/* The strategy map, without the dispatch inset over it. */
int play_on_map(void)
{
    return play_map_screen() && !dispatch_open() && !globe_open() &&
           !destination_open() && !play_reporting();
}

/* An actor's command menu (1F7E or a report's) with no phrase up,
   without the inset. */
int play_actor_menu(void)
{
    return !play_speaking() && (conversation_menu() || play_reporting());
}

/* 17847 update_troop_command_flags, on the rows of 210A for the selected
   troop (1954): 4Fh (79) and the inventory and dispatch rows start
   disabled, then 2111, 2115 and 2119 lose 40h as the troop (SI) allows. */
void update_troop_command_flags(const Troop *t)
{
    MenuEntry *m=ui.chief_menu;
    m[1].text=79|MENU_DISABLED;  /* 17847 */
    m[2].text|=MENU_DISABLED;    /* 1784D */
    m[3].text|=MENU_DISABLED;    /* 17852 */
    if (t->status&4) return;     /* 1785A [si+12]&400h */
    unsigned job=t->task&15;
    if (job!=1) m[1].text&=(uint16_t)~MENU_DISABLED;
    if (job==2) {
        m[1].text=(uint16_t)((m[1].text&0xff00)|86); /* 1786F byte 2110=56h */
        return;
    }
    if (world.stage>=5) m[3].text&=(uint16_t)~MENU_DISABLED;
    const Site *site=site_at(t->location);
    if (world.stage<4 || (t->progress&2) || !site || site==&world.retired_troop_site ||
        (!(site->flags&8) && site->type>=40)) return;
    /* count_available_equipment OR'd with the carried gear [si+19]. */
    economy_equipment(site,session.available_equipment); /* 178A0 fills 46FE */
    unsigned gear=t->gear;
    for (int i=0;i<7;++i) gear|=session.available_equipment[i];
    if (gear) m[2].text&=(uint16_t)~MENU_DISABLED;
}

/* 1780A open_troop_contact_menu. A troop out of telepathic range, or
   travelling other than as 22h, has 2122; one with task bit 40h has 214A;
   otherwise 210A, whose last row is 52h (82) for orders from a sietch (46F3)
   and 53h (83) else. bx=8751, show_command_menu, then 1C13B. */
static void open_troop_contact_menu(unsigned id)
{
    const Troop *t=&world.troops[id-1];
    uint16_t table;
    if (world.out_of_range || ((t->task&32) && t->task!=0x22)) table=MENU_DISTANT_CHIEF;
    else if (t->task&64) table=MENU_SPECIAL_CHIEF;
    else {
        table=MENU_CHIEF;
        ui.chief_menu[4].text=(uint16_t)(82+!session.local_orders);
        update_troop_command_flags(t);
    }
    show_command_menu(table,CLOSE_CHIEF);
}

/* 17EFB. Unpack the seven high bits of the troop equipment byte. */
static void unpack_assigned_gear(const Troop *troop)
{
    for (unsigned j=0;j<7;++j)
        session.assigned_gear[j]=(troop->gear>>(7-j))&1;
}

/* 17F11. Pack 4705..470B back from the last: ROR AX takes bit 0 of each
   byte into AH, so 4705 is bit 7 and bit 0 is clear. */
static void repack_assigned_gear(Troop *troop)
{
    unsigned ah=0;
    for (int j=6;j>=0;--j) ah=(ah>>1)|((session.assigned_gear[j]&1u)<<7);
    troop->gear=(uint8_t)ah; /* 17F23 [si+19] */
}

/* 17C02. Report pages advance independently of room dialogue. The menu
   rows are the top table's: refresh_command_menu redraws them over the
   port's full-page report (a port redraw, DOS leaves the rows alone).
   188DA reads 28E7 before 1A03F puts back the mixer's mode, which the
   port's dialogue_report has done. */
static int chief_panel(void)
{
    DialogueLine report={0};
    if (!remote || !troop_select(remote)) return 0;
    uint8_t captions=ui.captions;
    dialogue_place(world.troop_site);
    if (dialogue_report(&report)<0) return -1;
    if (!map_open_troop_report(page,palette,remote,0,0)) return -1; /* 17C02 17BA3 */
    uint8_t mode=ui.captions;
    ui.captions=captions;
    phrase_select_line(&report);                /* 19719 19FF7 */
    phrase_page[0]=0;
    int shown=present_phrase(report.phrase ? (uint16_t)(0x800|report.phrase) : 0); /* 19FD8 188AF */
    /* Port: the report's lips run for the words of the phrase. */
    if (shown && report.phrase && captions>=MIXER_NO_SUBTITLES && !session.defeat)
        portrait_caption(page,palette,phrase_page,MIXER_NO_SUBTITLES);
    ui.captions=mode;
    if (!shown) return -1;
    if (report.voice) portrait_report_voice(report.voice,phrase_suffix); /* 17C37 19EFD */
    map_chief_step(page,palette);
    session.report_ready=0;                     /* 17C3B */
    if (session.response==0x80) {
        ++session.report_ready;
        unpack_assigned_gear(&world.troops[remote-1]);
        if (!draw_report_gear(page,palette)) return -1;
    }
    if (play_map_screen() || (session.display_flags&128))
        clear_previous_phrase();                /* 17C5D */
    refresh_command_menu();
    return 1;
}

/* 190BD..19117. Only the second entry of the table at 1F7E varies: its
   text in BX and handler in DX. */
static void build_actor_commands(unsigned id)
{
    unsigned flags=world.actors[id].flags;
    uint16_t bx, dx=0x5a03;
    if (id!=12 && (world.present&0x1000)) {
        bx=156;
        dx=0x9584;
        if (!(world.actors[12].flags&16)) goto done;  /* 10A7 */
    }
    bx=147;
    dx=0x5a03;
    if (id==15) goto done;
    if (id==14) {
        bx=150;
        dx=0x95c1;
        if (world.story_flags&16) ++bx;
        goto done;
    }
    bx=145|MENU_DISABLED;
    if (flags&128) goto done;
    bx&=(uint16_t)~MENU_DISABLED;
    dx=0x95e2;
    if (flags&64) {
        ++bx;
        dx=0x9533;
    }
done:
    ui.conversation_menu[1].text=bx;
    ui.conversation_menu[1].handler=dx;
}

/* 190BD build_actor_commands, then 1911A begin_menu_transition and
   set_command_menu(1F7E,97CF,FFh). */
void play_actor_commands(unsigned id)
{
    if (id>=16) {
        memset(menu,0,sizeof menu);
        return;
    }
    build_actor_commands(id);
    begin_menu_transition();
    set_command_menu(MENU_CONVERSATION,CLOSE_CONVERSATION,0xff);
}

static int actor_panel(void)
{
    section=0;
    if (remote) return chief_panel();
    if (speaker<0 || !portrait((unsigned)speaker)) return -1;
    /* Port: the face is drawn again without the phrase, which DOS keeps
       up (1979F), so 479E goes with it. */
    session.phrase_shown=0;
    if (!hud_draw(page,palette,conversation_exits(),world.room)) return -1;
    /* Port redraw: back from a line of the same conversation DOS only
       rewrote the first row (1D61D), so 1F7E is repainted, not slid in. */
    if (get_active_menu_table()==MENU_CONVERSATION && speaker<16) {
        build_actor_commands((unsigned)speaker);
        refresh_command_menu();
    } else play_actor_commands((unsigned)speaker);
    return 1;
}

/* 19ED5 repeat_last_voice. For a chief 47C4 is not below 10h, so the
   face is not aligned and the report face restarts (the What? row of a
   1FAE that 16A80 left after the reply). */
int play_repeat(void)
{
    if (play_actor_menu() && remote) {
        if (!portrait_repeat(16,recording.voice,recording.section,recording.place_voice,page)) return 0;
        map_chief_step(page,palette);
        return 1;
    }
    /* 19ED5 restarts 47DD whether or not the phrase is still up. */
    if ((!play_actor_menu() && !play_speaking()) || remote || speaker<0 ||
        speaker!=recording.speaker) return 0;
    if (!portrait_repeat(recording.actor,recording.voice,recording.section,recording.place_voice,page)) return 0;
    return portrait_step(0,page,palette)>=0;
}

/* The line's action has run 11771 (1A216 for action 3, the milestones of
   action 12), so 4774 is set and the line stays on screen: 1A0BD
   installs 12EBF's menu for a local actor (46EB clear, 47C4 below 10h),
   and 16A80 does it after a chief's order. 1D89B gives the next click,
   with any later section of the line, to 11707. */
static int hold_story_scene(void)
{
    if (!remote && line.actor<16) set_scripted_scene_menu();
    finale_hold(recording.actor,recording.voice,recording.section,recording.place_voice,remote!=0);
    finale_enter();
    return 1;
}

static int pending_line_action;

/* 19FD8..1A0E2 for the line the scan left in SI: for a local speaker
   (46EB clear) 13AF9 and 191A0 (19FEF, 19FF3), then 1A03B 188AF, or
   194E1 188D2 for a later section; 1A03F runs the pending action and
   marks the line (dialogue_finish_page), and 1A0AA presents the face
   (1978E) and starts its voice (1A0D3 19EFD). */
static int present_line(int selected)
{
    int local=!remote && !(session.display_flags&0x40);
    if (local && !load_portrait(line.actor)) return -1;  /* 19FEF, 19FF3 */
    /* Port: the panel under the view the port drew again. */
    if (!remote && !hud_draw(page,palette,conversation_exits(),world.room)) return -1;
    /* Port: 1A0F1 left 28E7 in the scan, which a redraw did not run.
       1A0E2 puts it back after 1A03F. */
    uint8_t captions=ui.captions;
    ui.captions=(uint8_t)mixer_caption_mode(line.offset,section);
    unsigned mode=ui.captions;
    /* Port: 18CE3 opens the report (179EE) for the chief's first page. */
    if (remote && !map_open_troop_report(page,palette,remote,0,0)) return -1;
    phrase_select_line(&line);                                     /* 19FF7 */
    int shown=section ? present_phrase_section(section)            /* 194E1 188D2 */
                      : present_phrase((uint16_t)(0x800|line.phrase)); /* 1A03B 188AF */
    ui.captions=captions;
    if (!shown) return -1;
    if (shown==2) return 1;
    if (remote) {
        /* 1A0AA: 47C4 is not below 10h, so no face; the report's voice. */
        if (line.voice) portrait_report_voice(line.voice,phrase_suffix);
        map_chief_step(page,palette);
        /* 18F28 prepare_phrase_background stores 2244h in 479E. */
        if (mode<MIXER_NO_SUBTITLES) session.phrase_shown=0x2244;
        report_ms=REPORT_DURATION;
    }
    if (selected || section) dialogue_finish_page(&line,selected); /* 1A03F */
    pending_line_action=selected && session.phrase_next;
    if (local) {
        session.shared_voice=(uint8_t)dialogue_shared_record(line.offset);
        int ok=present_portrait(line.actor,line.voice,phrase_suffix); /* 1A0AA, 1A0D3 */
        session.shared_voice=0;
        if (!ok) return -1;
    }
    /* The actor menu clears section, and recruitment can change the
       speaker before the last recording from the previous role ends. */
    recording.speaker=speaker;
    recording.actor=line.actor;
    recording.voice=line.voice;
    recording.section=phrase_suffix;
    recording.place_voice=0;
    if (line.action==13 && line.actor>=14 && !pending_line_action && (!section || selected)) {
        unsigned voice=map_place_voice(session.place);
        if (portrait_queue_place(voice)) recording.place_voice=voice;
    }
    finale_record_line(recording.actor,recording.voice,recording.section,recording.place_voice,remote!=0);
    if (!remote && line.action==13 && !map_dialogue(page,palette,session.place,mode)) return -1;
    /* A local speaker's lines stay under 1F7E, which 193DF installed:
       1A7B1 stop_dialogue_voice and 1A757 (the window's voice) rewrite
       only its first entry (1D61D, 1D617), so the actor's other commands
       stay live while he speaks. Port redraw: hud_draw has repainted the
       panel, so the rows are drawn again. */
    if (!remote && !transmission && speaker>=0 &&
        get_active_menu_table()==MENU_CONVERSATION) {
        show_plain_talk_command();
        refresh_command_menu();
    } else if (get_active_menu_table()==MENU_CHOICE ||
               (transmission && get_active_menu_table()==MENU_TRANSMISSION)) {
        /* 1A252 put 1FFE up during the scan, or 1298B 1FF2 after the
           first line; the panel is drawn again. */
        refresh_command_menu();
    } else if (!transmission) {
        memset(menu,0,sizeof menu);
        menu[0]=159;
        hud_commands(page,menu);
    }
    if (session.scripted_scene) return hold_story_scene();
    return 1;
}

/* Port: redrawing or presenting an event whose scan has already
   finished goes through the line's DOS path again without 1A03F, so
   1A05A, history insertion and the read marker are not repeated. */
static int show_line(void)
{
    return present_line(0);
}

/* 1947F..194F1. Every section substitutes first. Only the section
   leaving 47B6 clear executes the pending action through 1A03F. */
static int continue_dialogue_line(void)
{
    ++section;
    /* 194E8 supplies the section in the top nibble to 1A03F. The
       port retains the phrase identifier and section separately. */
    uint16_t phrase=session.phrase;
    session.phrase=(uint16_t)(phrase+(section<<12));
    int status=present_line(pending_line_action);
    session.phrase=phrase;
    return status;
}

/* Port: the undistorted VIS page remains in the DOS back buffer. */
static uint8_t report_source[320*200];

/* 12CC7. The DNVGA effect reads a fixed source rectangle. */
static void advance_report_signal(void)
{
    if (remote_report_active())
        draw_report_signal(page,report_source);
}

/* 12C9A, the callback of 12C92's transition 06: E8 0, VIS (1C2F2 23h)
   under 1C412 and the face of 47C4 (196D8, 19702 list 10h), then 1BEA,
   1BF8 and 46DF cleared, 1C0B6 removed and 12CC7 every six ticks
   (1DA25). Port: show_line draws VIS and the face with 19EF1's caption,
   which 12BD2 shows after the transition. */
static int draw_report_view(void)
{
    world.panel_frame=0;                                 /* 12C9A */
    int result=show_line();                              /* 12C9F..12CAA */
    if (result<=0) return result;
    ui.caption.flags=ui.portrait.flags=0;                /* 12CAD 1BEA, 1BF8 */
    session.animate_sky=0;                               /* 12CB3 46DF */
    time_sky_handler(NULL);                              /* 12CB8 1C0B6 */
    ripple_stop();
    memcpy(report_source,page,sizeof report_source);
    add_timed_callback(6,TIMED_REPORT_SIGNAL,advance_report_signal); /* 12CBE */
    return result;
}

/* 12C92: 1C108 transition 06 with BP 12C9A. DNVGA's mosaic runs from
   the room to the report on its own tick spins, before any callback. */
static int report_transition(void)
{
    static uint8_t previous[320*200];
    static unsigned previous_colors[256], report_colors[256];
    memcpy(previous,page,sizeof previous);
    memcpy(previous_colors,palette,sizeof previous_colors);
    int result=draw_report_view();                       /* 1C108 BP */
    if (result<=0) return result;
    memcpy(report_colors,palette,sizeof report_colors);
    for (unsigned age=0;age<=MOSAIC_MS;age+=5) {
        memcpy(page,report_source,sizeof report_source);
        memcpy(palette,report_colors,sizeof report_colors);
        if (age==MOSAIC_MS) break;
        transition_draw(6,age,0,previous,previous_colors,page,palette);
        wait_irq();
    }
    return result;
}

/* 12C47..12C8F, 12BD2 after message_poll has taken the record (12BD2
   ..12C44, 12A34): 12C92, the line 19EF1(1), 1F0E's rows emptied and
   redrawn (1D397), then with the clock paused (1B2B9) up to 0BB8 ticks
   or a press (1DDB0) while 12CC7, 19945 and 1A7C2 run, 1B2B3, 12CC7
   removed, 198E6, and 1189A(6) back to the room. */
static int show_remote_report(void)
{
    int result=report_transition();                      /* 12C47 12C92 */
    if (result<=0) return result;
    /* 12C4C 19EF1: the line is up and its voice starts. */
    if (waits && waits->departure_voice) waits->departure_voice(1);
    ui.room_menu_header.page=0;                          /* 12C54 1F0F */
    ui.active_menu[0].text=0;                            /* 12C57 1F10 */
    refresh_command_menu();                              /* 12C5A 1D397 */
    pause_game_time();                                   /* 12C5D 1B2B9 */
    portrait_timer_page(page);
    wait_for_ticks_or_input(0xbb8);                      /* 12C63 1DDB0 */
    portrait_timer_page(NULL);
    if ((int8_t)--ui.time_paused<0) pause_game_time();   /* 12C66 1B2B3 */
    remove_timed_callback(TIMED_REPORT_SIGNAL);          /* 12C6C 1DA5F */
    portrait_close();                                    /* 12C6F 198E6 */
    session.phrase_shown=0;                              /* 12C74 479E */
    message_finish();                                    /* 12C7A EA FFh */
    world.panel_frame=10;                                /* 12C7F E8 */
    return show_initial_location(6);                     /* 12C8C 1189A, 12C8F 1C412 */
}

/* 12B2A's two lines: 12AD8's local report (12B63, then 13542) and
   12BD2's report from elsewhere, which returns with the room redrawn. */
int play_notification(void)
{
    if (!play_in_room() || !message_poll(&line)) return 0;
    section=0;
    speaker=-1;
    if (!message_active()) {
        int result=show_line();                          /* 12AFA..12B29 */
        /* 13595..135A9: with event 0 the speaker's conversation opens
           (193DF, its 190BD installs 1F7E) unless 4774 is set. */
        if (result<=0 || session.scripted_scene || world.event>=100) return result;
        if (!dialogue_begin(session.speaker)) return -1;  /* 135A3 47C4 */
        speaker=(int)line.actor;
        reaction_only=0;
        return result;
    }
    return show_remote_report();                         /* 12BD2 */
}

/* A line is up under the choice table 1FFE that its action 4 or 5
   installed (1A252), until a row (12496) or the view (19458) closes it. */
int play_choice_pending(void)
{
    return play_speaking() && get_active_menu_table()==MENU_CHOICE;
}

int play_speak(int actor)
{
    if (play_in_room()) recording.voice=0;
    if (play_actor_menu() && remote) return chief_panel();
    /* 19468: no next line (nor 47B6's next section) while 1FFE waits for
       its answer. */
    if (play_choice_pending()) return 0;
    int speaking=play_speaking();
    if (speaking && session.phrase_next) {
        prepare_dialogue_display();                     /* 19472 19F40 */
        return continue_dialogue_line();                /* 1947F 47B6 */
    }
    if (speaking && message_active()) return play_room();
    if (speaking) session.action=0;
    if (speaking && session.defeat) return play_room();
    /* 194C0 closes 1FF2 through 12997. Only an explicit disconnect
       or a viewport press enters 12993 with event 6. */
    if (speaking && transmission) return transmission_disconnect(0);
    if (speaking && reaction_only)
        return speaker>=0 ? actor_panel() : play_room();
    if (!speaking) {
        if (actor==12) combat_interrogate();
        if (!remote && (actor==14 || actor==15) && !troop_select(troop_for_actor((unsigned)actor))) return -1;
        if (actor<0) return 0;
        session.speaker=(uint16_t)actor;                /* 193B3 47C4 */
        /* 19409: 193DF's 190BD installs 1F7E before 193DC shows the
           first line. */
        if (!dialogue_begin((unsigned)actor)) return 0;
        speaker=actor;
        reaction_only=0;
    }
    /* 19472 (and 193DC's jmp to it): 19F40 puts back the balloon
       margins 40, 16, 16, 16 off the map, which a troop report (17A41)
       or a subtitle (18D69) may have changed since the last line. */
    prepare_dialogue_display();                         /* 19472 19F40 */
    int result=dialogue_prepare_next(&line);
    /* 194C0: with no line left (the merchant's 194C3 restart is
       scan_dialogue's) close_menu takes 1F7E down; its close handler
       197CF clears 1C06 and 479E and goes back to the game view
       (19879, play_room). */
    if (!result) {
        if (remote) return actor_panel();
        close_menu(0);
        return play_room();
    }
    if (result<0) return -1;
    section=0;
    return present_line(1);
}

int play_react(const DialogueLine *reaction)
{
    if (!reaction->phrase) return speaker>=0 ? actor_panel() : play_room();
    line=*reaction;
    section=0;
    reaction_only=speaker>=0;
    if (!reaction_only) speaker=(int)reaction->actor;
    return show_line();
}

int play_follow(void)
{
    if (speaker<0 || speaker>=12) return 0;
    DialogueLine response;
    int follow=!(world.actors[speaker].flags&64);
    if (actor_follow((unsigned)speaker,follow,&response)<0) return -1;
    return play_react(&response);
}

/* 169B3, the handler of row 79 (and 86) of 210A. Job 2 has 215A; the
   other jobs have the table of their order group (1693B, job/4): 216E,
   2182 (21A6 for group 2), with 219A for job 5. The first row (5Dh, 93)
   is disabled before stage 10h and 5Fh (95) beyond 1Eh of the nearest
   hidden fort. 16A07 disables 77h (119) without story flag 20h. All are
   level F8h with close 0F66. */
static void occupation_menu(void)
{
    unsigned id=chief();
    if (!id || id>67) return;
    const Troop *t=&world.troops[id-1];
    unsigned job=t->task&15;
    uint16_t table=MENU_ORDERS_JOB2;
    MenuEntry *m=ui.orders_job2_menu;
    unsigned n=4; /* entries before the end word */
    if (job!=2) {
        unsigned group=job>>2; /* 169C2 get_order_group */
        if (group<1) {
            table=MENU_ORDERS_GROUP0;
            m=ui.orders_group0_menu;
        } else if (group>1) {
            table=MENU_ORDERS_GROUP2;
            m=ui.orders_group2_menu;
            n=5;
        } else {
            table=MENU_ORDERS_GROUP1;
            m=ui.orders_group1_menu;
            n=5;
            m[1].text&=(uint16_t)~MENU_DISABLED; /* 169D5 */
            if (world.nearest_hidden_fort.distance>=30) m[1].text|=MENU_DISABLED;
            if (job==5) {
                show_command_menu(MENU_ORDERS_JOB5,CLOSE_NONE); /* 169F1 */
                return;
            }
        }
        m[0].text&=(uint16_t)~MENU_DISABLED; /* 169F6 */
        if (world.stage<16) m[0].text|=MENU_DISABLED;
    }
    /* 16A07 */
    for (unsigned i=0; i<n && (m[i].text&0x0fff); ++i) {
        if ((m[i].text&0x0fff)!=119) continue;
        m[i].text=(uint16_t)((m[i].text&0x0fff)|((world.story_flags&32) ? 0 : MENU_DISABLED));
        break;
    }
    show_command_menu(table,CLOSE_NONE); /* 16A25 */
}

/* The order menus of 169B3 are the top table: 215A, 216E, 2182, 219A
   or 21A6. */
int orders_menu_open(void)
{
    uint16_t table=get_active_menu_table();
    return table==MENU_ORDERS_JOB2 || table==MENU_ORDERS_GROUP0 ||
           table==MENU_ORDERS_GROUP1 || table==MENU_ORDERS_JOB5 ||
           table==MENU_ORDERS_GROUP2;
}

int play_troop_command(unsigned command)
{
    DialogueLine response;
    if (command==156 && speaker>=0) {
        memset(&response,0,sizeof response);
        if (combat_overpower((unsigned)speaker,&response)<0) return -1;
        return play_react(&response);
    }
    if (speaker==14 && (command==150 || command==151)) {
        int ok=troop_recruit(&response);
        if (ok<0) return -1;
        if (ok) speaker=15;
        return play_react(&response);
    }
    if (speaker!=15) return 0;
    if (command==77 && remote) return chief_panel();
    if (command==93) {
        /* 17734, 1775C and 1776D. A refusal goes back to the chief menu
           without a transition (177CC restore_parent_menu); an accepted
           search closes the order menu (16A33, 16AB5). */
        int found=equipment_search(chief(),&response);
        if (found<0) return -1;
        if (orders_menu_open()) {
            if (found) close_menu(0);
            else restore_parent_menu();
        }
        return play_react(&response);
    }
    if (command==78) {
        if (!chief()) return 0;
        return play_equipment(7);
    }
    if (remote && (command==79 || command==86)) {
        occupation_menu();
        return 1;
    }
    /* 15A03. Enter the map with this chief selected, including when
       several troops share the same sietch. */
    if (command==147 && !remote && (play_actor_menu() || play_speaking())) {
        unsigned id=chief();
        if (!id || id>67) return 0;
        ++session.local_orders;                    /* 15A06 */
        world.current_view=(uint8_t)~world.current_view; /* 15A10 */
        if (!enter_dune_map(world.site)) return 0; /* 15A14 */
        return begin_report(id);                   /* 15A17 */
    }
    if (command==80) return play_dispatch(remote ? selected_site : world.site);
    if (command==161) return actor_panel();
    unsigned job;
    if (command==95 || command==96 || command==97) {
        unsigned id=chief();
        if (!id || id>67) return 0;
        job=(world.troops[id-1].task&12)|(command==96 ? 2 : 1); /* 16A3A for 16A45, 16A2F, 16A2B */
    }
    else if (command>=117 && command<=119)
        job=command==117 ? TROOP_MINING : command==118 ? TROOP_MILITARY : TROOP_ECOLOGY;
    else return 0;
    /* 16A89 request_troop_order. 16B21 assign_occupation updates 210A for
       the selected troop, and 16AB5 closes the order menu. */
    int ordered=troop_order(chief(),job,&response);
    if (ordered<0) return -1;
    if (ordered && remote) update_troop_command_flags(&world.troops[remote-1]);
    if (orders_menu_open()) close_menu(0);
    /* 16AB5: the task already held, or no reply, only closes the order
       menu (1D2E2); the report is not presented again. */
    if (!response.phrase) {
        if (command==117 && chief()==3) set_scripted_scene_menu();
        return 1;
    }
    int result=play_react(&response);
    /* 16A71 request_mining: for troop 3 (SI=8E0h) and job 1,
       16A80 jmp set_scripted_scene_menu after 16A89, whether or not the
       reply started a scene. Its Continue row is 11707 either way. */
    if (command==117 && chief()==3) set_scripted_scene_menu();
    return result;
}

/* 11762, the end of 11736 when DS:FB is negative: select_scene_music,
   selected_troop_record and jmp open_troop_contact_menu. Nothing redraws
   the screen: the report panel keeps the scene's last phrase, and a
   court page that 12DB1 presented over the map stays under the menu. */
int play_restore_troop_contact(void)
{
    if (!remote) return 0;
    /* 113C2: the scene's lines on the map ended in clear_previous_phrase. */
    session.phrase_shown=0;
    open_troop_contact_menu(remote);
    return 1;
}

/* 12DB1, 125DD and 12677. The first room has already been drawn when
   Duncan stops following. 19655 removes his icon immediately, but only
   the redraw on the return flight puts him in a standing slot. */
static int capture_shipment(uint16_t entering_followers)
{
    uint16_t departing_followers=world.followers;
    uint8_t duncan_flags=world.actors[3].flags;
    int ok=1;
    for (int returning=0;returning<=1 && ok;++returning) {
        if (!returning && (entering_followers&8)) {
            world.followers|=8;
            world.actors[3].flags|=0x40;
        }
        session.interruption=(uint8_t)returning;
        command_count=play_location_commands(room_commands);
        /* 125E6 selected STARS (1C13E 2Ch): 12677's 12DB1 draws the room
           over its colours, which the room's sheets do not replace. */
        ok=(!returning || stars_palette(palette)) &&
           location_draw(page,palette,1,8,-2) &&
           hud_draw(page,palette,play_exits(),8);
        if (ok) {
            append_room_characters();
            portrait_close();                            /* 12E13 137B2 198E6 */
            if (returning) shipment_return_room(page,palette);
            else ok=shipment_begin(page,palette);
        }
        world.followers=departing_followers;
        world.actors[3].flags=duncan_flags;
    }
    session.interruption=0;
    return ok;
}

/* 135E3, the room reaction play_move held while the host ran the
   shipment that 135E0 captured. */
static DialogueLine shipment_reaction;

int play_shipment_reaction(void)
{
    DialogueLine reaction=shipment_reaction;
    memset(&shipment_reaction,0,sizeof shipment_reaction);
    return play_react(&reaction);
}

int play_move(int direction)
{
    if ((unsigned)direction>=4 || !(play_exits() & (1u<<direction))) return 0;
    /* 13F27 closes the actor menu before running departure events.
       A new line triggered by the exit belongs to its own speaker. */
    /* 13F28 unwind_menus_without_transition has already closed 1F7E
       (197CF), so the speaker 47C4 tells a conversation that was up. */
    if (!play_in_room() || speaker>=0) play_reset();
    unsigned pending=world.pending_shipment;
    uint16_t entering_followers=world.followers;
    DialogueLine reaction;
    if (world.mode!=128 || actors_exit((unsigned)direction)<0) {
        if (travel_walk(direction,&reaction)<0) return -1;
        unsigned hold=travel_exhaustion();
        if (hold) return event_sun(hold);
    } else if (actors_move((unsigned)direction,&reaction)<0) return -1;
    /* 14078 jumped to 116FC, whose scene now owns the view. */
    if (world.stage==200 && session.scripted_scene) {
        finale_enter();
        return 1;
    }
    /* 135E3. The room reaction needs the returning actors' hit boxes.
       Its portrait and caption palette belong after both captures. */
    if (pending && !world.pending_shipment && world.site==1 && world.room==8) {
        if (!capture_shipment(entering_followers)) return -1;
        /* 135E0 runs 12566 to its end before 135E3 scans the reactions,
           so the line (and its DC2B, which gates 12555's 1AB15 and
           12619's 1AB4F) waits for play_shipment_reaction. */
        shipment_reaction=reaction;
        return 1;
    }
    return play_react(&reaction);
}

/* The driver's source page for 1BC99's pixelation (the port's screen
   is PAGE). */
static uint8_t globe_backdrop[320*152];

/* The globe screen: the record 2562 that 1B8E1 installs. */
int globe_open(void)
{
    return play_input_record()==INPUT_GLOBE;
}

/* DD02, the results that 1B96B shows over the globe. */
int globe_results_shown(void)
{
    return globe_open() && runtime.globe_results;
}

static int compose_map_from_globe(void)
{
    return play_map(0) ? 1 : -1;
}

static int compose_globe(void)
{
    return play_globe(0,-1);
}

/* 1BC8D: 1BC90 animate_globe_zoom from DX,BX runs to its end, in a loop
   of its own (no game_event_loop, so no input), then 1BC96 jmp 15A3D
   opens the strategy map. 1BC8D hide_cursor is the window's; 1BC93
   fade_out_music is the window's soundtrack. */
static int zoom_globe_into_map(int x,int y)
{
    memcpy(globe_backdrop,page,sizeof globe_backdrop);
    if (animate_globe_zoom(page,globe_backdrop,x,y,wait_irq)<0) return -1; /* 1BC90 */
    world.current_view=255;                                                 /* 15A3D */
    return draw_map_transition(2,compose_map_from_globe,page,palette,wait_irq); /* 1BC96, 15A50 */
}

/* 1BC64, the left press of 2562: a point of the disc (1BC66
   hit_test_globe, 1BC6B globe_to_world) becomes 197C/197E, and 1BC7C
   zooms from it (1BC8D). */
int play_globe_map(int x,int y)
{
    int lon,lat;
    if (!globe_open() || !globe_point(x,y,&lon,&lat)) return 0;
    ui.globe_longitude=(uint16_t)lon;
    ui.globe_latitude=(int16_t)lat;
    if (!publish_globe(page,palette)) return -1; /* 1BC77 */
    return zoom_globe_into_map(x,y);
}

/* 1BC81 open_map_from_globe, the handler of panel 1DC6's background:
   the globe turns to the player (1BA9E), 15B5D centres the map on him
   and 1BC87 zooms from the disc's centre (A0h,4Fh). Each step of the
   rotation is presented (1B999, globe_set_present). */
int open_map_from_globe(void)
{
    if (!globe_open()) return 0;  /* Port guard. */
    if (!rotate_globe_to_player(page,palette)) return -1; /* 1BC81 */
    center_map_on_player();                               /* 1BC84 */
    return zoom_globe_into_map(0xa0,0x4f);                /* 1BC87..1BC96 */
}

/* 1BC4E hit_test_globe: carry for DX-60h below 80h and BX-19h below
   6Dh, the rectangle round the disc. */
static int hit_test_globe(int dx,int bx)
{
    return (unsigned)(dx-0x60)<0x80u && (unsigned)(bx-0x19)<0x6du;
}

/* 1B941 set_globe_commands. Row 1 of 204A is Results (B1h, 1B96B) or,
   with the results shown (DD02), B2h and 1B961; then set_command_menu
   (204A, D917) at row FFh. */
static void set_globe_commands(void)
{
    int results=runtime.globe_results!=0; /* 1B94A */
    ui.globe_menu[1].text=results ? 0xb2 : 0xb1;
    ui.globe_menu[1].handler=results ? NEAR_CLOSE_GLOBE_RESULTS : NEAR_OPEN_GLOBE_RESULTS;
    set_command_menu(MENU_GLOBE,NEAR_RETN,0xff);
}

/* 1BC1F, the move handler of 2562. Under 204A or 2062 only: over the
   globe 1BC42 installs 2062 (one highlighted instruction) at row 0, off
   it 1BC39 puts 204A back. */
int update_globe_commands(void)
{
    uint16_t bp=get_active_menu_table();
    if (bp!=MENU_GLOBE && bp!=MENU_GLOBE_HOVER) return 0;
    if (hit_test_globe(runtime.pointer_x,runtime.pointer_y)) {
        if (bp==MENU_GLOBE_HOVER) return 0;
        set_command_menu(MENU_GLOBE_HOVER,NEAR_RETN,0);
        return DISPATCH_REDRAW;
    }
    if (bp==MENU_GLOBE) return 0;
    set_globe_commands();
    return DISPATCH_REDRAW;
}

/* 1B96B select_globe_results (open_globe_results, DD02=FFh) and 1B961
   (close_globe_results, DD02=0), then 1B972 redraw_globe_with_player
   and set_globe_commands. */
int select_globe_results(int results)
{
    return play_globe(results,-1);
}

/* 1B9B9 (up, tilt +8), 1B9C0 (down, -8), 1B9CC (right, rotate -20h) and
   1B9D3 (left, +20h), the repeat arrows of 1DC6: nothing unless the left
   button is down (shr ax,1), then 1B9CA/1B9DD redraw_globe_with_player. */
int turn_globe(int direction,uint8_t buttons)
{
    if (!(buttons&1)) return 0;
    return play_globe(globe_results_shown(),direction);
}

/* 1BA9E, the centre item of 1DC6: a step towards the player. */
int centre_globe(void)
{
    return play_globe(globe_results_shown(),4);
}

/* 1BA75. The globe turns in 32-cell steps at the equator. */
int play_globe(int results, int direction)
{
    int open=globe_open();
    if (open && direction>=0) return globe_turn(page,palette,direction) ? 1 : -1;
    /* 1B8CC 1B8A7 opens on the centre 197C/197E from any screen. */
    int lon=ui.globe_longitude,lat=ui.globe_latitude;
    if (lat>-32 && lat<32) lat=lat<0 ? -32 : 32;
    if (!open) ui.selected_troop=0; /* 1B8C9 leave_strategy_map, 15AF6 */
    /* 1B8C6 keeps FB from the originating screen for 1B401. */
    runtime.globe_results=results ? 0xff : 0; /* 1B827, 1B964, 1B96E */
    int ok=open ? globe_toggle(page,palette,results) :
           results ? globe_results(page,palette,lon,lat) : globe_draw(page,palette,lon,lat);
    if (ok) {
        set_globe_commands();                          /* 1B83B, 1B975 */
        set_cursor_rectangle(&globe_bounds);  /* 1B85A draw_globe_with_halo */
    }
    return ok ? 1 : -1;
}

/* 118BA suspend_view_for_map_or_book, from 15A1F and 1AEDE. */
static void suspend_view_for_map_or_book(void)
{
    ui.viewport.flags=0;                          /* 118BA 1C06 */
    ui.companion_slots[0].flags=0;                /* 118C0 1C14 */
    ui.companion_slots[1].flags=0;                /* 118C6 1C22 */
    ripple_stop();                                      /* 118CC 139E6 */
    if (waits && waits->release_loop) waits->release_loop(); /* 118CF */
    harvester_close();                                  /* 118D2 14D00 */
    unwind_menus_without_transition();                  /* 118D5 1D2BD */
    suspend_flight_view();                              /* 118D8 14ACA */
    portrait_close();                                   /* 118DB 198E6 */
    time_sky_handler(NULL);                             /* 118DE 46DF */
    if (world.battle) battle_close();                   /* 118EA 10B21 */
}

/* 15A1A enter_dune_map: 28E7 shows balloons on the map until 1187D
   puts the mixer's mode back, 15A1F suspends the view and 15A22 centres
   on the player. 15A25..15A3A (the dissolve, the instructions and the
   panel) are play_map's and the window's. */
static int enter_dune_map(int selection)
{
    ui.captions=MIXER_BALLOONS; /* 15A1A */
    suspend_view_for_map_or_book();   /* 15A1F */
    center_map_on_player();           /* 15A22 */
    if (!play_map(selection)) return 0; /* 15A25 */
    if (!session.local_orders && !overlay) map_instructions(page); /* 15A30 */
    poll_pending_music();                       /* 15A53 */
    return hud_view_captured() || advance_panel_animation();     /* 15A3A */
}

/* 15A9A redraw_dune_map up to 15AC5. The port also draws the map this
   way where DOS redraws only part of it (the inset toggle 153F1, the phase
   refresh 11C18, the inset drag); those callers keep the menu stack. */
static int redraw_dune_map(int selection)
{
    unsigned commands[5];
    if (world.mode!=128 && play_in_room() && selection==world.site)
        selection=((world.last_site)-0xe4)/28;
    /* 15A9A draws at 197C and 197E whatever the selection; 1B6DE stores
       the clamped latitude back in 197E. */
    if (ui.globe_latitude< -75) ui.globe_latitude=-75;
    if (ui.globe_latitude>75) ui.globe_latitude=75;
    if (!(selection ? map_strategy(page,palette,selection,overlay,commands) :
          map_strategy_at(page,palette,ui.globe_longitude,ui.globe_latitude,0,overlay,commands)))
        return 0;
    /* FB is the caller's: 1186E negates it, 15A10 complements it and
       15A3D sets it, before 15A1A. 15A9A leaves it. */
    selected_site=selection;
    /* Port redraw: the full map covered the rows, which 1D397 repaints
       from the top table (DOS leaves them on screen). */
    refresh_command_menu();
    return 1;
}

/* 15A9A redraw_dune_map. 15AC5 is 1878C, whose 18819 installs 20F2 at
   level FFh: every deeper menu is closed through its handler first. */
int play_map(int selection)
{
    /* 15A60 suspend_flight_view of 15A56 init_dune_map_frame, which
       15A5B skips once 46EB is up; the lock then already holds. */
    suspend_flight_view();
    session.display_flags=overlay ? 0xc0 : 0x80; /* 15A7E, 15AC9 */
    if (!redraw_dune_map(selection)) return 0;
    set_command_menu(MENU_STRATEGY,CLOSE_NONE,0xff);
    return 1;
}

int play_map_refresh(void)
{
    if (!play_on_map() || !redraw_dune_map(selected_site)) return 0;
    refresh_command_menu();
    return 1;
}

/* 46EB persists through reports and their child menus. */
unsigned play_strategy_flags(void)
{
    return session.display_flags;
}

/* Port: elapsed animation time only. 1D83B owns phase advancement. */
int play_strategy_animate(unsigned ticks)
{
    if (globe_open()) return globe_tick(page,palette,ticks);
    return play_on_map() ? map_tick(page,palette,ticks*5) : 0;
}

/* Port: one strategy clock pass outside game_event_loop. */
int play_strategy_tick(unsigned ticks)
{
    if (!play_on_map() && !globe_open()) return 0;
    time_interrupt(ticks,1);
    int status=session.defeat ? 0 : poll_game_clock(1);
    if (session.defeat) return event_defeat();
    if (status && status!=DISPATCH_REDRAW) return status;
    int changed=play_strategy_animate(ticks);
    return changed ? changed : status==DISPATCH_REDRAW;
}

/* 11C18. Refill the two open panels before 1331E restores the selected
   site's variables. 46EB=0 and FB negative selects globe results. */
int refresh_map_or_globe_after_phase(void)
{
    if (!(session.display_flags&0x80)) {
        if (!session.display_flags && (world.current_view&128) &&
            globe_results_shown()) return globe_refresh_results(page) ? 1 : -1;
        return 0;
    }
    unsigned summary=map_summary_troop();
    int site=map_site_popup();
    if (summary) {
        dismiss_troop_summary(page);
        map_summary(page,palette,summary);
    }
    if (site && !redraw_site_popup(page,palette,site)) return -1;
    return summary || site;
}

/* 15D6D. Port: reconstruct the strategy page and restore the panels
   that DOS leaves over the rebuilt map. */
int redraw_changed_map(void)
{
    session.map_changes=0;
    if (!session.display_flags) return 0;
    if (!(session.display_flags&0x80)) { /* 15D7E, indirect through 46ED */
        if (session.map_redraw==0x4377 || session.map_redraw==0x49a0)
            return flight_redraw_map(page,palette) ? 1 : -1;
        return 0;
    }
    unsigned focus=map_focused_troop();
    unsigned summary=map_summary_troop();
    int site=map_site_popup();
    if (!redraw_dune_map(selected_site)) return -1;
    if (focus) map_focus_troop(page,palette,focus);
    /* 11C18 redraws the summary and the site popup. The menu stays: the
       port's full redraw drew 20F2's rows, so the top menu comes back. */
    if (summary) map_summary(page,palette,summary);
    if (site && !redraw_site_popup(page,palette,site)) return -1;
    refresh_command_menu();
    return 1;
}

/* 153F1, the handler of 20F2 row 2, and the legend's mode cycle.
   Opening (15400) closes the popup or menu (15F79) and the summary
   (1A6A2); neither direction installs a menu. */
static int close_site_popup_or_menu(void);
int play_overlay(int cycle)
{
    if (!play_on_map()) return 0;
    if (!cycle) session.overview_flag=0; /* 153F1 */
    if (!cycle && overlay) { /* 153F6 */
        overlay=0;
        return close_region_overview(page);
    }
    if (cycle && overlay) { /* 15970 */
        overlay=3-overlay;
        return open_region_overview(page,palette,overlay);
    }
    overlay=1;
    dismiss_map_instructions(page); /* 15416 */
    close_site_popup_or_menu();    /* 15419 */
    dismiss_troop_summary(page);   /* 1541C */
    return open_region_overview(page,palette,overlay);
}

/* 17B36. 46D8 skips the panel close animation, which the redraw that
   follows drops as well. 18770 ends a chief report once a troop is
   selected (1954): its menu unwind closes the inventory (17D68) and the
   contact with its report panel and voice (18751). 15F79 and 1A6A2 close
   the popup or site menu and the summary (scroll_strategy_map may have
   hidden both already). DCE6=80h keeps these closes from sliding. */
static void restore_strategy_menu_after_report(void);
static void dismiss_map_panels(void)
{
    session.skip_panel_close=1; /* 17B38 */
    runtime.menu_transition=0x80; /* 17B3D */
    restore_strategy_menu_after_report();
    close_site_popup_or_menu();
    dismiss_troop_summary(page);
    runtime.menu_transition=0; /* 17B4B */
    session.report_ready=0; /* 17B50 */
}

/* 1881F, 18824, 18829 and 1882E with the button held, wherever the map
   arrows (1CCA) are the active panel. With the inset open 18858 moves its
   centre and jumps to 1542F, which redraws the inset alone, so a report or
   the inventory stays open. Otherwise 18850 is 17B36 and [46ED]=15A9A,
   which ends the report (18751) and redraws the map with the strategy
   commands. */
static int reset_and_redraw_panned_map(void)
{
    dismiss_map_panels();                 /* 18850 */
    if (!play_map(0)) return -1;          /* 18853, 46ED=15A9A */
    return 1;
}

static int play_map_scroll(int direction)
{
    if (scroll_strategy_map(page,direction)) return redraw_region_overview(page,palette) ? 1 : -1;
    if (dispatch_open()) return -1;
    return reset_and_redraw_panned_map();
}

/* Port: enhancement, map_zoom_win.c. A click on the zoomed-out map
   beyond the detail view moves the detail centre 197C/197E there, as
   18831's scroll moves it by a step, and redraws through 18850. */
int play_map_recentre(uint16_t lon,int lat)
{
    if (!play_on_map() && !play_reporting()) return 0;   /* a report ends, as at 18850 */
    map_hide_popup(page);
    ui.globe_longitude=lon;
    ui.globe_latitude=(int16_t)lat;
    return reset_and_redraw_panned_map();
}

/* Port: enhancement, map_zoom_win.c. Panning the zoomed dispatch inset
   moves its centre 1980/1982 as 18858 moves it by a step, and 1542F
   redraws the inset alone (play_map_scroll), so the report and its
   march prompt stay. */
int play_inset_recentre(uint16_t lon,int lat)
{
    if (!dispatch_open()) return 0;
    ui.overview_longitude=lon;
    ui.overview_latitude=(int16_t)(lat<-42 ? -42 : lat>42 ? 42 : lat);
    return redraw_region_overview(page,palette) ? 1 : -1;
}

/* 18831 test al,1: the release re-fire (1D944, AL=0) does nothing. In
   the destination picker (46EB set) the step moves 197C/197E and [46ED]
   redraws the navigation map. */
static int scroll_map(uint8_t buttons,int direction)
{
    if (!(buttons&1)) return 0;
    if (destination_open()) return play_pan(direction);
    return play_map_scroll(direction);
}

/* 18829 scroll_map_north, 18824 scroll_map_east, 1882E scroll_map_south
   and 1881F scroll_map_west load their step (145E..146A) into SI. */
int scroll_map_north(uint8_t buttons) { return scroll_map(buttons,0); }
int scroll_map_east(uint8_t buttons) { return scroll_map(buttons,1); }
int scroll_map_south(uint8_t buttons) { return scroll_map(buttons,2); }
int scroll_map_west(uint8_t buttons) { return scroll_map(buttons,3); }

/* 15B05. The dispatch inset recentres on the detail map (1541F). The
   strategy map centres on the player (15B5D) and 15B10 is 17B36 and
   [46ED]=15A9A, ending at 15575 while the inset is open. */
int recenter_active_map(uint8_t buttons)
{
    (void)buttons;
    if (destination_open()) return play_pan(4); /* 15B10 [46ED], the picker */
    if (test_dispatch_overview())                 /* 15B05 */
        return center_overview_on_detail_map(page,palette) ? 1 : -1; /* 15B0A jmp 1541F */
    center_map_on_player();                       /* 15B0D */
    return reset_and_redraw_panned_map();         /* 15B10 */
}

/* 15B1E find_prospector_troop, a row handler of 20F2. 1955 becomes 3,
   the troop 186CC contacts first; 15B23..15B2D centre on the prospector
   troop 08E0 and 15B30 is 15B10 (17B36 and [46ED]). With the troop in
   reach (1176 above 1, or 08E0 not hidden, 40h, and at Paul's location
   114E) and the inset closed (46EB bit 6), 15B52 jumps to 186CC. */
int find_prospector_troop(uint8_t buttons)
{
    (void)buttons;
    ui.summary_troop=3;              /* 15B1E */
    const Troop *si=&world.troops[2];      /* 15B23 */
    map_prospectors();                     /* 15B26..15B2D */
    if (reset_and_redraw_panned_map()<0) return -1; /* 15B30 sub_15B10 */
    if (world.telepathy_range<=1 &&
        ((si->task&0x40) || si->location!=world.location)) return 1;
    if (dispatch_open()) return 1;     /* 15B4A 46EB bit 6 */
    return map_troop_contact(3) ? begin_report(3) : 1; /* 15B52 186CC */
}

/* 1186B, the handler word of 20F2's return row and of the location
   command 220C (98h). The panel dip and the dissolve that DOS draws
   at 11898 draw_with_transition are hud_view's. */
int return_to_game_view(uint8_t buttons)
{
    (void)buttons;
    /* Both ways dissolve: 11898 into the location, 15A2D
       draw_with_transition into the map. */
    hud_view_capture(page,palette,world.panel_frame);
    if (!enter_game_view()) {
        hud_view_cancel();
        return -1;
    }
    hud_view_begin(page,palette);
    return 1;
}

/* 15ADF leave_strategy_map, reached from 1187A and 1B8C9. 17B36 ends a
   report's orders and closes the popup and the summary, then 46EB (the
   overview) and 46F3 (orders from a sietch) go. map_leave_strategy_map
   is the rest: the marker list (3CBE, A5C0), the panel slots (DBE0,
   DBE2), the selected troop 1954, the draw order 2786 and the marker
   timer 16B34. */
static void leave_strategy_map(void)
{
    dismiss_map_panels();          /* 15ADF sub_17B36 */
    overlay=0;
    session.display_flags=0;       /* 15AE4 46EB */
    session.local_orders=0;        /* 15AE7 46F3 */
    map_leave_strategy_map();      /* 15AEA..15B02 */
}

/* 1B8C6 open_globe_screen, the handler [di+0C] of the globe item 1AE6,
   which 1D792 enables (1C66: flags C0h, sprite 0Dh) on the strategy map
   only. 1B8CC load_globe_data starts the globe at 197C/197E and 1B8DB
   draws it through 1B827, whose 1B83B installs the globe commands;
   play_globe is that part. Then 1B8E1 installs the record 2562. AL is
   not tested. */
int open_globe_screen(uint8_t buttons)
{
    (void)buttons;
    unwind_menus_without_transition(); /* 1B8C6 */
    leave_strategy_map();              /* 1B8C9 */
    int result=draw_map_transition(0,compose_globe,page,palette,wait_irq); /* 1B8DB */
    if (result>0) poll_pending_music(); /* 1B8DE */
    set_input_handlers(INPUT_GLOBE);   /* 1B8E1 */
    return result;
}

/* The handler [di+0C] of the panel item at X,Y as 1D93E calls it with
   the left button held (game_event_loop). Only for the tests: the
   window runs the whole pass. 0 when nothing ran. */
int play_panel_press(int x,int y)
{
    if (!play_on_map() && !dispatch_open() && !play_reporting()) return 0;
    uint16_t handler=hud_control_handler(x,y);
    if (!handler) return 0;
    int result=call_near(handler,1);
    return result==DISPATCH_UNPORTED ? 0 : result==DISPATCH_REDRAW ? 1 : result;
}

/* 14658 and 146B5. The map starts with a prompt, before any course
   has been selected. Hover labels replace only its seven scanlines. */
static char destination_prompt[96], destination_label[160];
/* Port: DBDE before 1439F, kept separate from the panned picker. */
static uint8_t picker_scene[320*200];
static unsigned picker_palette[256];

static void save_picker_scene(void)
{
    memcpy(picker_scene,page,sizeof picker_scene);
    memcpy(picker_palette,palette,sizeof picker_palette);
}
static int start_travel(int from_map);
static unsigned prompt_time;
static int prompt_chars, hovering;

/* 1469B. Removing 146B5 also resets its string cursor. Port:
   play_destination_tick drives the text from window milliseconds. */
static void stop_destination_prompt(void)
{
    prompt_time=0;
    prompt_chars=0;
}

static void cockpit_label(const char *s, uint8_t ink)
{
    /* 145F4 and 1467C test 473E: the cockpit sets the text at 26h on
       paper 20h, the worm's desert at 22h on F5h. */
    int cockpit=session.cockpit_picker;
    int top=cockpit ? 38 : 34;
    for (int y=top;y<top+7;++y) memset(page+320*y+85,cockpit ? 32 : 245,152);
    text_small(page,85,top,ink,s);
}

/* The destination picker: 1430E's 212E with the close 4415 and 14311's
   record 1AC8, over the room, the map or the suspended flight. 1450E
   (play_choose_destination) runs inside it. */
int destination_open(void)
{
    return play_input_record()==INPUT_DESTINATION &&
           menu_stack_holds_close(CLOSE_DESTINATION);
}

int play_destination_tick(unsigned elapsed)
{
    if (!destination_open()) return 0;
    int changed=flight_blink(page,elapsed);
    if (hovering || !destination_prompt[prompt_chars]) return changed;
    prompt_time+=elapsed;
    if (prompt_time<120) return changed;
    {
        prompt_time%=120; /* 1D9D2 runs 146B5 once per pass. */
        while (destination_prompt[prompt_chars] == ' ') ++prompt_chars;
        if (destination_prompt[prompt_chars]) ++prompt_chars;
    }
    char next=destination_prompt[prompt_chars];
    destination_prompt[prompt_chars]=0;
    cockpit_label(destination_prompt,97);
    destination_prompt[prompt_chars]=next;
    return 1;
}

/* 14586, the move and drag handler of 1AC8. Known sites take precedence
   over the desert under a marker; the label is drawn only when it
   changes (the xchg with 46FC). */
int play_destination_hover(int x,int y)
{
    if (!destination_open()) return 0;
    int id=flight_pick(x,y);
    char label[160], kind[40], region[48], name[48];
    if (id) {
        const Site *site=&world.sites[id-1];
        int type=site->type<32 ? 68 : site->type==33 ? 70 :
                 site->type<40 || site->type>=48 ? 69 : 71;
        if (!text_read(0,type,0,kind,sizeof kind) ||
            !text_read(0,site->region,0,region,sizeof region) ||
            !text_read(0,12+site->name,0,name,sizeof name)) return 0;
        /* 14636 prints command 68..71 directly before the region.
           Each language bank supplies its own separator. */
        snprintf(label,sizeof label,"%s%s%c%s",kind,region,site->name<3 ? ' ' : '-',name);
    } else {
        int angle=flight_heading(x,y);
        if (angle<0) {
            if (hovering) {
                hovering=0;
                stop_destination_prompt();
                cockpit_label("",97);
                return DISPATCH_REDRAW;
            }
            return 0;
        }
        if (!text_read(0,164,0,label,sizeof label)) return 0;
        if (angle<256 && ((angle+3)&31)<6 && text_read(0,218+((angle+3)&255)/32,0,name,sizeof name))
            snprintf(label+strlen(label),sizeof label-strlen(label)," %s",name);
    }
    if (hovering && !strcmp(destination_label,label)) return 0;
    stop_destination_prompt();
    hovering=1;
    strcpy(destination_label,label);
    cockpit_label(destination_label,254);
    return DISPATCH_REDRAW;
}

static int destination_controls(void)
{
    session.display_flags=1;                      /* 14323 */
    session.map_redraw=0x4377;                    /* 14346 */
    if (!hud_draw(page,palette,0,0) || !hud_destination(page,palette)) return -1;
    refresh_command_menu(); /* 212E, Cancel */
    hovering=0;
    stop_destination_prompt();
    cockpit_label("",97);
    return 1;
}

/* Port: 1D815 runs continuously in DOS. The window yields to the
   blocking sequences and their input waits between passes. */
int play_routes_input(int closing_action)
{
    if (session.scripted_scene)
        return !book_open() && !options_open() &&
               !closing_action;
    uint16_t record=play_input_record();
    /* The rows of [2220] that 16A80 installed with no scene active:
       1D445 runs Continue (A2h) 11707, which finds the FFh that 477A was
       left on and runs 11736, and What? (95h) 19ED5. The credits keep
       their own presses. */
    uint16_t top=get_active_menu_table();
    if ((top==MENU_SCENE || top==MENU_SCENE_DIALOGUE) && !finale_running() &&
        (record==INPUT_IDLE || record==INPUT_MAP || record==INPUT_INSET))
        return !closing_action;
    if (record==INPUT_PLAN) return play_in_room();
    if (record==INPUT_GLOBE) return globe_open();
    if (record==INPUT_DESTINATION) return destination_open();
    if (record==INPUT_MIXER) return options_open();
    if (record==INPUT_IDLE) {
        /* A local speaker's lines and choice under 1F7E and 1FFE. */
        uint16_t table=top;
        int conversation=play_speaking() && !play_transmitting() &&
            !message_active() && (table==MENU_CONVERSATION || table==MENU_CHOICE);
        /* The book's 2032 and panel 1E1A. */
        int book=book_shown() && table==MENU_BOOK;
        /* The senders' 1FC2 and an open transmission's 1FF2. */
        int senders=transmissions_open() && !transmission_busy() &&
            table==MENU_TRANSMISSION_LIST;
        int reading=play_speaking() && play_transmitting() &&
            table==MENU_TRANSMISSION;
        /* The palace mirror's 20C2 (10EFF) and its exit menu 20B6. */
        int mirror=mirror_open() && (table==MENU_MIRROR || table==MENU_EXIT ||
                                         table==MENU_SAVE || table==MENU_LOAD);
        /* The flight's 1F0E (12FD7), panel 1D72 and viewport 1BFE. */
        int flight=(world.flight&3) && table==MENU_ROOM;
        /* A flight remark's 1F92 or 1F9E (13633, 1365F). */
        int warning=play_flight_remark();
        /* The obituary's 20A2 (10E2D), its exit menu 20B6 and the load
           slots 208A. */
        int defeat=defeat_open() && (table==MENU_DEFEAT || table==MENU_EXIT ||
                                       table==MENU_LOAD);
        return (play_in_room() || (play_actor_menu() && !play_reporting()) || conversation || book ||
                flight || warning || senders || reading || mirror || defeat) &&
            !closing_action;
    }
    if (record!=INPUT_MAP && record!=INPUT_INSET) return 0;
    return play_on_map() || dispatch_open() ||
           (play_reporting() && !play_speaking());
}

/* 14709 sets the low bits of 11C9 on departure. 142F5 and 142AA
   only select a transport. 14FB0 clears the flight before the final
   approach, which still owns the display until 12E52 completes. */
int play_in_flight(void)
{
    return flight_phase!=CRUISING ||
           ((world.flight&3) && !play_sequence() &&
            (play_input_record()==INPUT_IDLE || play_input_record()==INPUT_DESTINATION));
}

/* A flight remark: 1355C or 13579 (13633) put 1F92 or 1F9E up over the
   flight's 1F0E, or 1365F 1F9E without a companion; 1D2FD shows 1F0E
   again when it closes. */
int play_flight_remark(void)
{
    uint16_t table=get_active_menu_table();
    return (world.flight&3) && play_input_record()==INPUT_IDLE &&
           (table==MENU_SIGHTING || table==MENU_DANGER);
}

/* A farewell: the 1F7E that 140D5's line put up (start_travel) over the
   launch, until 12EB2 closes it (end_launch). */
int play_farewell(void)
{
    return (world.flight&3) && play_input_record()==INPUT_IDLE && speaker>=0 &&
           get_active_menu_table()==MENU_CONVERSATION;
}

/* The flight view with no remark over it. */
int flying(void)
{
    return play_in_flight() && !play_flight_remark() && !destination_open();
}

/* 142D9. The shortcut on 20F2 moves the party to the entrance
   while 46EB is still negative. 1186B leaves the map before 142E9.
   The exit of the same name on 1F0E enters 142E9 directly. */
int take_ornithopter(void)
{
    if (actors_relocate(((unsigned)world.type<<8)|1,
                        ((unsigned)world.site<<8)|world.mode)<0) return -1;
    if (return_to_game_view(0)<0) return -1;          /* 142E6 */
    while (hud_view_frame(NULL)) {
        wait_irq();
        hud_view_advance(5);
    }
    return play_destination();
}

int play_destination(void)
{
    if (destination_open()) return 0; /* Port guard. */
    if (flight_phase!=CRUISING) return 0;
    int airborne=world.flight&3;
    if (!airborne && !travel_available()) return 0;
    save_picker_scene(); /* Port: DBDE, 1C412 or 1C474. */
    uint8_t flight=world.flight;
    if (!airborne) {
        erase_current_portrait();                    /* 142E9 */
        update_outdoor_sky();                        /* 142EC */
        /* 142F5..142FF, before the picker draws at 14317. */
        session.cockpit_picker=1;
        world.flight=4;
        session_tail.flight_film=2;
        clear_flight_trail();                        /* 14308 */
    } else {
        portrait_close();                            /* 1497A */
        session.flight_map=1;                        /* 14980 */
    }
    if (!text_read(0,87,0,destination_prompt,sizeof destination_prompt) ||
        !flight_panel(page,palette,FLIGHT_SELECT)) {
        world.flight=flight; /* Port guard. */
        return 0;
    }
    if (play_flight_remark()) {
        world.event=session.reaction=0;
    }
    selected_site=airborne ? travel_destination() : world.site;
    world.current_view=1;
    heading=0;
    show_command_menu(MENU_INSET,CLOSE_DESTINATION); /* 1430E */
    set_input_handlers(INPUT_DESTINATION);           /* 14311 */
    suspend_flight_view();                           /* 14317 */
    /* 14334 in open_destination_picker. */
    set_cursor_rectangle(&destination_bounds);
    return destination_controls();
}

/* The window's side of the loops that DOS runs without game_event_loop. */

void play_set_waits(const PlayWaits *platform)
{
    waits=platform;
}

const PlayWaits *play_get_waits(void)
{
    return waits;
}

/* 1ABA3 */
int play_voice_streaming(void)
{
    return waits && waits->voice_active && waits->voice_active();
}

/* 1AB15 */
void play_effect(unsigned id)
{
    if (waits && waits->effect) waits->effect(id);
}

/* 1E393 and 1E3A5: spin until IRQ 0 moves CE7A. The window paints and
   drops input meanwhile; with no window the tick is simulated. */
void wait_irq(void)
{
    uint16_t start=(uint16_t)runtime.ticks;
    if (waits && waits->tick) waits->tick();
    else time_interrupt(1,1);
    if ((uint16_t)runtime.ticks==start) ++runtime.ticks; /* Port guard: paused IRQ. */
}

/* 1E387 wait_ticks. */
void wait_ticks(unsigned ticks)
{
    uint16_t cx=(uint16_t)ticks;                    /* 1E38B JCXZ */
    while (cx--) wait_irq();
}

/* 1DE4E clear_pending_key. Port: discard any click buffered while
   the window was presenting the preceding transition. */
void clear_pending_key(void)
{
    runtime.scan_code=0;
    if (waits && waits->skip_input) waits->skip_input();
}

/* 1DE54 consume_escape_key. Leave any other make code for 1DD6B. */
int consume_escape_key(void)
{
    runtime.escape_key=0;
    if (runtime.scan_code!=1) return 0;
    runtime.escape_key=1;
    clear_pending_key();                             /* 1DE65 */
    return 1;
}

/* Port: tell the host which blocking waits poll the keyboard and
   which accept only the pause key. Save the mode across nested calls. */
static int input_wait;
int play_input_wait(void)
{
    return input_wait;
}

int play_set_input_wait(int mode)
{
    int previous=input_wait;
    input_wait=mode;
    return previous;
}

/* 1DD63 check_skip_input. 1DE7B pauses while CE80 is set; a Book film
   clears it at 1B205. The device hook reports new mouse and joystick
   presses in the order of 1DD72 and 1DD89. */
int check_skip_input(void)
{
    pause_game();                                    /* 1DD63 1DE7B */
    if (consume_escape_key()) return 1;              /* 1DD66 */
    if (runtime.scan_code) return 1;                 /* 1DD6B */
    if (waits && waits->skip_input && waits->skip_input()) return 1;
    world.combat_cycle=random_word();               /* 1DDA0 */
    dispatch_timed_callbacks();                     /* 1DDA6 */
    return 0;
}

/* 1DDB0 wait_for_ticks_or_input. The terminating poll is the one
   after CX reaches zero. A late tick subtracts the full CE7A delta. */
int wait_for_ticks_or_input(unsigned ticks)
{
    int mode=input_wait;
    input_wait=WAIT_SKIP;
    runtime.scan_code=0;
    if (!ui.opening) clear_command_hover();
    uint16_t left=(uint16_t)ticks;
    int skip;
    do {
        uint16_t before=(uint16_t)runtime.ticks;
        skip=check_skip_input();
        if (skip) break;
        if (before==(uint16_t)runtime.ticks) wait_irq();
        uint16_t delta=(uint16_t)(runtime.ticks-before);
        if (delta>left) break;
        left=(uint16_t)(left-delta);
    } while (1);
    clear_pending_key();                              /* 1DDE8 */
    input_wait=mode;
    return skip;
}

/* 1E353 call_with_minimum_delay: BP, then until AX ticks have passed
   since the call. With 227D set each pass polls 1DD63 and a skip ends
   the wait (0, carry); the port waits one tick between passes. */
int call_with_minimum_delay(void (*bp)(void),unsigned ticks)
{
    uint16_t start=(uint16_t)runtime.ticks;         /* 1E354 */
    uint16_t delay=(uint16_t)ticks;                 /* 1E353 AX */
    bp();                                           /* 1E358 */
    int mode=input_wait;
    for (;;) {
        input_wait=ui.opening ? WAIT_SKIP : WAIT_PAUSE;
        if (ui.opening) {                     /* 1E35C */
            if (check_skip_input()) { input_wait=mode; return 0; } /* 1E36A */
        }
        if ((uint16_t)((uint16_t)runtime.ticks-start)>=delay) break; /* 1E37B */
        wait_irq();
    }
    input_wait=mode;
    return 1;
}

/* 1E3A0 wait_ticks_with_updates: 1D9D2 after each tick. The picker's
   marker blink is the port's (play_destination_tick). */
static void wait_ticks_with_updates(unsigned ticks)
{
    uint16_t cx=(uint16_t)ticks; /* 1E3B4 LOOP, no initial JCXZ */
    do {
        wait_irq();                                 /* 1E3A2..1E3A9 */
        dispatch_timed_callbacks();                 /* 1E3AE */
        flight_blink(page,5);
    } while (--cx);
}

/* 1ABD5 wait_for_voice. Only 1A7C2 runs in this loop, without
   dispatching other timed callbacks. Port: yield to IRQ 0 between
   polls when another lip cue is still pending. */
void wait_for_voice(void)
{
    while (test_voice_active()) {
        update_dialogue_voice();                        /* 1ABD2 */
        if (test_voice_active()) wait_irq();
    }
}

/* 1AB45 play_special_voice, with 1AB45's test_voice_device. */
void play_special_voice(unsigned id)
{
    if (waits && waits->special_voice) waits->special_voice(id);
}

/* 1AC14 stop_digital_audio, then 1ADED restoring the music level. */
void stop_digital_audio(void)
{
    if (waits && waits->stop_voice) waits->stop_voice();
}

/* 1ABA9 wait_special_voice: until the voice ends, 1000 ticks at most. */
void wait_special_voice(void)
{
    if (!mixer_has_voice() || !waits || !waits->voice_active) return;     /* 1ABA9 test_voice_device */
    uint16_t start=(uint16_t)runtime.ticks;         /* 1ABAE */
    while (waits->voice_active() &&                 /* 1ABB6 is_voice_active */
           (uint16_t)((uint16_t)runtime.ticks-start)<1000)
        wait_irq();
    clear_voice_active();                              /* 1ABC6 */
}

/* 1456C destination_voice_id. No site is DI FFFFh, giving 2BBh. The
   word region, name less one gives AL (region-1)<<4 | name and AH 0. */
static unsigned destination_voice_id(int site)
{
    if (!site) return 0x2bb;                                    /* 14571 */
    const Site *target=&world.sites[site-1];
    uint16_t ax=(uint16_t)((target->region|target->name<<8)-1); /* 14575 */
    return 0x2bcu+(uint8_t)((ax&255)<<4|ax>>8);                 /* 1457E */
}

/* 1181E. COMPACT carries CE66 through the loop: only 11803 sets
   it, and 11819 clears it on return. */
static int rewind_panel(int compact)
{
    while (world.panel_frame) {
        if (!hud_panel_pose(page,world.panel_frame-1,compact)) return -1;
        wait_ticks(8);                                            /* 1182F */
    }
    return 1;
}

int rewind_panel_animation(void)
{
    return rewind_panel(0);
}

/* 11803 from 19FEC, before preparing the dialogue backdrop. */
int retract_panel_over_saved_strip(void)
{
    if (ui.captions || !world.panel_frame) return 1;
    return rewind_panel(1);
}

/* 1450E. Leave the aircraft at its origin while the name is spoken:
   nine 20-tick flashes separated by ten-tick gaps, in a loop of its own
   (no game_event_loop, so no input). */
int play_choose_destination(int x,int y)
{
    if (!destination_open()) return 0;
    int site=flight_pick(x,y);                          /* 14517 */
    if (!(world.flight&3) && world.mode==128 && site==world.site) return 0;
    int course=site ? 0 : flight_course(x,y);
    if (course<0) return 0;
    play_destination_hover(x,y);
    selected_site=site;
    heading=course;
    play_special_voice(destination_voice_id(site));     /* 14537, 1453A */
    for (unsigned n=0;n<9;++n) {                        /* 1453E */
        wait_ticks_with_updates(0x14);                  /* 14546 */
        cockpit_label("",254);                          /* 1454C */
        wait_ticks_with_updates(0x0a);                  /* 14553 */
        cockpit_label(destination_label,254);           /* 14556 */
    }
    wait_special_voice();                               /* 1455E */
    session.aircraft_animation=0x80;                    /* 14564 */
    /* 14569 start_world_travel. */
    if (world.flight&3) {
        if (!travel_redirect(selected_site,heading)) return -1;
        return play_continue_flight();
    }
    if (world.flight==8) {
        if (travel_ride_course(selected_site,heading)) return start_travel(play_on_map());
    } else if (selected_site ? play_depart(selected_site) : play_explore(heading)) return 1;
    return play_room() ? 1 : -1;
}

int play_pan(int direction)
{
    if (!destination_open() || !flight_pan(page,palette,direction)) return 0;
    return destination_controls();
}

/* Port: enhancement, map_zoom_win.c. The picker's centre moved as
   flight_pan's arrows move it, and redrawn as play_pan redraws. */
int play_destination_recentre(uint16_t lon,int lat)
{
    if (!destination_open()) return 0;
    if (!flight_wide_recentre(page,palette,lon,lat)) return -1;
    return destination_controls();
}

/* 14285. Load the VER directory and sheet before entering 14305. */
static int prepare_worm_transport(void)
{
    if (!prepare_worm()) return 0;
    session_tail.flight_film=1;
    session.cockpit_picker=0;
    world.flight=8;
    return 1;
}

/* 142D1 call_sandworm, the handler of row 168 (2214): 142D4
   prepare_worm_transport, then open_destination_picker. 12EFB disables
   the row before stage 4Fh and 1D445 ignores a disabled row, so 142D1
   has no test of its own. */
int play_worm(void)
{
    erase_current_portrait(); /* 142D1 */
    if (!text_read(0,87,0,destination_prompt,sizeof destination_prompt)) return 0;
    if (!prepare_worm_transport()) return -1; /* 142D4 */
    save_picker_scene();
    clear_flight_trail();                    /* 142D7 jumps to 14305 */
    if (!flight_panel(page,palette,FLIGHT_SELECT)) {
        world.flight=0;
        return -1;
    }
    selected_site=0;
    heading=0;
    /* 14300 falls into open_destination_picker. */
    show_command_menu(MENU_INSET,CLOSE_DESTINATION); /* 1430E */
    set_input_handlers(INPUT_DESTINATION);           /* 14311 */
    suspend_flight_view();                           /* 14317 */
    set_cursor_rectangle(&destination_bounds);
    return destination_controls();
}

/* The exterior animation, HNM frames and movement have different clocks. */
static unsigned launch_ms, cruise_ms;
static uint16_t film_tick;
static int lifting;
static DialogueLine arrival;

/* 1CA1B restarts the film at frame zero. The timer at 14F27
   still measures movement from the previous world step. */
static void restart_film_clock(void)
{
    film_tick=(uint16_t)runtime.ticks;
    flight_restart_film(cruise_ms);
}

/* 1497A, 1443B and 1472E. Resume the suspended flight on either
   Cancel or confirmation, without replaying takeoff or resetting time. */
static int continue_flight(int install)
{
    if (!(world.flight&3)) return 0;
    /* 1AC8 is still the record once 1D2E2 has popped 212E for 4415. */
    if (play_input_record()==INPUT_DESTINATION || world.flight_panel_lock || !flying()) {
        /* 14426 and 14447 in close_destination_picker. */
        session.display_flags=0;                /* 14417 */
        clear_cursor_rectangle();
        reset_input_handlers();
        restart_film_clock();
        flight_resume();
        enable_outdoor_sky();                        /* 13809 */
    }
    selected_site=travel_destination();
    if (install) install_flight_commands();
    if (!flight_draw(page,palette,cruise_ms)) return -1;
    clear_flight_panel_lock();                         /* 14AC4 */
    if (lifting && !location_launch(page,palette,session.aircraft_pose)) return -1;
    return 1;
}

/* 14715. A completed choice reaches 1D2EA without Cancel's slide.
   Restore the picker background before 14745 rewinds the panel. */
int prepare_transport_view(void)
{
    if (waits && waits->scene_music) waits->scene_music();
    if (world.battle) {
        world.battle=0;
        battle_close();
    }
    if (!destination_open()) return 1;
    restore_parent_menu();                             /* 1D2FD */
    session.display_flags=0;                           /* 14417 */
    clear_cursor_rectangle();
    stop_destination_prompt();
    hovering=0;
    if (world.mode==128 && session.cockpit_picker) {
        memcpy(palette,picker_palette,sizeof picker_palette);
        enable_outdoor_sky();
        if (!present_view_rect(page,picker_scene)) return 0;
    } else if (world.flight==10 && !session.flight_updates) {
        static const PanelBounds desert={77,33,245,138};
        if (!present_screen_rectangle(page,picker_scene,&desert)) return 0;
    }
    reset_input_handlers();                            /* 14447 */
    return 1;
}

/* 14ABE resume_flight_view: 137F4 (137F9 14988 and 137FC 14A5A close
   the map inset, 13802 1CA1B restarts the film, 13809 1388D the sky),
   14AC1 1C4DD presents the view and 14AC4 clears the panel lock. */
static int resume_flight_view(void)
{
    flight_resume();                                   /* 137F4 */
    restart_film_clock();                              /* 13802 1CA1B */
    enable_outdoor_sky();                              /* 13809 1388D */
    if (!flight_draw(page,palette,cruise_ms)) return -1; /* 14AC1 1C4DD */
    clear_flight_panel_lock();                         /* 14AC4 */
    return 1;
}

/* 143E3 restore_destination_background. The cockpit (473E) outside
   (6 is 80h) redraws the sky and 1470 from DBDE; elsewhere it resumes the
   view. The worm picker resumes a playing film (DBEA) or restores 14AC.
   Port: DBEA counts queued HNM blocks, which only the flight film has,
   and picker_scene/picker_palette stand for DBDE and its colours. */
static int restore_destination_background(void)
{
    static const PanelBounds desert={77,33,245,138};  /* 14AC */
    if (session.cockpit_picker) {                      /* 143E3 */
        if (world.mode!=128) return resume_flight_view(); /* 143FC 1440F */
        memcpy(palette,picker_palette,sizeof picker_palette);
        enable_outdoor_sky();                          /* 14403 1388D */
        return present_view_rect(page,picker_scene) ? 1 : -1; /* 14406 1C43E, 14409 1C4DD */
    }
    if (world.flight&3) return resume_flight_view();   /* 143EA DBEA, 1440F */
    memcpy(palette,picker_palette,sizeof picker_palette);
    return present_screen_rectangle(page,picker_scene,&desert) ? 1 : -1; /* 143F1 1C446 1C4F0 */
}

/* 14415 close_destination_picker, the close handler of the picker's
   menu. Nothing happens unless 46EB is up. Without a destination (11C5)
   the party is on foot again; 1D717 then draws the panel 11C9 selects. */
int close_destination_picker(void)
{
    uint8_t open=session.display_flags;                /* 14415 */
    session.display_flags=0;                           /* 14417 */
    if (!open) return 0;                               /* 1441D */
    clear_cursor_rectangle();                          /* 14426 1DAA3 */
    hovering=0;
    stop_destination_prompt();                         /* 1442C 1DA5F, 1442F 1469B */
    int result=restore_destination_background();       /* 14435 143E3 */
    if (result<0) return result;
    if (!world.travel_destination) world.flight=0;     /* 1443B */
    reset_input_handlers();                            /* 14447 1D95B */
    if (world.flight&3) {
        /* 1444A 1D717 1D72 and 1444D 12FFB. Port: 12EB2 rebuilds the 1F0E
           rows that 1D2E2 restored, and 1D397 draws them. */
        selected_site=travel_destination();
        install_flight_commands();
        refresh_command_menu();
    } else {
        if (!hud_draw(page,palette,play_exits(),world.room)) return -1; /* 1444A 1D717 */
        refresh_command_menu();                        /* 1444D 12FFB */
    }
    if ((int8_t)session.flight_map>0) flight_resume(); /* 14450 149D4 */
    clear_flight_panel_lock();                         /* 1445A 14AC4 */
    if (lifting && !location_launch(page,palette,session.aircraft_pose)) return -1;
    return 1;
}

int play_continue_flight(void)
{
    return continue_flight(1);
}

/* 14AB8 enable_flight_updates, called at 14779 after the first step. */
static void enable_flight_updates(void)
{
    session.flight_updates=0xff;
}

/* 14760..14792, the end of 1474B once 14795 has played the launch:
   14760 advance_travel_step, then 12DBF's 12EB2 prepare_location_panel,
   whose 12EF2 set_command_menu(1F0E) closes a farewell's 1F7E (level FCh
   under FFh) through its close handler 197CF, and 14779
   enable_flight_updates. */
/* 12DBF enter_location in flight, from 14776: 12DC7 clears 47A4, 12DCD
   runs 12EB2 through C097, 12E13 137B2 closes the portrait (198E6) and
   137DF sets 47A4 bit 0; 11C9 is a flight, so 137F4 resumes the view:
   137F9 14988 (recentre on the stepped position), 13802 1CA1B restarts
   the film and 13809 1388D the sky. 147D3 cleared 4732, so 12DFB skips
   1488A. Port: 12D74's SAL cache and 14A5A's inset copy stay in flight.c. */
static void enter_flight_location(void)
{
    session.room_flags=0;                            /* 12DC7 */
    install_flight_commands();                       /* 12DCD C097 12EB2 */
    portrait_close();                                /* 12E13 137B2 198E6 */
    session.room_flags|=1;                           /* 137DF */
    flight_resume();                                 /* 137F4 137F9 14988 */
    restart_film_clock();                            /* 13802 1CA1B */
    enable_outdoor_sky();                            /* 13809 1388D */
}

static int end_launch(void)
{
    lifting=0;
    if (!session.flight_progress && !travel_launch_step()) return 0; /* 14760 */
    /* 1476F skips 12DBF on the strategy map. Only a worm then
       reaches 12EB2 through 1478F. */
    if (!(world.current_view&128)) enter_flight_location(); /* 14776 12DBF */
    enable_flight_updates();                                /* 14779 */
    if ((world.current_view&128) && (world.flight&3)!=1) install_flight_commands(); /* 1478F */
    return 1;
}

/* 147FB animate_ornithopter_poses, CL=1. Pose zero is already up.
   Port: accumulate the remainder of 1E353's 20 ticks across window
   messages. A late message may present just the last page, but every
   intervening pose still steps the sky and releases the sound in order. */
static int animate_ornithopter_poses(unsigned elapsed)
{
    while (elapsed>=LAUNCH_FRAME_MS-launch_ms) {
        elapsed-=LAUNCH_FRAME_MS-launch_ms;
        launch_ms=0;
        ++session.aircraft_pose;                       /* 14804 */
        if (session.aircraft_pose==26 && waits && waits->release_takeoff)
            waits->release_takeoff();                  /* 14813 */
        poll_pending_music();                         /* 14816 */
        if (session.aircraft_pose>=33) return end_launch() ? 1 : -1; /* 14819 */
        if (session.aircraft_pose==13 && waits && waits->release_takeoff)
            waits->release_takeoff();                  /* 1483C */
        if (!location_launch(page,palette,session.aircraft_pose)) return -1;
    }
    launch_ms+=elapsed;
    return 0;
}

/* 14795 start_transport_departure and the tail of 1474B. The port plays
   147CE's 33 poses on the flight clock (play_flight_tick). */
int play_launch(void)
{
    launch_ms=cruise_ms=0;
    film_tick=(uint16_t)runtime.ticks;
    flight_phase=CRUISING;
    lifting=0;
    if (!(world.current_view&128) && (world.flight&3)==1) {
        flight_preload();                              /* 147CE */
        lifting=session.aircraft_animation&0x80;       /* 147D3..147D9 */
        session.aircraft_animation=0;
        if (lifting && rewind_panel_animation()<0) return -1; /* 147DB */
    }
    if (!lifting && !end_launch()) return -1;
    if (world.current_view&128) return 1;
    if (!flight_draw(page,palette,0)) return -1;
    if (lifting && !location_launch(page,palette,0)) return -1;
    return 1;
}

/* 1474B after 14426/14447 close_destination_picker. 140D5
   dismiss_travel_companions ran in takeoff: its event 7 reached 13520,
   whose 196F1 scan presented a companion's line (1A0B9
   present_actor_portrait, 1A0D3 start_dialogue_voice) and 135A6
   begin_dialogue put 1F7E up (193DF clears 47B6, so later sections are
   not shown), slid in by 135A9 1D280. 14795 then plays the launch or the
   worm film at once; nothing waits for the line, which 12EB2 closes at
   the end (end_launch). */
static int start_travel(int from_map)
{
    int map=from_map || (session.display_flags&0x80);      /* 46EB */
    clear_cursor_rectangle();
    if (!map) reset_input_handlers();
    world.current_view=map ? 255 : 1;
    if (travel_take_departure(&line)) {
        speaker=(int)line.actor;                 /* 196F1 47C4 */
        reaction_only=0;
        section=0;
        if (!map) {                              /* 1A0AA */
            if (show_line()<0) return -1;
            if (waits && waits->departure_voice) waits->departure_voice(1);
        }
        /* 135A6 193DF put 1F7E up and 135A9 1D280 queued its slide in
           the event scan (actors_depart's show_reaction_menu). */
        menu_motion_capture(page);
        if (play_menu_transition()) {
            menu_motion_begin(page,0);
            for (unsigned ms=0;ms<MENU_MOTION_MS;ms+=5) {
                wait_irq();
                menu_motion_advance(5);
                if (!map && ms>=MENU_SIDE_MS && ms<MENU_MOTION_MS-MENU_SIDE_MS)
                    update_dialogue_voice();     /* 1D2A5, not the timer list */
            }
        } else menu_motion_cancel();
        /* 140DD follows the whole event scan, including 1978E in
           the deferred farewell portrait above. */
        clear_flight_panel_lock();
    }
    if (map || world.flight!=10) return play_launch(); /* 14795 */
    erase_caption_and_portrait(page);             /* 147A0, 19B8B */
    clear_pending_key();                          /* 147A3 */
    if (waits && waits->departure_voice) waits->departure_voice(0);
    show_plain_talk_command();
    return event_worm();
}

int play_explore(int bearing)
{
    if ((!play_in_room() && !destination_open() && !play_on_map()) ||
        !travel_explore(bearing)) return 0;
    selected_site=travel_destination();
    return start_travel(play_on_map());
}

/* 1456C for the course flown. A cockpit marker is a departure command.
   The spoken name uses the region and suffix, not the map index. */
unsigned play_destination_voice(void)
{
    int id=travel_destination();
    if (world.exploration) return 0x2bb;
    return id ? destination_voice_id(id) : 0;
}

int play_depart(int site)
{
    if (!play_on_map() && !destination_open()) return 0;
    if (!travel_begin(site)) return 0;
    selected_site=site;
    return start_travel(play_on_map());
}

int play_fly(void)
{
    if (!play_on_map()) return 0;
    if ((!selected_site || selected_site==world.site) && travel_available()) return take_ornithopter();
    /* Port shortcut for the 150DB popup command, with its stores. */
    session_tail.flight_film=2;
    session.cockpit_picker=1;
    /* 1510E has already left the map before 15116 jumps to 14703. */
    if (!enter_game_view()) return -1;           /* 1510E */
    world.flight=4;                               /* 15112 */
    if (!travel_begin(selected_site)) { world.flight=0; return 0; }
    return start_travel(0);
}

/* 14FFB, the handler of Skip 21FC. */
int play_skip_flight(void)
{
    if (!flying() || !world.flight || (menu[0]&COMMAND_DISABLED)) return 0;
    if (lifting) return 0; /* 14776 installs Skip only after 1E353. */
    ui.viewport.flags=0;
    close_flight_film(); /* 15001 */
    int result=0;
    for (int i=0;i<200 && !result;++i) result=play_flight_step();
    return result;
}

int play_flight_command(unsigned command)
{
    if (!flying() || !world.flight) return 0;
    switch (command) {
    case 88: return play_change_destination();
    case 169: return flight_skip_enabled() ? play_skip_flight() : 0;
    }
    return 0;
}

/* 150A5 back_to_start_point, the handler of 2200 (ACh). 150A2 before
   it closes the menu at 1D2E2, but nothing enters there. Port: 1CA1B
   draws the restarted frame into DBDA; the port composes the flight
   page from it. */
int play_back_to_start(void)
{
    restart_film_clock();                              /* 150A5 1CA1B DC00 */
    head_for_site(world.last_site);                    /* 150AB 1407E 14965 */
    clear_flight_panel_lock();                         /* 150B5 14AC4 */
    world.exploration=0;                               /* 150B8 150BE */
    install_flight_commands();                         /* 150BB 12EB2 */
    return flight_draw(page,palette,cruise_ms) ? 1 : -1;
}

/* 150C4 towards_nearest_place, the handler of 2204 (AAh). The film
   keeps running. 14944 heads for the site 15344 found; with none it
   would steer from stale DI at 1494C. Port: the course then stays. */
int play_towards_nearest(void)
{
    int x,y;
    if (!get_world_position(&x,&y)) return 0;          /* 150C4 1407E */
    int nearest=travel_nearest_to(x,y);                /* 150C7 15344 */
    world.exploration=0;                               /* 150CA 14944 150BE */
    if (nearest) head_for_site((uint16_t)site_offset(&world.sites[nearest-1])); /* 14947 14965 */
    clear_flight_panel_lock();                         /* 150CD 14AC4 */
    world.manual_heading=0;                            /* 150D0 */
    world.exploration=0;                               /* 150D5 150BE */
    install_flight_commands();                         /* 150D8 12EB2 */
    return 1;
}

/* 14ABE resume_flight_view, the close handler of 1F9E without a
   companion, and 19809, the flight tail of 197CF. The warning's table
   is still the top one: close_menu's 1D2FD restore_parent_menu shows
   1F0E again, so 12EF2 does not install it here. */
int play_resume(void)
{
    int farewell=play_farewell();
    if (!play_flight_remark() && !farewell) return 0;
    if (farewell) {
        actor_end_dialogue((unsigned)speaker);   /* 197D9..197E5 */
        speaker=-1; /* Port: flight companions stay out of speaker. */
    }
    portrait_close();
    world.event=session.reaction=0;
    return continue_flight(0);
}

/* 1497A, Change destination (58h) of 1F0E in flight and of 1F9E:
   1497A reset_portrait_display, then 212E's picker (1430B). */
int play_change_destination(void)
{
    if (!(world.flight&3) || play_input_record()!=INPUT_IDLE) return 0;
    return play_destination();
}

static int finish_flight(void)
{
    session.aircraft_animation=0; /* 148D5, also after a skipped approach */
    flight_phase=CRUISING;
    flight_close();
    return play_react(&arrival);
}

/* 1368B. Save the composition before the portrait. 136CB keeps
   the worm and its map instead of substituting the aircraft cabin. */
static int show_flight_companion(unsigned actor)
{
    hide_cursor();                                       /* 13615 */
    session.flight_map|=1;                               /* 1368E */
    /* Port: keep DBDE separate from the composited front page.
       1C474 saves only 1470 for a worm, 1C412 the full cabin. */
    static uint8_t backdrop[320*200];
    if ((world.flight&3)==2) {                           /* 1369A */
        if (!flight_view(page,palette,cruise_ms)) return 0; /* 136CB 14AEB */
        memcpy(backdrop,page,320*152);                    /* 136CE 1C474 */
        hud_save_panel_background(page);
    } else if ((world.flight&3)==1) {                    /* 1369F */
        session.cockpit_picker=1;                        /* 136A3 */
        session.room_flags=1;                            /* 136A8 */
        if (!flight_cabin(page,palette)) return 0;       /* 136AE 1C2F2, 136B3 1C0F4 */
        memcpy(backdrop,page,sizeof backdrop);             /* 136B6 1C412 */
        hud_save_panel_background(page);
        if ((int16_t)actor>=0) {                         /* 136BA */
            session.speaker=(uint16_t)actor;             /* 136BE */
            suspend_flight_view();                       /* 136C1 1978E */
            if (!portrait_open(actor,-1,0,0,page,palette)) return 0;
        }
        /* 136C4 1C4DD. The single page is both the back and the front:
           1C517 repaints the panel trim over the cabin. */
        if (!present_view_rect(page,page)) return 0;
    }
    wait_ticks(75);                                      /* 1361C */
    return 1;
}

static int advance_flight(int animate)
{
    DialogueLine reaction;
    if (!flying()) return -1;
    /* Port: lower-level travel callers do not own a display. */
    flight_remark_handler(show_flight_companion);
    int result=(!animate && !world.exploration) ? travel_skip_step(&reaction) : travel_step(&reaction);
    flight_remark_handler(NULL);
    if (result<0) return -1;
    if (result==3) return event_defeat();
    if (result==2) {
        char text[512];
        if (reaction.phrase) {
            unsigned suffix;
            if (!dialogue_spoken(&reaction,0,text,sizeof text,&suffix)) return -1;
            session.shared_voice=(uint8_t)dialogue_shared_record(reaction.offset);
            int ok=1;
            if ((world.flight&3)==1) {
                if (reaction.voice) portrait_start_voice(reaction.actor,reaction.voice,suffix,0);
            } else ok=portrait_open(reaction.actor,-1,reaction.voice,suffix,page,palette);
            session.shared_voice=0;
            if (!ok) return -1;
        } else {
            hide_cursor();                              /* 13641 */
            portrait_close();
            if (!flight_warning(page,palette)) return -1;
            suspend_flight_view();       /* 1365C, before 1366C configure_room_arrows */
        }
        if (!hud_draw(page,palette,0,0)) return -1;
        if (reaction.phrase) {
            unsigned captions=mixer_caption_mode(reaction.offset,0);
            portrait_caption(page,palette,text,captions);
        }
        if (reaction.phrase) {
            /* 13633 show_reaction_menu. hud_draw above has drawn the
               flight panel of 13592's 12FFB. */
            if (show_reaction_menu()<0) return -1;
        } else {
            /* 1365F: no companion, What? disabled, close 14ABE. */
            ui.danger_menu[2].text|=MENU_DISABLED;               /* 13662 */
            show_command_menu(MENU_DANGER,CLOSE_FLIGHT_VIEW);
        }
        return 1;
    }
    if (result) {
        arrival=reaction;
        if (world.battle) session.aircraft_animation=0; /* 12DDA */
        if (!animate || !(session.aircraft_animation&1)) return finish_flight(); /* 12DFB */
        /* 12DB7 sets up the destination commands before 12E02 plays
           the approach. Input stays suspended until location entry. */
        flight_phase=APPROACHING;
        command_count=play_location_commands(room_commands);
        int ok=hud_draw(page,palette,room_exits(),world.room);
        if (!ok) return -1;
        append_room_characters();
    }
    return 0;
}

/* Skip to destination still processes each travel event and warning. */
int play_flight_step(void)
{
    if (!flying()) return -1;
    /* 14795 plays the whole launch before 14760's first step. */
    if (lifting) return animate_ornithopter_poses(33*LAUNCH_FRAME_MS)<0 ? -1 : 0;
    return flight_phase!=CRUISING ? finish_flight() : advance_flight(0);
}

/* 12E52 runs room reactions before the panel rises. */
static int approach_frame(void)
{
    int result=flight_approach(page,palette,cruise_ms);
    if (result<0) return -1;
    if (result>0) return 0;
    session.aircraft_animation=0; /* 148D5 */
    unsigned previous=session.room_state;
    save_entry_view();
    if (!play_room()) return -1;
    present_entry_view(previous);                       /* 12E32 */
    if (arrival.phrase) return finish_flight(); /* 12E52 */
    return advance_panel_animation() ? 1 : -1; /* 12E7A */
}

/* 14F0C update_flight_view, which 1D851 game_event_loop runs on every
   pass. Nothing until 14779
   enable_flight_updates has set 4727 (the launch is over; 14FCB clears
   it on arrival) or while 11CA is set; then 14F1A enables the viewport
   1BFE, 14F24 update_hnm shows the film frame that is due and from
   300h ticks after 4729 14F3A advances the world step. Neither redraws
   the panel or 1F0E's rows; when the step moves the clock (11A34 draws
   the sun and moon) the port redraws the whole panel. */
int update_flight_view(void)
{
    if (!session.flight_updates) return 0;            /* 14F0C */
    if (world.flight_panel_lock) return 0;            /* 14F13 */
    ui.viewport.flags=0x80;                           /* 14F1A */
    uint16_t now=(uint16_t)runtime.ticks;
    /* 14F24 updates the film before 14F3A changes the terrain forecast.
       The map can restart the film without resetting DS:4729. */
    unsigned frame_ms=flight_frame_ms();
    int redraw=flight_clock_due(now,&film_tick,frame_ms/5);
    if (redraw) {
        cruise_ms+=frame_ms;
        if (!flight_view(page,palette,cruise_ms)) return -1;
    }
    uint16_t last_step=session.last_flight_step;
    if (!flight_clock_due(now,&last_step,0x300)) {
        show_cursor();                                 /* 14F20 */
        return 0;
    }   /* 14F2E */
    session.last_flight_step=last_step;
    unsigned clock=game_time();
    int result=advance_flight(1);
    show_cursor();                                    /* 14F20 */
    if (result) return result;
    if (flight_phase==APPROACHING) {
        /* Fort films and descending aircraft start their own clock.
           Sietches and the palace continue the terrain loop. */
        if (world.current_type>32) film_tick=now;
        return approach_frame();
    }
    if (clock!=game_time()) return flight_draw(page,palette,cruise_ms) ? 0 : -1;
    return flight_view(page,palette,cruise_ms) ? 0 : -1;
}

/* 14F09, the handler of the centre item of 1D72: 14AC4
   clear_flight_panel_lock, then 14F0C update_flight_view at once. */
int play_resume_flight_view(void)
{
    clear_flight_panel_lock();
    int status=update_flight_view();
    return status ? status : DISPATCH_REDRAW;
}

/* 14AAD toggle_flight_map, the tail 19444 of the view press. */
int play_toggle_flight_map(void)
{
    /* A map request during the launch changes the first cockpit view,
       without replacing the unfolding aircraft with a terrain frame. */
    if ((world.flight&3)==1 && !session.flight_progress) {
        if (!world.flight_panel_lock) session.flight_map^=128;
        return 0;
    }
    return flight_toggle(page,palette);
}

/* Port: 147CE, 12E02 and 12E52 own the screen outside 1D815.
   Only the blocking animation loops consume elapsed milliseconds. */
int play_flight_tick(unsigned elapsed)
{
    if (!flying()) return -1;
    uint16_t now=(uint16_t)runtime.ticks;
    if (lifting) {
        int result=animate_ornithopter_poses(elapsed);
        if (result<=0) return result;
        film_tick=now;
        return flight_draw(page,palette,0) ? 0 : -1;
    }
    if (flight_phase==APPROACHING) {
        /* 148A3 and 148C9 keep polling the same HNM clock. A late
           poll displays one frame, without skipping the join. */
        unsigned interval=flight_landing_animation() ? LAUNCH_FRAME_MS : FLIGHT_FRAME_MS;
        if (!flight_clock_due(now,&film_tick,interval/5)) return 0;
        cruise_ms+=interval;
        return approach_frame();
    }
    return 0;
}

/* 1AC3A prepare_music_options. A missing device disables the three
   music rows of 201A (CL=FFh); otherwise the row of the playing mode is
   selected: Off (2943 bit 10h), Relative or Order (3810 bit 0). */
uint8_t prepare_music_options(void)
{
    for (int i=0;i<3;++i) ui.options_menu[i].text|=MENU_DISABLED;
    if (!mixer_has_music()) return 0xff;                         /* 1AC4E */
    for (int i=0;i<3;++i) ui.options_menu[i].text&=(uint16_t)~MENU_DISABLED;
    if (ui.audio_flags&0x10) return 0;                     /* 1AC63 */
    return (uint8_t)((ui.music_mode&1)+1);
}

/* Port: the room under the panel 2886. DOS draws the panel into the
   front buffer (1A3FD select_front_buffer) and 1C4F0 later copies the
   back buffer, which still holds the room, over it; the port has the one
   page and keeps the rectangle here. */
static uint8_t options_backdrop[64000];

static void copy_mixer_rect(uint8_t *to,const uint8_t *from)
{
    PanelBounds r=mixer_bounds;
    for (unsigned y=r.top;y<r.bottom && y<200;++y)
        memcpy(to+320*y+r.left,from+320*y+r.left,r.right-r.left);
}

/* 1A3F9..1A429, also 1A5DB's redraw: the panel 2886 with its faders,
   language and speech mode (mixer_draw), then 201A with the close
   handler A541. */
void draw_options(void)
{
    mixer_draw();                                                /* 1A3F9..1A420 */
    uint8_t row=prepare_music_options();                         /* 1A423 */
    show_menu_with_selection(MENU_OPTIONS,CLOSE_MIXER,row);      /* 1A429 */
}

/* 1A3F0 show_mixer_panel: the record 1AD6, the menus down to 1F0E,
   then draw_options. */
void play_options(void)
{
    int opening=!options_open();
    set_input_handlers(INPUT_MIXER);                             /* 1A3F3 */
    unwind_menus_without_transition();                           /* 1A3F6 */
    if (opening) copy_mixer_rect(options_backdrop,page);          /* 1A3F9 */
    draw_options();
}

/* 1A541 close_mixer_panel, 201A's close handler: 28E8 keeps the
   captions, 1D95B reset_input_handlers, and 1A54D present_screen_rectangle
   puts the room back under the panel 2886 with the 1C517 overlap. */
int close_options(void)
{
    ui.saved_captions=ui.captions;                   /* 1A544 */
    settings_save(); /* Port: DUNE.CFG keeps the panel and music menu choices. */
    clear_cursor_rectangle();                                    /* 1A547 */
    reset_input_handlers();                                      /* 1A54A */
    if (!present_screen_rectangle(page,options_backdrop,&mixer_bounds)) return -1; /* 1A54D */
    return DISPATCH_REDRAW;
}

/* 10F48 wait_until_evening, the handler of row 165 (21E0). */
int wait_until_evening(void)
{
    return wait_until(12,1);
}

/* 10F67 wait_until_morning, the handler of row 166 (21E4). */
int wait_until_morning(void)
{
    return wait_until(16,1);
}

/* DS:143C, the rectangle of the palace plan: 160,0 to 320,116. */
static const PanelBounds plan_bounds={160,0,320,116};
/* Port: DBDE rows touched by 143C, retaining the VGA scanline pitch. */
static uint8_t plan_backdrop[320*116];

/* 118EE open_palace_plan, the handler of the room panel's centre (1C76).
   A press while 2012 is up closes it (118F7). The plan is drawn into the
   rectangle 143C of the back buffer, the page; the captured page stands
   for the screen that 1193B run_backdrop_effect 10h slides it onto. */
int open_palace_plan(uint8_t buttons)
{
    if (get_active_menu_table()==MENU_GEAR) return close_menu(buttons); /* 118F7 */
    if (world.type!=0x20 || world.room==1) return 0;                    /* 118FA */
    set_input_handlers(INPUT_PLAN);                                     /* 11906 */
    unwind_menus_without_transition();                                  /* 1190C */
    memcpy(plan_backdrop,page,sizeof plan_backdrop);
    hud_view_capture(page,palette,0);
    if (!hud_plan(page,palette)) {                                      /* 1190F..11933 */
        hud_view_cancel();
        return -1;
    }
    if (!hud_view_effect(0x10,&plan_bounds,page,palette)) return -1; /* 11936 */
    show_command_menu(MENU_GEAR,CLOSE_PLAN);                            /* 1193E */
    return DISPATCH_REDRAW;
}

/* 119FC close_palace_plan, the close handler of 2012 as the plan.
   11A03 restores the rectangle into the back buffer and 11A09
   run_backdrop_effect 12h slides the plan off the screen. */
int close_palace_plan(void)
{
    clear_cursor_rectangle();                                           /* 119FC */
    hud_view_capture(page,palette,0);
    if (!restore_rectangle_from_backdrop(page,plan_backdrop,&plan_bounds)) {
        hud_view_cancel();
        return -1;
    }
    int shown=hud_view_effect(0x12,&plan_bounds,page,palette);       /* 11A06 */
    reset_input_handlers();                                             /* 11A0C */
    return shown ? DISPATCH_REDRAW : -1;
}

/* 1AEDE open_book. Rewind before pausing, then show the cover through
   1C108 before the event loop can dispatch any Book controls. */
int open_book(void)
{
    suspend_view_for_map_or_book();                      /* 1AEDE */
    if (rewind_panel_animation()<0) return -1;           /* 1AEE1 */
    clear_cursor_rectangle();                           /* 1AEE4 */
    world.book_enabled=1;                               /* 1AEE7 */
    pause_game_time();                                  /* 1AEEC */
    reset_input_handlers();                             /* 1AEEF */
    if (waits && waits->scene_music) waits->scene_music(); /* 1AEF2 */
    book_capture(1,0);
    int result=visions_begin();                         /* 1AEFA */
    if (result<0) {
        book_cancel();
        visions_close();
        reset_game_pause();
        return result;
    }
    draw_book_transition();                           /* 1AEFA */
    poll_pending_music();                             /* 1AEFD */
    return result;
}

/* C6 is set at 1AEE7 and cleared at 1B193. */
int book_open(void)
{
    return room_state() && world.book_enabled;
}

/* The book's pages, without 1B1EE's film. */
int book_shown(void)
{
    return book_open() && !visions_film();
}

void play_release_loop(void)
{
    if (waits && waits->release_loop) waits->release_loop();
}

/* 14924 starts SN8. 1493E releases the loop on frame eleven. */
void play_worm_sound(int release)
{
    if (!waits) return;
    if (release) play_release_loop();
    else if (waits->effect) waits->effect(EFFECT_WORM);
}

/* Port: the 1B1EE driver calls bracket the film, independently of
   whether the transition requires a wait tick. */
void book_film_audio(int phase)
{
    if (waits && waits->film_audio) waits->film_audio(phase);
}

int book_replaying(void)
{
    return book_open() && visions_film();
}

/* 1B18B close_book, row 4 of 2032 and the exit areas of 1E1A: 1B18E
   clears 2788, then 1B193 C6, 1B198 1C30, 1B19D close_hnm and 1B1A0
   stop_credits_timer (visions_close), 1B1A3 clear_previous_phrase and the
   jump to 11877. 11898 dissolves (34h) unless 46D9 is set, when 2DB1
   draws the view at once. The sprite sheet 26h (1B1A6) has no port state, the port
   loading each sheet where it draws. */
int close_book(void)
{
    music_fade_out();                                   /* 1B18B */
    book_cancel();                                      /* Port: a pending turn. */
    reset_game_pause();                             /* 1B18E */
    int dissolve=!session.defeat;                       /* 1189D */
    if (dissolve) hud_view_capture(page,palette,world.panel_frame); /* 11898 */
    visions_close();                                    /* 1B193..1B1A0 */
    clear_previous_phrase();                            /* 1B1A3 */
    if (!show_game_view()) {                            /* 1B1AC */
        if (dissolve) hud_view_cancel();
        return -1;
    }
    if (dissolve) hud_view_begin(page,palette);         /* 118A8 */
    return 1;
}

/* 10EA6 play_mirror: 1B2B9 pause_game_time, 198E6
   reset_portrait_display, 1181E rewind_panel_animation, then 1C108
   draw_with_transition(4) of 10ED0 draw_palace_mirror: the frame and
   portraits (mirror_draw, with 10EF1 set_direction_panel 1D1E), 10EF7
   clear_dialogue_rect_markers, 1C06=80h and 20C2 with the close word
   0EB9. The window presents the transition after the rewind. */
int play_mirror(void)
{
    pause_game_time();                                               /* 10EA6 */
    portrait_close();                                                 /* 10EA9 */
    if (rewind_panel_animation()<0) {                               /* 10EAC */
        reset_game_pause();
        return -1;
    }
    hud_view_capture(page,palette,0);
    if (!mirror_draw(page,palette,0)) {                              /* 10ED0 */
        hud_view_cancel();
        reset_game_pause();
        return -1;
    }
    suspend_flight_view();                          /* 10EDB 10F08 1978E 14ACA */
    clear_dialogue_rect_markers();                                    /* 10EF7 */
    ui.viewport.flags=(uint16_t)((ui.viewport.flags&0xff00)|0x80); /* 10EFA */
    set_command_menu(MENU_MIRROR,NEAR_LEAVE_MIRROR,0xff);            /* 10F05 */
    if (!hud_view_transition(4,0,page,palette)) {               /* 10EB6 */
        mirror_close();
        reset_game_pause();
        return -1;
    }
    return 1;
}

/* 10EC6..10ECD. A second 12DB1 follows the entire transition.
   Port: the window services paint and audio in wait_irq. */
int return_from_palace_mirror(void)
{
    mirror_close();
    if (!show_initial_location(4)) return -1;            /* 10ECA */
    while (hud_view_frame(NULL)) {
        wait_irq();
        hud_view_advance(5);
    }
    return enter_location() ? 1 : -1;                    /* 10ECD */
}

int mirror_open(void)
{
    return room_state() && menu_stack_holds(MENU_MIRROR);
}

/* 1283A/1283E: the console's signal (1284E), the senders 1FC2 (1289E)
   and the port's connect and disconnect animations, over the room. */
int transmissions_open(void)
{
    return room_state() &&
           (transmission_busy() || get_active_menu_table()==MENU_TRANSMISSION_LIST);
}

/* 10E2D: 46D9 bit 7 with 20A2 under the exit and load menus. */
int defeat_open(void)
{
    return room_state() && (session.defeat&0x80) && menu_stack_holds(MENU_DEFEAT);
}

int play_in_room(void)
{
    return room_view() && !play_speaking() && !conversation_menu();
}

int play_transmitting(void)
{
    return transmission;
}

/* 129C1..129D1, 12999's tail: 1D316, 12EB2 reinstalls the location
   commands and 12DD3 enters the room with the event 129BE left; a
   reaction (47A7) keeps the menu transition, otherwise 1D280. Port:
   play_room rebuilds the SAL background. 129AF's 1C08E left DBDA on the
   front page (1D200 draws every item there), and 12DD3's 1C4CD shows
   the back page over them, whose direction panel 128F2's 1C49A took
   from the line's front page (the caller's panel): the room's arrows,
   which the transmission never redrew. */
int finish_transmission(const uint8_t panel[PANEL_HEIGHT][PANEL_WIDTH])
{
    transmission=0;
    begin_menu_transition();                            /* 129C1 1D316 */
    if (!play_room()) return -1;                        /* 129C4 12EB2, 129C7 12DD3 */
    for (int y=0;y<PANEL_HEIGHT;++y)                    /* 12E4C 1C0F4 */
        memcpy(page+320*(PANEL_TOP+y)+PANEL_LEFT,panel[y],PANEL_WIDTH);
    DialogueLine reaction;
    if (actors_enter(&reaction)<0) return -1;
    runtime.message_time=(uint16_t)runtime.ticks;
    /* 13551 show_reaction_menu ran in the scan: 193DF put 1F7E up
       and 1D280 queued its slide. */
    if (session.reaction) return play_react(&reaction);
    animate_pending_menu_transition();                 /* 129D1 */
    return 1;
}

/* 1290B's tail once the sender is up: the line, then 1FF2 over the
   view. */
int play_message_line(void)
{
    transmission=1;
    world.message_actor=session.interruption;             /* 12970 */
    uint8_t saved=session.defeat;
    session.defeat=0;                                     /* 12975 */
    memset(&line,0,sizeof line);
    if (check_actor_event(world.message_actor,&line)!=1) { /* 1297A */
        session.defeat=saved;
        return play_room();
    }
    section=0;
    int result=show_line();
    if (result==1) {
        clear_dialogue_rect_markers();                    /* 1297D */
        ui.viewport.flags=(uint16_t)((ui.viewport.flags&0xff00)|0x80);
        show_command_menu(MENU_TRANSMISSION,CLOSE_TRANSMISSION); /* 1298B */
    }
    session.defeat=saved;                                 /* 1298F */
    return result;
}

/* 180AC prepare_prospector_menu. Row 0 (continue) of 2136 is enabled for
   one or two stops; otherwise it is disabled and row 1 (clear) selected. */
static uint8_t prepare_prospector_menu(void)
{
    MenuEntry *row0=&ui.prospector_inset_menu[0];
    uint8_t row=0;
    row0->text&=(uint16_t)~MENU_DISABLED;
    if ((uint8_t)(session.route_count-1)>=2) {
        row0->text|=MENU_DISABLED;
        row=1;
    }
    return row;
}

/* 18064 (troops) and 18082 (prospectors): the march prompt over the
   inset, then 212E or 2136 with the close handler 824D. */
int play_dispatch(int selection)
{
    if (speaker!=15) return 0;
    int entering=!dispatch_open();
    /* 18064, 180AC and 15975 leave the strategy map under the inset as it
       is; only the overview is redrawn. 18064 opens the inset whatever
       site the map has selected (none after 15B1E or a scroll, 18853
       15A9A with 0): the destination is picked on the inset (181EC). */
    if (!entering && selection!=selected_site &&
        map_next(selection-1,1)!=selection) return 0;
    unsigned id=chief();
    if (entering && id==3) troop_route_begin();
    selected_site=selection;
    /* 180DF opens the inset through 1541F, which draws the route (1813E). Later redraws use 1542F and
       keep the inset centre; only 15B05 and 153F1 copy it again. */
    if (entering) {
        set_input_handlers(INPUT_INSET);    /* 18064 */
        if (!show_march_prompt(page,palette,id)) return 0;
        /* 18079 and 180A6. Only prospectors can queue further stops. */
        if (id==3) show_menu_with_selection(MENU_PROSPECTOR_INSET,CLOSE_INSET,prepare_prospector_menu());
        else show_command_menu(MENU_INSET,CLOSE_INSET);
        return 1;
    }
    portrait_close();
    if (!redraw_region_overview(page,palette)) return 0;
    /* 18289 redraws the prospector menu without a transition. */
    if (id==3) set_command_menu(MENU_PROSPECTOR_INSET,CLOSE_INSET,prepare_prospector_menu());
    else refresh_command_menu();
    return 1;
}

/* 180AC and 18256. Selecting the third stop completes the route. */
int play_route(int command)
{
    if (!dispatch_open() || chief()!=3) return 0;
    if (command==92) troop_route_clear();
    else if (command==91) return 1; /* 180C7. Continue picking sites. */
    else if (!command) {
        return play_dispatch_pick(selected_site);
    } else return 0;
    return play_dispatch(selected_site);
}

/* 18256. Only the prospectors (troop record 8E0) queue stops: an unusable
   site is ignored, a full route is cleared first, the inset is redrawn
   (1542F, 180AC, 1D33A) and the prompt stays until the third stop. Returns
   1 (stc) to keep the prompt, 0 (clc) to send, -1 when drawing failed. */
static int add_route_stop(unsigned site)
{
    if (chief()!=3) return 0;                                   /* 18259 */
    const Site *s=site_at(site);                                /* 18261 */
    if (s->type>=0x20 && !(s->flags&8)) return 1;               /* 18264 1826A */
    if (session.route_count>=3) troop_route_clear();            /* 1826F 180C8 */
    session.route[session.route_count++]=(uint16_t)site;        /* 18276 */
    portrait_close();
    if (!redraw_region_overview(page,palette)) return -1;       /* 18286 1542F */
    set_command_menu(MENU_PROSPECTOR_INSET,CLOSE_INSET,prepare_prospector_menu()); /* 18289 180AC 1D33A */
    if (session.route_count<3) return 1;                        /* 1828F */
    wait_ticks_with_updates(0x32);                              /* 18295 E3A0 */
    return 0;
}

/* 181EC. A site chosen on the inset does not move the detail map.
   18256 may keep the prompt; 182B7 then closes the inset and the order
   is sent. */
int play_dispatch_pick(int site)
{
    if (!dispatch_open() || site<1 || site>70) return 0;
    int status=add_route_stop(0xe4+28u*(unsigned)site);        /* 1821A 18256 */
    if (status) return status<0 ? 0 : 1;
    selected_site=site;
    return play_send_troop();
}

/* 1596D has toggled 4722 in map_dispatch_click. 15975 then redraws. */
int play_dispatch_legend(void)
{
    if (!dispatch_open()) return 0;
    return play_dispatch(selected_site);
}

/* 17BE0. Ignore clicks on another troop. Reset the line cursor
   before either the inventory hit test or the fresh chief report. */
static int refresh_chief_report(unsigned id,int x,int y)
{
    if (!id || id>67 || troop_offset(&world.troops[id-1])!=session.contact_troop)
        return 0;                                         /* 17BE0 */
    session.next_line=0;                                  /* 17BE7 */
    if (session.report_ready && session.inventory_open)
        return play_remove_equipment(x,y);                /* 17BED..17BFB 17E97 */
    return chief_panel();                                 /* 17BFE 17C02 */
}

/* 182B7 close_overview_refresh_troop_report. With the inset open (46EB
   bit 6) 158FA close_region_overview brings back the map under the inset,
   1C551 outlines rect 18E9 on the front buffer, and 17BE0 restarts the
   report of the 168EB troop (47BA=0) through present_troop_report. */
static int close_overview_refresh_troop_report(void)
{
    if (!(session.display_flags&0x40)) return 0;          /* 182B7 */
    if (!close_region_overview(page)) return -1;          /* 182BE 158FA */
    /* 182C1 1E270 and 182D3 1C07C 1E283 hide the cursor and select the
       back buffer again; the port draws with no mouse cursor. */
    map_outline_report(page);                             /* 182C4 1C08E, 182CA 1C551 SI=18E9 */
    return refresh_chief_report(chief(),runtime.pointer_x,runtime.pointer_y)<0 ? -1 : 1; /* 182CD 168EB, 182D0 17BE0 */
}

/* 1824D, the close handler 824D of 212E and 2136: 182B7, then 15AD3
   restore_map_input, and jmp 1C13B. */
int close_dispatch_inset(void)
{
    int result=close_overview_refresh_troop_report();
    restore_map_input();
    return result<0 ? -1 : 1;
}

/* D2E2 on the Cancel row of 212E and 2136, which the inset's close strip
   also reaches: 824D closes the overview and 1D2FD redraws the chief
   menu below. */
int play_dispatch_cancel(void)
{
    if (!dispatch_open()) return 0;
    close_menu(0);
    if (dispatch_open()) close_dispatch_inset(); /* Port guard */
    return 1;
}

/* 18214, the handler 8214 of the send row and the end of 181EC. 182B7
   closes the overview, then the move is validated (182DA, event 11 through
   17BBE ask_chief). A refusal closes the inset menu (18246 close_menu). An
   accepted order departs, pops the inset menu without its close (1D2FD),
   restores the map input (18250, 15AD3) and installs the strategy commands
   (1878C), whose unwind closes the chief menu: 17B58 stops the chief's
   answer, so the port drops it. */
int play_send_troop(void)
{
    DialogueLine response;
    if (!dispatch_open()) return 0;
    unsigned id=chief();
    int target=selected_site;
    /* 18214 182B7 first; for the prospectors an empty route (11D3=0,
       18233) then takes the refusal below: 18246 D2E2 closes the inset. */
    if (close_overview_refresh_troop_report()<0) return -1;
    int result=id==3 ? troop_route_commit(&response) : troop_move(id,(unsigned)target,&response);
    if (result<0) return -1;
    if (!result) {
        close_menu(0); /* 18246 */
        if (dispatch_open()) close_dispatch_inset(); /* Port guard */
        if (!response.phrase) return 1;
        line=response;
        section=0;
        reaction_only=1;
        return show_line();
    }
    restore_parent_menu();      /* 18249 */
    restore_map_input();        /* 18250 */
    install_strategy_commands(); /* 18253 jmp 1878C */
    return 1;
}

/* Port: enhancement, map_zoom_win.c's group move. The order a send of
   troop ID to SITE gives (18214 above) without its report or inset:
   the troop must be one the map lets the player contact (17BE0's
   report), then 182DA asks the chief (event 11) and 184A6 departs, so
   the march, its time and its arrival are the game's own. The
   prospectors' route becomes the one stop, as a send with a fresh
   route of it (18082, 18256, 18221). The chief's reply is not shown.
   Returns 1 when the troop marches, 0 when it may not or refuses, -1
   for invalid script data. */
int play_group_move(unsigned id,int site)
{
    DialogueLine response;
    if (!play_on_map() || site<1 || site>70 || !map_troop_contact(id)) return 0;
    if (id!=3) return troop_move(id,(unsigned)site,&response);
    troop_route_clear();
    if (!troop_route_add((unsigned)site)) return 0;
    return troop_route_commit(&response);
}

/* 186CC cycles allied troops in map order. */
int play_contact(unsigned after)
{
    dismiss_map_instructions(page); /* 186CC 15BEB */
    if (!world.troops_recruited || selected_site<1 || selected_site>70) return 0;
    const Site *site=&world.sites[selected_site-1];
    unsigned best=play_on_map() && !after ? map_focused_troop() : 0;
    if (best) return begin_report(best);
    unsigned id=site->first_troop, distance=512;
    for (int i=0; i<67 && id && id<=67; ++i) {
        Troop *troop=&world.troops[id-1];
        unsigned delta=(id-after)&255;
        if (delta && !after && troop->task==0x22) delta+=256;
        if (delta && delta<distance && map_troop_contact(id)) {
            best=id;
            distance=delta;
        }
        id=troop->next;
    }
    /* Moving troops are absent from the location lists. Cycle the
       stationary chiefs first, then marches, then wrap to the first chief. */
    int moving=after && troop_destination(after);
    if (!best || moving || best<after) {
        for (id=1;id<=67;++id) {
            unsigned dest=troop_destination(id);
            if (!dest || (!after && dest!=(unsigned)selected_site) ||
                (moving && id<=after) || !map_troop_contact(id)) continue;
            best=id;
            break;
        }
    }
    return best ? begin_report(best) : 0;
}

/* 18685..186B2 with the troop in 1954, which every caller sets (15A0D,
   186C0, 186EA, 18747). 46D8 makes 17B58 and 15F79 close without their
   effects. Returns 0 when 18699 or 186A0 return before the menu. The
   port's report bookkeeping goes with 186AE; it sets 46EF there, which
   DOS sets in 179EE. */
static int select_report_troop(unsigned best)
{
    ui.selected_troop=(uint8_t)best;
    session.skip_panel_close=1;       /* 18685 */
    remove_troop_focus_ring();        /* 1868A 169A3 */
    end_troop_contact(page);          /* 1868D 17B58 */
    close_site_popup_or_menu();       /* 18690 15F79 */
    dismiss_troop_summary(page);      /* 18693 179DE */
    if (!close_region_overview(page)) return -1; /* 18696 158FA */
    if (!best || best>0x43 || world.troops[best-1].task>=0x80) return 0; /* 18699..186A3 */
    ui.summary_troop=(uint8_t)best;   /* 186A5 */
    map_add_focus_ring(best);         /* 186A9 1697C */
    remote=best;
    session.contact_troop=(uint16_t)troop_offset(&world.troops[best-1]);
    world.out_of_range=map_troop_in_range(best) ? 0 : 255;
    session.next_line=0;
    speaker=15;
    report_ms=0;
    open_troop_contact_menu(best);    /* 186AE 1780A */
    return 1;
}

/* 18685, ending in 186B5 present_troop_report. */
static int begin_report(unsigned best)
{
    int ready=select_report_troop(best);
    return ready>0 ? chief_panel() : ready; /* 186B5 */
}

/* 186CC. Once Paul has telepathy, even a troop outside his current
   range has a report and the two limited contact commands. */
int play_next_report(void)
{
    if (!remote || !play_reporting()) return 0;
    unsigned id=map_next_troop(remote);
    return id ? begin_report(id) : 0;   /* 18747 jmp 18685 */
}

int play_marker(int x,int y)
{
    unsigned id=map_troop_at(x,y);
    if (!id) return 0;
    if (id==remote) return refresh_chief_report(id,x,y);
    return begin_report(id);
}

/* 15F79 (sub_15F79). With a level FFh table (20F2) on top the popup is
   closed directly (15F91), otherwise through close_menu, whose handler is
   5F91 for 20DA and 20E6. */
static int close_site_popup_or_menu(void)
{
    if (!map_site_popup()) return 0;
    if (get_menu_level(get_active_menu_table())==0xff) return close_site_popup(page);
    return close_menu(0);
}

/* 18751, the close handler of the chief menus (FC) that 1780A pushes for
   every report. While 1954 is set it removes the focus ring (169A3) and
   ends the contact (17B58): the voice stops and the report panel (DBE0)
   is invalidated. */
void close_chief_report_menu(void)
{
    if (!ui.selected_troop) return;
    remove_troop_focus_ring();
    ui.selected_troop=0;
    end_troop_contact(page);    /* 18760 jmp 17B58 */
    remote=0;
    speaker=-1;
}

/* 1878C, entered from 18770 and 18253: configure_strategy_map_commands,
   then 18819 set_command_menu(20F2), level FFh, which first runs the
   close handler of every deeper menu (1D349). */
static void install_strategy_commands(void)
{
    unsigned commands[5];
    session.next_line=0; /* 1878C */
    configure_strategy_map_commands(commands);
    set_command_menu(MENU_STRATEGY,CLOSE_NONE,0xff);
}

/* 18770 restore_strategy_menu_after_report. Once a troop is selected
   (1954) the orders given from a sietch end (46F3=0) and 1878C installs
   the strategy commands 20F2. Its unwind runs 17D68 for the inventory
   (2012, F8), then 18751 for the chief menu (FC). 1BEA=0 disables rect
   1BE2, which here is the report's own mode giving way to the map's. */
static void restore_strategy_menu_after_report(void)
{
    if (!ui.selected_troop) return;
    session.local_orders=0;
    int equipment=session.inventory_open;
    install_strategy_commands();
    ui.caption.flags=0; /* 18782 after 1878C */
    /* Port guard: a report whose chief menu the stack no longer holds. */
    if (ui.selected_troop) close_chief_report_menu();
    if (equipment) {
        /* The chief's answer (17DBF) and the report (17DD5) are dropped at
           once by 17B58's stop_dialogue_voice. */
        report_ms=REPORT_DURATION;
    }
}

/* 18763 close_report_or_return_to_game. Orders given from a sietch (46F3)
   go back to the game view (1186B enter_game_view). */
int close_report_or_return_to_game(void)
{
    if (!session.local_orders) {
        restore_strategy_menu_after_report();
        return 1;
    }
    restore_strategy_menu_after_report();
    return enter_game_view() ? 1 : -1;
}

/* Rows 52h/53h: 8770 on 2122, 8763 on 210A. */
int play_end_report(void)
{
    if (!play_reporting()) return 0;
    if (get_active_menu_table()==MENU_DISTANT_CHIEF) {
        restore_strategy_menu_after_report();
        return 1;
    }
    return close_report_or_return_to_game();
}

/* 15FB0. close_region_overview, then 17B36 ends a report's orders (18770)
   and closes the previous popup or menu and the troop summary.
   show_command_menu installs 20DA or 20E6 with the close handler 5F91. */
static int show_site_menu(int site)
{
    if (overlay) {
        overlay=0;
        if (!close_region_overview(page)) return -1;
    }
    dismiss_map_panels();
    unsigned commands[5];
    int shown=open_map_site_menu(page,palette,site,commands);
    /* 15FE1 bp=20DA for the ornithopter row, 16000 bp=20E6 for the worm;
       16008 bx=5F91 and jmp show_command_menu. */
    if (shown==2)
        show_command_menu((commands[0]&COMMAND_ID)==89 ? MENU_FLY_SITE : MENU_RIDE_SITE,CLOSE_SITE);
    return shown ? 1 : -1;
}

/* 15C76 left_click_map, the click handler of 1A98, after the panel
   controls and the legend. The inset selects a site (select_overview_site).
   Outside the equipment screen a click inside DBE0 does nothing (17E97).
   A troop marker opens its report (1872C), a site marker other than the
   open one opens its popup (15FB0), and anything else closes the popup or
   menu, the troop summary and the inset. 1A98 stays installed under a
   chief report, whose panel is DBE0 then. Once a troop is selected
   (1954) the click ends with the report's return to the strategy
   commands, or to the game view for orders from a sietch, animated. */
int left_click_map(uint8_t buttons)
{
    (void)buttons;
    int x=runtime.pointer_x, y=runtime.pointer_y;
    /* 17E97 and 17EB8. The report rect DBE0 and the stored panel DBE2
       never overlap, so trying one and then the other is the same test. */
    if (session.inventory_open) {
        if (y>=152) return 0;
        int r=play_remove_equipment(x,y);
        return r ? r : play_add_equipment(x,y);
    }
    if (play_on_map()) {
        /* 15944: the inset's close control and title bar, then its
           legend; the troop summary takes the click (179DE). */
        int grip=map_overview_press(x,y);
        if (grip==OVERVIEW_CLOSE) return play_overlay(0);
        if (grip==OVERVIEW_HANDLED) return DISPATCH_REDRAW;
        if (map_in_summary(x,y)) return 0;
        if (map_overview_legend_at(x,y)) return play_overlay(1);
    }
    if (y>=152 || (!play_on_map() && !play_reporting())) return 0;
    int changed=dismiss_map_instructions(page);
    select_onmap_sheet();
    if (map_in_overview(x,y)) {
        int site=map_pick(x,y);
        center_map_on_location(site); /* 1593E */
        return site ? (play_map(site) ? 1 : -1) : changed;
    }
    if (map_in_site_popup(x,y) || map_in_report(x,y) || map_in_summary(x,y)) return changed;
    int contact=play_marker(x,y);
    if (contact) return contact;
    int site=map_pick(x,y);
    if (site && site!=map_site_popup()) return show_site_menu(site);
    changed|=close_site_popup_or_menu();
    changed|=dismiss_troop_summary(page);
    /* 158FA close_region_overview. */
    if (overlay) {
        overlay=0;
        if (!close_region_overview(page)) return -1;
        changed=1;
    }
    if (!ui.selected_troop) return changed;
    begin_menu_transition();
    return close_report_or_return_to_game();
}

/* 15CE4 right_click_troop_summary, the right press of 1A9E: the
   summary of the troop under the pointer, or none. The port shows it on
   the strategy map only. */
int right_click_troop_summary(uint8_t buttons)
{
    (void)buttons;
    int x=runtime.pointer_x, y=runtime.pointer_y;
    if (!play_on_map()) return 0;
    map_summary(page,palette,map_in_summary(x,y) ? 0 : map_troop_at(x,y));
    return DISPATCH_REDRAW;
}

/* 1599F finish_overview_drag, the left release of 1A9E. A moved inset
   redraws the map (15A9A). */
int finish_overview_drag(uint8_t buttons)
{
    (void)buttons;
    int drag=map_overview_release();
    if (drag==OVERVIEW_MOVED && play_on_map()) return play_map_refresh() ? 1 : -1;
    return drag ? DISPATCH_REDRAW : 0;
}

/* 159C1 move_overview_outline, the left drag of 1A9E, with the deltas
   1D875 left in DI and CX. Below the map (98h) it is 1599F. */
int move_overview_outline(uint8_t buttons)
{
    (void)buttons;
    int drag=map_overview_move(runtime.pointer_x,runtime.pointer_y);
    if (drag==OVERVIEW_MOVED && play_on_map()) return play_map_refresh() ? 1 : -1;
    return drag ? DISPATCH_REDRAW : 0;
}

/* 181EC, the left press of 1AAC: a site of the dispatch inset, its
   legend toggle (1596D) or a click outside, which cancels. */
int pick_dispatch_site(uint8_t buttons)
{
    (void)buttons;
    int x=runtime.pointer_x, y=runtime.pointer_y;
    if (!dispatch_open() || y>=152) return 0;
    int site=map_dispatch_click(x,y);
    if (site==MAP_DISPATCH_CANCEL) return play_dispatch_cancel();
    if (site==MAP_DISPATCH_LEGEND) return play_dispatch_legend();
    return site>0 ? play_dispatch_pick(site) : 0;
}

/* 150EF. The menus are unwound without a transition, the trail is
   cleared and 14057 commits the location, in room 1 for the ornithopter.
   1186B leaves the map for the game view, past the 11C9 test at 11860
   that would refuse with 11C9=8. 11C9 takes the transport and start_world_travel (14703) leaves
   for the site of the popup (46F8). */
static int travel_to_site_popup(uint8_t transport)
{
    int site=map_site_popup();
    unwind_menus_without_transition(); /* 150F5, closing 20DA or 20E6 (5F91) */
    clear_flight_trail();
    actors_relocate((unsigned)world.type<<8 | (transport==4 ? 1u : world.room),
                    (unsigned)world.site<<8 | world.mode);
    if (!enter_game_view()) return -1;
    world.flight=transport;
    int ok=transport==4 ? travel_begin(site) : travel_ride(site);
    if (!ok) {
        world.flight=0; /* Port guard: 14703 cannot refuse. */
        return 1;
    }
    selected_site=site;
    return start_travel(play_on_map());
}

/* 150DB, command 89. The picker values that 142F5 also sets. */
int fly_to_site_popup(void)
{
    session_tail.flight_film=2;
    session.cockpit_picker=1;
    return travel_to_site_popup(4);
}

/* 150EA, command 90. */
int ride_to_site_popup(void)
{
    return prepare_worm_transport() ? travel_to_site_popup(8) : -1;
}

/* The row of COMMAND through its entry D443..D42F (1D445): a row with
   flag 4000h is ignored, else its handler (150DB, 150EA or D2E2) runs. */
int play_site_command(unsigned command)
{
    if (!play_site_menu()) return 0;
    int row=-1;
    for (int i=0;i<5;++i) if ((menu[i]&COMMAND_ID)==command) row=i;
    if (row<0) return 0;
    int result=call_near(NEAR_ROW(row),1);
    return result==DISPATCH_UNPORTED ? 0 : result;
}

int play_site_menu(void)
{
    uint16_t table=get_active_menu_table();
    return play_on_map() && (table==MENU_FLY_SITE || table==MENU_RIDE_SITE);
}

int play_report_animating(void)
{
    return play_reporting() && report_ms<REPORT_DURATION;
}

const uint8_t *play_equipment_frame(void)
{
    return play_report_animating() ? map_report_frame(report_ms,0) : NULL;
}

int play_equipment_tick(unsigned elapsed)
{
    if (!play_reporting() || report_ms>=REPORT_DURATION) return 0;
    if (elapsed<REPORT_DURATION-report_ms) {
        report_ms+=elapsed;
        return 0;
    }
    report_ms=REPORT_DURATION;
    return 0;
}

/* 17D68, the close handler of the inventory menu 2012, run by its exit
   (play_equipment(8)) and by 1878C's unwind (18770). 17D6F and 17D78
   drop the stored panel first. Additions and removals are reported as
   separate masks. Returns 1 with the chief's answer (17DBF), 0 when the
   gear is unchanged and -1 on failure. */
static int close_equipment_menu(DialogueLine *answer)
{
    if (!map_close_equipment(page)) return -1;
    unsigned id=chief();
    if (!id || id>67) return 0;
    Troop *troop=&world.troops[id-1];
    unsigned gear_before=troop->gear;
    repack_assigned_gear(troop);
    unsigned now=troop->gear;
    if ((troop->task&15)==8) economy_work((uint16_t)troop_offset(troop));
    if (now==gear_before) return 0;
    world.gear_added=(uint8_t)(now&~gear_before);
    world.gear_removed=(uint8_t)(gear_before&~now);
    world.ornithopter_assigned=(troop->location==world.last_site) ? world.gear_added&64 : 0;
    troop_select(id);
    world.event=12;
    int status=check_actor_event(15,answer);
    world.event=0;
    return status<0 ? -1 : 1;
}

/* 17D68 close_inventory_menu, the close handler 7D68 of 2012: 46F5=0,
   DBE2=0 and the stored panel 1940 invalidated, the gear packed
   (close_equipment_menu), 17DBF ask_chief_about_order, then 17DD5
   present_troop_report. No outline is drawn here: 17B2B runs only from
   15FAD and 17B9F. The 1878C unwind runs it too; 17B58 then stops the
   answer. */
int close_inventory_menu(void)
{
    session.inventory_open=0; /* 17D68 */
    DialogueLine answer;
    memset(&answer,0,sizeof answer);
    int status=close_equipment_menu(&answer);
    if (status<0) return -1;
    return status ? play_react(&answer) : actor_panel();
}

/* 17CF1..17D09, after the report pages of 17CBB: 17DD9 places the
   panels; 17CF4 takes the chief (168EB) and its gear into 3D, 17EFB
   unpacks the gear to 4705 and 17F27 fills 46FE from the troop's site;
   17D06 lets the two panels take clicks, then 17D0C draws them. */
static int open_equipment_panels(Troop *troop,const Site *location)
{
    position_equipment_panels();                           /* 17CF1 17DD9 */
    world.gear_added=troop->gear;                          /* 17CFA */
    unpack_assigned_gear(troop);                           /* 17CFD */
    economy_equipment(location,session.available_equipment); /* 17D03 17F27 */
    ui.caption.flags=0;                                    /* 17D06 */
    return show_equipment_inventory(page,palette);         /* 17D0C */
}

/* 17CF4. */
int play_equipment(unsigned index)
{
    unsigned id=chief();
    if (!id || id>67) return 0;
    Troop *troop=&world.troops[id-1];
    unsigned site=troop->location;
    const Site *location=site_at(site);
    if (!location || location==&world.retired_troop_site || (troop->task&0xe0)) return 0;
    if (index==7) {
        /* 17CBB obtains the equipment line from the troop's report list. */
        DialogueLine report={0};
        char label[512];
        uint8_t view=world.current_view;
        world.current_view=255; /* 15A3D, tested by report conditions 532..538. */
        session.next_line=0;
        for (int i=0;i<4 && report.action!=7;++i)
            if (dialogue_report(&report)!=1) break;
        world.current_view=view;
        if (report.action!=7) {
            /* The first contact can still have introductory lines pending. */
            unsigned skills=world.troop_skill_flags>>13;
            report.bank=skills ? 2 : 0;
            report.phrase=skills ? 293+skills : 110;
        }
        if (!text_read(report.bank,report.phrase,0,label,sizeof label)) return -1;
        session.report_ready=1;
        if (!map_equipment(page,palette,id,label) ||
            !open_equipment_panels(troop,location)) return -1;
        session.inventory_open=1; /* 17CBB */
        report_ms=0;
        show_command_menu(MENU_GEAR,CLOSE_GEAR); /* 17CC0 */
        return 1;
    }
    if (!session.inventory_open) return 0;
    if (index==8) {
        /* D2E2 on row A1h of 2012: close_menu runs 17D68. */
        if (get_active_menu_close()==CLOSE_GEAR) return close_menu(0);
        return close_inventory_menu(); /* Port guard */
    }
    if (index>=7) return 0;
    report_ms=REPORT_DURATION;
    if (session.assigned_gear[index]) {
        session.assigned_gear[index]=0;
        ++session.available_equipment[index];
    } else if (session.available_equipment[index]) {
        session.assigned_gear[index]=1;
        --session.available_equipment[index];
    }
    return show_equipment_inventory(page,palette) ? 1 : -1;
}

/* 17E97, reached from 15C76 when the click is inside DBE0 with 46F5
   set. A carried item goes back to the site's stock. */
int play_remove_equipment(int x,int y)
{
    if (!session.inventory_open) return 0;
    int i=map_carried_column(x,y);
    if (i<0) return 0;
    --session.assigned_gear[i];
    ++session.available_equipment[i];
    report_ms=REPORT_DURATION;
    return show_equipment_inventory(page,palette) ? 1 : -1;
}

/* 17EB8, reached from 15C76 when the click is inside DBE2. An item the
   chief already carries is never taken twice. */
int play_add_equipment(int x,int y)
{
    if (!session.inventory_open) return 0;
    int i=map_stored_column(x,y);
    if (i<0 || session.assigned_gear[i]) return 0;
    ++session.assigned_gear[i];
    --session.available_equipment[i];
    report_ms=REPORT_DURATION;
    return show_equipment_inventory(page,palette) ? 1 : -1;
}

/* 10FC5, the handler of 221C. Up to sixteen phases of 10FD9, the LOOPNE
   ending early once 11BEC has cleared the battle 2B, then 10FA7. */
int play_fight(void)
{
    uint16_t cx=16;                    /* 10FC5 */
    do time_advance(1);                /* 10FCC */
    while (--cx && world.battle);      /* 10FD0 LOOPNE */
    return redraw_after_wait();        /* 10FD7 */
}

/* 12496, before 1D2E2 pops 1FFE. */
int record_dialogue_reply(int accept)
{
    if (!play_speaking()) return 0;
    if (speaker==13) {
        if (!trade_answer(accept==2 ? 3 : accept ? 1 : 2)) return 0;
    } else {
        world.reply=accept==2 ? 3 : accept ? 1 : 2; /* 1241A, 12432, 12453 */
        ++world.offer_index;                        /* 12496 */
    }
    line.action=0;
    return 1;
}

/* Port: direct callers have no window gesture to complete. */
int play_answer(int accept)
{
    /* 12496 has already committed the reply on the menu path. */
    if (play_choice_pending()) {
        if (!record_dialogue_reply(accept)) return 0;
        close_menu(0);
    }
    return play_speak(speaker);
}

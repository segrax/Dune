#include "finale.h"
#include "actors.h"
#include "variant.h"
#include "archive.h"
#include "battle.h"
#include "dialogue.h"
#include "dispatch.h"
#include "map.h"
#include "play.h"
#include "game.h"
#include "hud.h"
#include "intro.h"
#include "location.h"
#include "mixer.h"
#include "music.h"
#include "mirror.h"
#include "phrase.h"
#include "portrait.h"
#include "room.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "transition.h"
#include "travel.h"
#include "troops.h"
#include <stdlib.h>
#include <string.h>

/* LINE holds the dialogue line that started the scene (1A1F7) until the
   first click; REPORT is opcode 0E or 10 in the map's report panel. */
enum { OFF, COURT, SPEECH, LINE, REPORT, END_TITLE, CREDITS };
static int stage, more, paired;
static unsigned section, suffix, elapsed, slide;
static DialogueLine line;
static Movie film;
static int temporary;
/* DS:47DD and 47C4, the last voice that 19ED5 repeats, and whether it
   belongs to the face of the map's report panel. */
static struct {
    unsigned actor, voice, section, place_voice;
    int report;
} last;
/* A court page replaced the map during a scene started there. */
static int left_map;
/* 11707 owns the view: the line that started the scene (1A216), 116FC's
   ending or the first press after 11771 has run it, until the scene's
   restore or play_reset. DOS blocks in the scene's opcodes and in
   1D89B; the window runs finale_tick and finale_next over the base
   state instead. */
static int running;
/* What opcode FFh (11736) left for the caller's restore. */
static struct { int on_map; unsigned elapsed; } ended;

/* 109EF selects movie 14h. At 116E1, 1DDB0 polls while subtracting
   elapsed ticks from 600, including the poll with zero ticks left. */
enum { CREDIT_MOVIE=0x14, CREDIT_WAIT_MS=(600+1)*5 };
static uint8_t outgoing[320*200], incoming[320*200];
static unsigned old_palette[256], new_palette[256];
static unsigned credit_wait, frame_period;
/* 1C108 draw_with_transition for opcode 12: the view before 11498 and
   the one it drew. DOS runs it to the end before reading input again. */
static uint8_t dissolve_old[320*200], dissolve_new[320*200];
static unsigned dissolve_old_colors[256], dissolve_new_colors[256];
static unsigned dissolve_ms;
static int dissolving;

/* 114C9 through 115A7. DOS passes byte ranges to the VGA driver.
   Each of the three ranges begins and ends on a register boundary. */
static const struct { int first, count, steps; } fades[]={
    {0x180/3,0x150/3,40}, {0x129/3,0xe4/3,48}, {0x1e0/3,0x2d/3,32}
};
static int fade_phase, remaining;
static unsigned target[256];

void scene_fade_begin(int phase)
{
    fade_phase=phase;
    remaining=fades[phase].steps;
    int first=fades[phase].first;
    for (int i=first;i<first+fades[phase].count;++i) {
        target[i]=phase==FADE_COURT ? 0 : palette[i];
        if (phase!=FADE_COURT) palette[i]=0;
    }
}

/* DNVGA AD7. Signed division truncates toward zero at every step. */
int scene_fade_step(void)
{
    if (!remaining) return 0;
    int first=fades[fade_phase].first;
    for (int i=first;i<first+fades[fade_phase].count;++i) {
        unsigned rgb=0;
        for (int shift=0;shift<24;shift+=8) {
            int value=(palette[i]>>(shift+2))&63;
            int to=(target[i]>>(shift+2))&63;
            value+=(to-value)/remaining;
            rgb|=(unsigned)((value<<2)|(value>>4))<<shift;
        }
        palette[i]=rgb;
    }
    return --remaining;
}

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

static int picture(const char *name, unsigned sprite, int x, int y)
{
    size_t size;
    uint8_t *sheet=archive_load(name,&size);
    int ok=sheet && sprite_draw_ex(sheet,size,sprite&511,page,palette,x,y,sprite&0x6000,0);
    free(sheet);
    return ok;
}

static int show_pair(void)
{
    paired=1;
    return portrait_pair_begin(page,palette);
}

static void close_pair(void)
{
    if (paired) mirror_close();
    paired=0;
}

/* 114AC. Keep FINAL selected through sprites 0..2, then clear
   the previous caption and portrait before 10F13 pairs the faces. */
static int landscape(void)
{
    size_t size;
    uint8_t *sheet=archive_load("FINAL.HSQ",&size);
    if (!sheet) return 0;
    int ok=1;
    for (int i=0; i<3 && ok; ++i)
        ok=sprite_draw_ex(sheet,size,i,page,palette,0,0,0,0);
    free(sheet);
    if (!ok) return 0;
    erase_caption_and_portrait(page);
    return show_pair();
}

/* 115B7 */
static int credit_cast_title(void)
{
    return picture("FINAL.HSQ",5,0x40,0x34);
}

/* 115C9 through 1164C go through 1097E or 10981, then 1099D or
   109C7. 1167C has cleared the actors present and following. */
static int credit_leto(void)
{
    return draw_palace_location(0x200a,page,palette) && present_cutscene_portrait(0,page,palette);
}

/* 115D4 */
static int credit_jessica(void)
{
    return draw_palace_location(0x2003,page,palette) && present_cutscene_portrait(1,page,palette);
}

/* 115DF */
static int credit_gurney(void)
{
    return draw_palace_location(0x2006,page,palette) && present_cutscene_portrait(4,page,palette);
}

/* 115EA */
static int credit_duncan(void)
{
    return draw_palace_location(0x2004,page,palette) && present_cutscene_portrait(3,page,palette);
}

/* 115F5 */
static int credit_shaddam(void)
{
    return draw_start_location(0x3002,0x280,page,palette) && present_cutscene_portrait(11,page,palette);
}

/* 11603 */
static int credit_feyd(void)
{
    return draw_start_location(0x3002,0x280,page,palette) &&
           position_cutscene_portrait(10,0x3a,page,palette);
}

/* 11617 */
static int credit_harah(void)
{
    return draw_start_location(0x703,0x1180,page,palette) && present_cutscene_portrait(8,page,palette);
}

/* 11625 */
static int credit_thufir(void)
{
    return draw_palace_location(0x2008,page,palette) && present_cutscene_portrait(2,page,palette);
}

/* 11630 */
static int credit_stilgar(void)
{
    return draw_start_location(0x802,0x1080,page,palette) && present_cutscene_portrait(5,page,palette);
}

/* 1163E */
static int credit_kynes(void)
{
    return draw_start_location(0x1005,0x3f80,page,palette) && present_cutscene_portrait(6,page,palette);
}

/* 1164C */
static int credit_chani(void)
{
    return draw_start_location(0x803,0x1080,page,palette) && present_cutscene_portrait(7,page,palette);
}

/* 1095D */
static int credit_paul(void)
{
    return present_desert_paul(page,palette);
}

/* 109AD draws BACK list 153Ah into the page for the Baron. */
static int credit_baron(void)
{
    for (int i=0; i<3; ++i) {
        const SpritePlacement *p=&baron_backdrop[i];
        if (!picture("BACK.HSQ",p->sprite,p->x,p->y)) return 0;
    }
    return position_cutscene_portrait(9,0x52,page,palette);
}

/* 109F5 */
static int start_book_credits(void)
{
    frame_period=movie_ticks(CREDIT_MOVIE)*5;
    return frame_period && movie_open(&film,movie_name(CREDIT_MOVIE),palette) &&
           movie_next(&film,page,palette)==1;
}

/* CS 165A contains offsets to callbacks. Resolve only known offsets. */
static int credit_picture(unsigned callback)
{
    static const struct { uint16_t offset; int (*draw)(void); } routines[]={
        {0x15b7,credit_cast_title}, {0x095d,credit_paul}, {0x15c9,credit_leto},
        {0x15d4,credit_jessica}, {0x15df,credit_gurney}, {0x15ea,credit_duncan},
        {0x15f5,credit_shaddam}, {0x1603,credit_feyd}, {0x1617,credit_harah},
        {0x1625,credit_thufir}, {0x1630,credit_stilgar}, {0x163e,credit_kynes},
        {0x164c,credit_chani}, {0x09ad,credit_baron}, {0x09f5,start_book_credits},
        {0x14ac,landscape}
    };
    for (size_t i=0;i<sizeof routines/sizeof *routines;++i)
        if (routines[i].offset==callback) return routines[i].draw();
    return 0;
}

void finale_close(void)
{
    close_pair();
    if (stage) {
        /* The report face of the map stays with the contact that 11762
           reopens. */
        if (!finale_on_map()) portrait_close();
        if (session.scripted_scene) remove_timed_callback(TIMED_SCENE_BLINK);
        if (temporary) {
            world.room=session.saved_room;
            session.room_state=session.saved_room_state;
        }
        reset_game_pause();
        session.scripted_scene=0;
        session.cast_list=0;
    }
    movie_close(&film);
    stage=OFF;
    running=0;
    dissolving=0;
    left_map=0;
    last.report=0;
    ended.on_map=0;
    ended.elapsed=0;
}

void finale_enter(void)
{
    running=1;
}

void finale_leave(void)
{
    running=0;
}

int finale_running(void)
{
    return running;
}

int finale_credits(void)
{
    return stage==CREDITS;
}

int finale_transition(void)
{
    return dissolving;
}

/* The scene is showing the report panel of the map, which 11736 leaves
   in place. */
int finale_on_map(void)
{
    if (!stage) return ended.on_map;
    return (stage==LINE || stage==REPORT) && last.report && !left_map;
}

unsigned finale_elapsed(void)
{
    return stage ? elapsed : ended.elapsed;
}

/* 116D6 blocks the timer callbacks during the two halves of 3Ah. */
static void credit_fade(unsigned age)
{
    memcpy(page,incoming,sizeof incoming);
    memcpy(palette,new_palette,sizeof new_palette);
    transition_draw(0x3a,age,0,outgoing,old_palette,page,palette);
}

static int credit(void)
{
    movie_close(&film);
    if (slide>=sizeof credit_slides/2) return -1;
    unsigned callback=word(credit_slides+2*slide);
    if (callback==65535) {
        finale_close();
        return 0;
    }
    stage=CREDITS;
    credit_wait=CREDIT_WAIT_MS;
    memcpy(outgoing,page,sizeof outgoing);
    memcpy(old_palette,palette,sizeof old_palette);
    session.scripted_scene=0;
    world.followers=0;
    world.present=0;
    memset(page,0,sizeof page);
    if (!credit_picture(callback)) return -1;
    ++slide;
    world.credits_phrase = (uint16_t)(288+slide);
    if (!text_credit(page,palette,world.credits_phrase)) return -1;
    memcpy(incoming,page,sizeof incoming);
    memcpy(new_palette,palette,sizeof new_palette);
    credit_fade(0);
    return 1;
}

static int background(int actor)
{
    /* 46EB stays set over a page that a scene started on the map draws;
       only the report panel's ending (11762) belongs to the map. */
    if (world.current_view&128) left_map=1;
    if (world.mode!=128) return travel_background(page,palette);
    return location_draw(page,palette,world.site,world.room,actor);
}

/* 11392 set_scene_menu: 2220 names 1FBA, Continue alone. */
static void set_scene_menu(void)
{
    ui.scene_table=MENU_SCENE;
}

/* 11399 set_scene_dialogue_menu: 2220 names 1FAE, Continue and What?. */
static void set_scene_dialogue_menu(void)
{
    ui.scene_table=MENU_SCENE_DIALOGUE;
}

/* 12EBF set_scripted_scene_menu: bp=[2220], bx=0F66, 1D338. The table
   is level FCh, so it replaces the chief or conversation menu. */
void set_scripted_scene_menu(void)
{
    set_command_menu(ui.scene_table,CLOSE_NONE,0xff);
}

/* 12EB2 prepare_location_panel ends in 12EBF while 4774 is set. */
static int scene_panel(void)
{
    if (!hud_draw(page,palette,0,world.room)) return -1;
    set_scripted_scene_menu();
    return 1;
}

/* 19ED5 repeat_last_voice: the face is aligned when 47C4 is below 10h,
   as it is for every scene speaker and the 0Fh of the map's report;
   idle resets and 47DD restarts. */
static int repeat_last_voice(void)
{
    if (portrait_repeat(last.actor,last.voice,last.section,last.place_voice,page)) {
        elapsed=0;
        if (last.report) {
            map_chief_step(page,palette);
            return 1;
        }
        if (portrait_step(0,page,palette)<0) return -1;
    }
    return 1;
}

/* 11707 calls 19ED5 for a pointer in rect 1B56 (row 1) while [2220] is
   1FAE, before reading the opcode. 1D89B hands it every click while
   4774 is set, whatever the screen. */
int finale_repeat(int x,int y)
{
    if (ui.scene_table!=MENU_SCENE_DIALOGUE || command_row(x,y)!=1) return 0;
    return repeat_last_voice();
}

/* 1A0C5 leaves 47C4 and 47DD on every line spoken, which 19ED5 replays. */
void finale_record_line(unsigned actor,unsigned voice,unsigned voice_section,unsigned place_voice,int report)
{
    last.actor=actor;
    last.voice=voice;
    last.section=voice_section;
    last.place_voice=place_voice;
    last.report=report;
}

/* 1A0C5 for a line the scene itself speaks. */
static void record_voice(int report)
{
    last.actor=line.actor;
    last.voice=line.voice;
    last.section=suffix;
    last.place_voice=0;
    last.report=report;
}

/* 137B5 for 13AF9: the room without its figures. */
static int draw_location_view(uint8_t *screen)
{
    (void)screen;
    return background(-1);
}

/* 19FD8..1A0E2 for the line the scan left in SI: 188AF present_phrase,
   or 188D2 for a later section, with 28E7 as 1A0F1 left it. */
static int present_line_phrase(void)
{
    phrase_select_line(&line);                     /* 19FF7 */
    uint8_t captions=ui.captions;
    ui.captions=(uint8_t)mixer_caption_mode(line.offset,section);
    int shown=section ? present_phrase_section(section)      /* 188D2 */
                      : present_phrase((uint16_t)(0x800|line.phrase)); /* 1A03B 188AF */
    ui.captions=captions;
    suffix=phrase_suffix;
    more=session.phrase_next!=0;                   /* 47B6 */
    return shown;
}

/* 19FD8 scan_dialogue_lines, for a page of the line 113E4 selected.
   Outside the map (46EB clear) the backdrop is prepared and the face
   loaded (191A0); 188AF draws the phrase and 1A0AA presents the face
   (1978E) and its voice. On the map neither, and 188AF puts the phrase
   in the report rect. */
static int speech(void)
{
    /* 18A54 erase_previous_phrase. */
    portrait_caption(page,palette,NULL,2);
    if (world.current_view&128) {
        stage=REPORT;
        if (!present_line_phrase()) return -1;
        portrait_start_voice(line.actor,line.voice,suffix,0);
        record_voice(1);
        set_scripted_scene_menu();
        return 1;
    }
    /* 1913B. Outside the ending, the chief of opcodes 0E and 10 keeps the
       face of the selected chief (4758 indexed by 476C). */
    unsigned chief=line.actor==15 && world.stage!=200 ? troop_for_actor(15) : 0;
    portrait_close();
    if (!prepare_dialogue_backdrop(page,draw_location_view) ||
        !portrait_load(chief ? 14 : (int)line.actor,chief,page,palette)) return -1; /* 19FF3 191A0 */
    stage=SPEECH;
    if (!present_line_phrase()) return -1;         /* 1A03B 188AF */
    if (!portrait_present(line.voice,suffix,page,palette)) return -1; /* 1A0AA 1978E */
    record_voice(0);
    return scene_panel();
}

/* 113B6 on the map (46EF set, so 18CCD keeps the report panel open and
   takes rect 2244): start_dialogue_voice restarts the voice on the report
   face, then 188AF present_phrase draws the phrase. With 46EB bit 6 from
   opcode 0E it goes to 180DF and the overview pops up; opcode 10 has
   closed the overview and outlined rect 18E9 (113AA). */
static int report_speech(int outline)
{
    if (outline && !map_scene_report(page)) return -1; /* 113AA */
    stage=REPORT;
    if (!present_line_phrase()) return -1;         /* 113B6 188AF */
    portrait_start_voice(14,line.voice,suffix,0);
    record_voice(1);
    /* 1A0C5: actor 15 is below 10h, so 12EBF redraws [2220]. */
    set_scripted_scene_menu();
    return 1;
}

static void blink_scene_indicator(void);

/* 199BE, the portrait timer of 10F13's pair, period 16. mirror.c steps
   both faces; the fade owns the DAC, so their colours go elsewhere. */
static unsigned pair_ticks;
static int pair_failed;

static void pair_timer(void)
{
    if (paired && !portrait_pair_step(page,new_palette,++pair_ticks*80)) pair_failed=1;
}

/* 11556: DNVGA 3951h moves the range one step, AL=46D7h steps left. */
static void ending_fade_step(void)
{
    scene_fade_step();
}

/* 11566. With 227Dh set 1E353 polls 1DD63 between the 16-tick steps,
   which runs the timer list; a skip ends one wait, not the loop. */
static void ending_fade(void)
{
    ++ui.opening;                                         /* 11566 */
    do call_with_minimum_delay(ending_fade_step,0x10);    /* 1156A..11570 */
    while (remaining);                                    /* 11573 */
    --ui.opening;                                         /* 11579 */
}

/* 1C108 with transition 22h and BP=0F66h: DNVGA 3921h rolls the page
   in while it spins on CE7Ah, holding the timed callbacks (DCE6h). */
static void roll_epilogue(void)
{
    runtime.menu_transition=0x80;                         /* 1C108 */
    for (unsigned ms=0;;ms+=5) {
        memcpy(page,incoming,sizeof incoming);
        memcpy(palette,new_palette,sizeof new_palette);
        if (ms>=ROLL_MS) break;                           /* 1C12A, 1C12D */
        transition_draw(0x22,ms,0,outgoing,old_palette,page,palette);
        wait_irq();
    }
    runtime.menu_transition=0;                            /* 1C131 */
}

/* 114C9, opcode 14h. DOS blocks here until the title has faded in. */
static int play_ending(void)
{
    remove_timed_callback(TIMED_SCENE_BLINK);             /* 114CC */
    stage=END_TITLE;
    pair_failed=0;
    if (paired) {
        pair_ticks=elapsed/80;
        if (!add_timed_callback(16,0x99be,pair_timer)) return -1;
    }
    scene_fade_begin(FADE_COURT);                         /* 114DA 1157E, 28h steps */
    ending_fade();                                        /* 114DD */
    remove_timed_callback(0x99be);
    if (pair_failed || !landscape()) return -1;           /* 114E3 1C097(114AC) */
    pair_ticks=0;
    if (!add_timed_callback(16,0x99be,pair_timer)) return -1; /* 10F13 */
    scene_fade_begin(FADE_LANDSCAPE);                     /* 114F4 1157E, 30h steps */
    ending_fade();                                        /* 114FE */
    remove_timed_callback(0x99be);                        /* 11501 19B8B */
    close_pair();
    if (pair_failed) return -1;
    memcpy(outgoing,page,sizeof outgoing);
    memcpy(old_palette,palette,sizeof old_palette);
    memset(page,143,320*152);                             /* 1150D 38DDh */
    if (!picture("FINAL.HSQ",3,52,0)) return -1;          /* 1151F */
    memcpy(incoming,page,sizeof incoming);
    memcpy(new_palette,palette,sizeof new_palette);
    roll_epilogue();                                      /* 11527 */
    wait_ticks(0x12c);                                    /* 1152D */
    if (!picture("FINAL.HSQ",4,90,64)) return -1;         /* 11546 */
    /* The sprite loader reapplies the sheet palette. */
    scene_fade_begin(FADE_TITLE);                         /* 1153A 1157E, 20h steps */
    ending_fade();                                        /* 11550 */
    elapsed=0;
    return add_timed_callback(0x64,TIMED_SCENE_BLINK,blink_scene_indicator) ? 1 : -1; /* 1178E */
}

/* 1AD5E select_scene_music. The window owns the music driver, so the
   request waits there until finale_music takes it. */
static int music_request;

void finale_request_music(void)
{
    music_request=1;
}

int finale_music(void)
{
    int request=music_request;
    music_request=0;
    return request;
}

/* 11736 scene_restore_after_script: remove_timed_callback(176B), DS:4
   and 46E0 from 4776, 4774=0, fade_out_music unless stage 48h and
   reset_game_pause. 477A stays on the FFh, so the Continue row of a
   [2220] that 16A80 installs later comes back here, and 4778 stays. The caller restores
   the view: 11762 reopens the troop contact on the map without drawing
   it, else 1175F redraws the location. */
static int scene_restore_after_script(void)
{
    int on_map=stage ? finale_on_map() : 1;
    unsigned age=stage ? elapsed : 0;
    unsigned pointer=session.scene, cast=session.cast_list;
    finale_close();  /* takes 176B out of the list */
    world.room=session.saved_room;
    session.room_state=session.saved_room_state;
    session.scripted_scene=0;
    if (world.stage!=0x48) music_fade_out();
    reset_game_pause();
    session.scene=(uint16_t)pointer;
    session.cast_list=(uint16_t)cast;
    ended.on_map=on_map;
    ended.elapsed=age;
    return 0;
}

static int advance_story_scene(void);

/* 113DB scene_enter_current_room, opcode 04: set_scene_menu,
   12DB1 enter_location (play.c, its 12EB2 takes 12EBF while 4774 is set)
   and the next opcode at once. Port: STAGE and LEFT_MAP are the
   finale's view state. */
static int scene_enter_current_room(void)
{
    set_scene_menu();
    stage=COURT;
    if (world.current_view&128) left_map=1;
    if (!enter_location()) return -1;
    return advance_story_scene();
}

/* 113C8 scene_select_room, opcode 00: DS:4 is the room, 4778 the cast
   list and 477A moves past it, then 113DB. */
static int scene_select_room(void)
{
    unsigned pos=session.scene;
    if (pos+2>SCENES_END || pos+2+story_scenes[pos+1-SCENES_START]>SCENES_END) return -1;
    world.room=story_scenes[pos-SCENES_START];
    session.cast_list=(uint16_t)(pos+1);
    session.scene=(uint16_t)(pos+2+story_scenes[pos+1-SCENES_START]);
    return scene_enter_current_room();
}

/* 19761 scan_actor_list_seven: 47C4 is the actor and slot 7 of its
   list the line, presented by 19FD8. With no line 19F9C sets CF and
   returns, and 1D8AB ignores it: the click ends there. */
static int scan_actor_list_seven(unsigned actor)
{
    int result=dialogue_event(actor,7,&line);
    if (result<=0) return result<0 ? -1 : 1;
    section=0;
    return speech();
}

/* 113E4 scene_select_speaker, opcode 02: set_scene_dialogue_menu and
   erase_previous_phrase. Another speaker over a zoomed room (47A4
   negative) has 12DB1 redraw the room in the back buffer first. */
static int scene_select_speaker(void)
{
    unsigned pos=session.scene;
    if (pos>=SCENES_END) return -1;
    set_scene_dialogue_menu();
    erase_previous_phrase(page);                         /* 113E8 18C8A */
    unsigned actor=story_scenes[pos-SCENES_START];
    session.scene=(uint16_t)(pos+1);
    if (actor!=session.speaker && (session.room_flags&0x80)) {
        stage=COURT;
        if (world.current_view&128) left_map=1;
        if (!enter_location()) return -1;
    }
    return scan_actor_list_seven(actor);
}

/* 1140B scene_show_portrait, opcode 06: set_scene_menu, 47C4 is the
   actor, 1978E present_actor_portrait draws the face over the room,
   stop_portrait_animation, and the next opcode at once. */
static int scene_show_portrait(void)
{
    unsigned pos=session.scene;
    if (pos>=SCENES_END || story_scenes[pos-SCENES_START]>15) return -1;
    unsigned actor=story_scenes[pos-SCENES_START];
    set_scene_menu();
    session.scene=(uint16_t)(pos+1);
    session.speaker=(uint16_t)actor;
    portrait_close();
    if (!portrait_open((int)actor,-1,0,0,page,palette)) return -1;
    stage=COURT;
    return advance_story_scene();
}

/* 11498, drawn by 1C108 into the back buffer: 113C8, whose chain stops
   on the 08 behind the cast, clears E8, fills 1152 with FFh, draws the
   companion icons and 11B4C present_chani_and_paul. */
static int draw_room_with_pair(void)
{
    if (scene_select_room()<0) return -1;
    world.panel_frame=0;
    memset(world.companions,255,sizeof world.companions);
    if (scene_panel()<0 || !show_pair()) return -1;
    return 1;
}

/* 1148D scene_fade_to_room, opcode 12: set_scene_menu, then 1C108
   draw_with_transition(10h,11498). DCE6 is 80h while 11498 draws, so
   no menu transition is left pending, and the dissolve runs from the
   view on screen to the new one; finale_tick plays it. */
static int scene_fade_to_room(void)
{
    set_scene_menu();
    memcpy(dissolve_old,page,sizeof dissolve_old);
    memcpy(dissolve_old_colors,palette,sizeof dissolve_old_colors);
    runtime.menu_transition=0x80;
    int result=draw_room_with_pair();
    runtime.menu_transition=0;
    if (result<0) return -1;
    memcpy(dissolve_new,page,sizeof dissolve_new);
    memcpy(dissolve_new_colors,palette,sizeof dissolve_new_colors);
    dissolving=1;
    dissolve_ms=0;
    transition_draw(0x10,0,0,dissolve_old,dissolve_old_colors,page,palette);
    return 1;
}

/* 11707 advance_story_scene. Each opcode is a byte offset into the near
   jump table at 11475; 00, 04 and 06 come straight back here, and only
   08 waits for the next click. */
static int advance_story_scene(void)
{
    if (finale_repeat(runtime.pointer_x,runtime.pointer_y)) return 1;
    runtime.enter_key=0;   /* 1171A: CE9D, a held Enter lets go */
    unsigned pos=session.scene;
    if (pos<SCENES_START || pos>=SCENES_END) return -1;
    unsigned op=story_scenes[pos-SCENES_START];
    /* 11727. 11736 is entered with 477A still on the FFh. */
    if (op==0xff) return scene_restore_after_script();
    session.scene=(uint16_t)(pos+1);
    switch (op) {
    case 0x00:
        return scene_select_room();
    case 0x02:
        return scene_select_speaker();
    case 0x04:
        return scene_enter_current_room();
    case 0x06:
        return scene_show_portrait();
    case 0x08:
        return 1;
    case 0x0e:
    case 0x10: {
        /* 113A0 sets the dialogue menu and 46EB bit 6 for 180DF; 113AA
           keeps [2220], closes the overview (158FA) and outlines rect
           18E9. Both then present the line of chief 0Fh. The scene of
           1A1F7 before stage 20 (12F8) is only reached from the map's
           order menus, so the room path of speech serves the other
           scenes. */
        if (op==0x0e) set_scene_dialogue_menu();
        int report=(world.current_view&128)!=0;   /* 46EB */
        if (op==0x0e && report) session.display_flags|=0x40; /* 113A0 */
        int result=dialogue_event(15,7,&line);  /* 113BC 19761 */
        if (result<0) return -1;
        if (!result) {
            /* 19F9C: no line, and 113BF..113C5 run on. Port: 19EFD's
               voice of a stale 4780 is not replayed. */
            clear_previous_phrase();               /* 113C2 19901 */
            return 1;
        }
        section=0;
        if (report) return report_speech(op==0x10);
        return speech();
    }
    case 0x0a:
    case 0x0c: {
        /* 11422 scene_sunset and 11442 scene_chani_closeup. */
        set_scene_menu();
        if (op==10 && game_phase()<13) time_advance(13-game_phase());
        const SpritePlacement *pose=&court_poses[op==12].pose;
        portrait_close();
        stage=COURT;
        memset(page,0,sizeof page);
        return background(-1) &&
            picture("CHANKISS.HSQ",pose->sprite,pose->x,pose->y) ? scene_panel() : -1;
    }
    case 0x12:
        return scene_fade_to_room();
    case 0x14:
        portrait_close();
        return play_ending();
    case 0x16:
        portrait_close();
        slide=0;
        return credit();
    default:
        return -1;
    }
}

/* Clicks reach 11707 here. The pages of a long phrase, the credits and
   the ending's fades and pictures come first. */
int finale_next(void)
{
    /* The Continue row with no scene active reads the FFh that 477A was
       left on, also after a load, which leaves 477A and 4776. Before
       any scene 1E594 has zeroed 477A and DOS jumps through the table
       entry for CS:0 (B8h, 157E8h) into the middle of a routine; the
       port leaves the view as it is instead. */
    if (!stage && !session.scene) {
        ended.on_map=1;
        ended.elapsed=0;
        return 0;
    }
    if (dissolving) return 1;  /* 1C108 reads no input */
    if (stage==CREDITS) {
        if (elapsed<SCENE_FADE_MS) credit_fade(SCENE_FADE_MS);
        if (!portrait_align(page)) return -1;  /* 116EC */
    }
    elapsed=0;
    close_pair();
    if (stage==CREDITS) {
        portrait_close();
        return credit();
    }
    if (stage==SPEECH && more) {
        ++section;
        return speech();
    }
    if (stage==REPORT && more) {
        ++section;
        return report_speech(0);
    }
    /* With no scene active 477A is wherever the last one left it,
       normally its FFh. The face of the line that started the scene, or
       of the report panel, stays until an opcode replaces it. */
    return advance_story_scene();
}

/* 1176B blink_scene_indicator. 12EBF and the menu draw read 4775. */
static void blink_scene_indicator(void)
{
    session.scene_blink^=255;
}

/* 11771 start_story_scene: 477A=AX, 4778=0, inc 4774, pause_game_time,
   select_scene_music, 4776 saves DS:4 and 46E0, add_timed_callback(64h,
   176B). It runs no opcode; 1D89B gives the next click to 11707. A line
   of a running scene that reaches a milestone only moves 477A, so the
   opcode in progress keeps its page. */
int start_story_scene(unsigned offset)
{
    if (offset<SCENES_START || offset>=SCENES_END) return -1;
    session.scene = (uint16_t)(offset);
    session.cast_list=0;
    ++session.scripted_scene;
    pause_game_time();
    finale_request_music();
    session.saved_room=world.room;
    session.saved_room_state=session.room_state;
    add_timed_callback(0x64,TIMED_SCENE_BLINK,blink_scene_indicator);
    temporary=offset!=SCENES_START;
    if (!stage) {
        ended.on_map=0;
        ended.elapsed=0;
        stage=COURT;
    }
    return 1;
}

/* 116FC commit_location_change, where 14078 jumps for 3002h: stage
   C8h, AX=128Fh, 11771 and then 11707 at once. */
int finale_begin(void)
{
    world.stage=200;
    if (start_story_scene(SCENES_START)<0) return -1;
    return advance_story_scene();
}

/* 1A216 started the scene from the line on screen. Its face and the
   menu of 12EBF stay until the first click reaches 11707. */
void finale_hold(unsigned actor,unsigned voice,unsigned voice_section,unsigned place_voice,int report)
{
    if (!session.scripted_scene) return;
    last.actor=actor;
    last.voice=voice;
    last.section=voice_section;
    last.place_voice=place_voice;
    last.report=report;
    left_map=0;
    more=0;
    stage=LINE;
    elapsed=0;
    update_command_hover();
}

int finale_tick(unsigned elapsed_ms)
{
    if (!stage) return 0;
    if (stage==END_TITLE) return 1;
    if (dissolving) {
        /* 1C108 holds the timed callbacks until the copy to the front. */
        dissolve_ms+=elapsed_ms;
        memcpy(page,dissolve_new,sizeof dissolve_new);
        memcpy(palette,dissolve_new_colors,sizeof dissolve_new_colors);
        if (dissolve_ms<DISSOLVE_MS) {
            transition_draw(0x10,dissolve_ms,0,dissolve_old,dissolve_old_colors,page,palette);
            return 1;
        }
        dissolving=0;
        elapsed_ms=dissolve_ms-DISSOLVE_MS;
    }
    /* 1176B runs from 1D9D2 every 64h ticks; 1D50F repaints the row. */
    if (stage==SPEECH || stage==COURT || stage==LINE || stage==REPORT) update_command_hover();
    unsigned before=elapsed;
    elapsed+=elapsed_ms;
    if (paired && stage!=CREDITS && !portrait_pair_step(page,palette,elapsed)) return -1;
    if (stage==SPEECH && portrait_step(elapsed,page,palette)<0) return -1;
    if ((stage==LINE || stage==REPORT) && finale_on_map()) map_chief_step(page,palette);
    else if (stage==LINE && !last.report && portrait_step(elapsed,page,palette)<0) return -1;
    if (stage==CREDITS) {
        if (before<SCENE_FADE_MS) credit_fade(elapsed);
        if (elapsed<SCENE_FADE_MS) return 1;
        unsigned age=elapsed-SCENE_FADE_MS;
        unsigned portrait_ms=age<credit_wait ? age : credit_wait;
        if (paired) {
            if (!portrait_pair_step(page,palette,age)) return -1;
        } else if (portrait_step(portrait_ms,page,palette)<0) return -1;
        if (film.data) {
            /* 1CA59 starts the HNM clock before the fade. The first
               call to 10A23 therefore displays frame two right away. */
            unsigned due=2+age/frame_period;
            while ((unsigned)film.shown<due) {
                if (movie_next(&film,page,palette)!=1) return -1;
                if (film.offset==film.size) {
                    /* 116E7 checks the end marker after each full wait. */
                    unsigned end=(film.shown-2)*frame_period;
                    credit_wait=(1+end/CREDIT_WAIT_MS)*CREDIT_WAIT_MS;
                    movie_close(&film);
                    break;
                }
            }
        }
        if (!film.data && age>=credit_wait && slide<16) return finale_next();
    }
    return 1;
}

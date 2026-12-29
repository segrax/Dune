/* Emit native reaction cases for tools/check_reaction.py: 13551
   show_reaction_menu, 193DF begin_dialogue (whose 19409 190BD installs
   1F7E) and the line actions of 1A1E8..1A30A that run_action handles
   (3 1A1F7, 4/5 1A244/1A248, 6 1A1E8, 10 1A25B, 11 1A219, 12 1A235, 14
   1A1ED).

   The probe includes dialogue.c for run_action and story.c with
   start_story_scene renamed to a recorder that only stores 477A, the
   presentation boundary check_story.py stops at (11774).

   A case is tag 1, the operation (0 13551, 1 193DF, 2 an action), its
   argument (the action and the line's first byte), then DS:0000..3CBB,
   Session at 46D6, DCE4..DCE8, the drawn rows, the dialogue flags
   script_data (DS:AA76) and the history CS:00AA. The result is the C
   return code, whether a slide (1D280) ran, DCE4..DCE8, the rows, DS,
   Session, script_data and the history. 47E4 is written as DOS keeps
   it, the record address 1984+10*row+2 rather than the row. The trace
   starts with the condition table (3000:0); tag 0 ends it. */
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include "init.h"
#include "text.h"
#include "actors.h"
#include "timegame.h"
#include "dispatch.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int rec_scene(unsigned offset)
{
    session.scene=(uint16_t)offset;            /* 11771 477A */
    return 1;
}
#define start_story_scene rec_scene
#include "../src/dialogue.c"
/* story.c parameters named latitude shadow a dialogue.c global. */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4459)
#endif
#include "../src/story.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#undef start_story_scene

enum { GESTURES=0x1984 };

static uint32_t seed=0x6b1d07u;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static const uint16_t tables[]={
    MENU_CONVERSATION,MENU_CHOICE,MENU_BOOK,MENU_GEAR,MENU_SIGHTING,MENU_DANGER,
    MENU_STRATEGY,MENU_CHIEF,MENU_GLOBE,MENU_TRANSMISSION_LIST,MENU_MIRROR,MENU_EXIT,
    MENU_OPTIONS,MENU_ROOM
};
enum { TABLES=sizeof tables/sizeof tables[0] };

/* Close handlers that are a RET in DOS (10F66, 1D917). */
static void randomize_stack(void)
{
    unsigned depth=1+rnd(6);
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    for (unsigned i=1;i<7;++i) {
        ui.menu_stack[i].table=tables[rnd(TABLES)];
        ui.menu_stack[i].close=rnd(2) ? CLOSE_NONE : NEAR_RETN;
    }
    ui.menu_top=(uint16_t)(0x21be+4*(depth-1));
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
}

static unsigned gesture_count;
static uint16_t gesture_phrase[64];

/* Session with 47E4 as DOS stores it. */
static void emit_session(void)
{
    Session copy=session;
    copy.action_detail=(uint16_t)(GESTURES+10*session.action_detail+2);
    fwrite(&copy,1,sizeof copy,stdout);
}

static void emit_menus(void)
{
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
}

static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    emit_session();
    emit_menus();
    fwrite(script_data,1,sizeof script_data,stdout);
    fwrite(story_history,1,sizeof story_history,stdout);
}

static World initial;
static uint8_t initial_script[sizeof script_data];
static uint8_t initial_history[sizeof story_history];

static void one_case(unsigned op)
{
    world=initial;
    memcpy(script_data,initial_script,sizeof script_data);
    memcpy(story_history,initial_history,sizeof story_history);
    randomize_stack();
    play_menu_transition();
    runtime.pointer_x=runtime.pointer_y=0;   /* DC36 */
    runtime.ticks=(uint16_t)rnd(65536);      /* CE7A */
    unsigned who=rnd(16);
    session.speaker=(uint16_t)who;
    session.reaction=(uint8_t)rnd(3);
    session.scripted_scene=(uint8_t)(rnd(4)==0 ? 1+rnd(2) : 0);
    session.dialogue_group=(uint16_t)rnd(65536);
    session.next_line=(uint16_t)rnd(65536);
    session.phrase_next=(uint16_t)(rnd(2) ? 0 : rnd(65536));
    session.skip_mask=(uint8_t)rnd(256);
    session.end_dialogue=(uint8_t)rnd(3);
    session.response=(uint8_t)rnd(256);
    session.choice=(uint8_t)rnd(256);
    session.scene=(uint16_t)rnd(65536);
    session.action=(uint16_t)rnd(65536);
    session.action_detail=(uint16_t)rnd(gesture_count);
    session.actor_offset=(uint16_t)rnd(65536);
    /* 47D0, the merchant's face variant that 1A276 adds, is portrait.c's
       (portrait_open applies it, check_portrait.py). */
    ((uint8_t *)&session)[0x47d0-0x46d6]=0;
    world.dialogue_status=(uint8_t)rnd(256);
    world.met=(uint16_t)rnd(65536);
    world.contacted=(uint16_t)rnd(65536);
    if (rnd(2)) world.present|=0x1000; else world.present&=0xefff;
    world.actors[12].flags=(uint8_t)rnd(256);
    world.actors[who].flags=(uint8_t)rnd(256);
    world.story_flags=(uint8_t)rnd(256);
    world.reply=(uint8_t)rnd(256);
    ui.danger_menu[2].text=(uint16_t)(ui.danger_menu[2].text|(rnd(2) ? MENU_DISABLED : 0));
    ui.caption.flags=(uint16_t)rnd(65536);
    ui.portrait.flags=(uint16_t)rnd(65536);
    unsigned action=0, line=0;
    if (op==0) {
        static const uint8_t events[]={3,4};
        world.event=(uint8_t)(rnd(3)==0 ? events[rnd(2)] : rnd(4)==0 ? 100+rnd(156) : rnd(100));
    } else if (op==2) {
        static const uint8_t actions[]={3,4,5,6,10,11,12,14};
        action=actions[rnd(sizeof actions)];
        line=(rnd(2) ? 0x80 : 0)|action;
        world.stage=(uint8_t)(rnd(5)==0 ? 0 : rnd(4)==0 ? rnd(256) : rnd(109));
        world.stage_days=(uint8_t)rnd(256);
        world.final_assault_stage=(uint8_t)rnd(256);
        session.phrase=(uint16_t)(rnd(4) ? gesture_phrase[rnd(gesture_count)] : rnd(0xfffe));
    }
    putchar(1);
    putchar((int)op);
    putchar((int)action);
    putchar((int)line);
    emit_state();
    put_word((uint16_t)runtime.ticks);
    int result=0;
    if (op==0) result=show_reaction_menu();
    else if (op==1) result=dialogue_begin(who);
    else run_action(action,line&0x80);
    int slide=(int8_t)runtime.menu_transition>0 ? 0 : play_menu_transition();
    putchar(result&255);
    putchar(slide);
    emit_state();
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    dialogue_bootstrap();
    time_reset();
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    for (gesture_count=0;gesture_count<64;++gesture_count) {
        uint16_t phrase=(uint16_t)(ds[GESTURES+10*gesture_count]|ds[GESTURES+10*gesture_count+1]<<8);
        if (phrase==0xffff) break;
        gesture_phrase[gesture_count]=phrase;
    }
    if (!gesture_count) return 1;
    uint16_t size=(uint16_t)conditions.size;
    if (size!=conditions.size) return 1;
    put_word(size);
    fwrite(conditions.bytes,1,size,stdout);
    initial=world;
    memcpy(initial_script,script_data,sizeof script_data);
    memcpy(initial_history,story_history,sizeof story_history);
    for (unsigned i=0;i<3000;++i) one_case(i%3);
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

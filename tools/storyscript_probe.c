/* Emit native story script clicks for check_storyscript.py.

   The probe includes finale.c for advance_story_scene and its opcode
   routines. Every scene of 128F..1391 (each start after an FFh) runs
   from start_story_scene, one click at a time through 11707, until its
   FFh restore or the ending's opcode 14h; each scene runs PASSES times
   from random 47C4, 47A4, 2220, DS:2, FB, 2A, E8, 1152, 479E and repeat
   row states, which the clicks also redraw at random. The drawing, the
   faces and the dialogue scan are stubbed. Per click the trace holds the
   state before, the repeat row, whether a line was found, the state
   after and the events: 'L' at
   enter_location, 'D' at dialogue_event with the
   actor, 'F' at portrait_open or portrait_load, 'K' at a background without figures,
   'Q' at the pair of 10F13, 'W' at the dissolve with its type, 'T' per
   time slot, 'e' at erase_previous_phrase, 'R' at the repeated voice,
   'X' at remove_timed_callback and 'M' at the music fade. A line found
   by dialogue_event (2 in 3) ends the recording for that click: its
   page is the dialogue's and the portrait's, not the script's. The face
   closes in portrait_close, which is stubbed with the faces: DOS closes
   it inside the stubbed 12DB1, 1978E and drawing. */
#define dialogue_event probe_dialogue_event
#define location_draw probe_location_draw
#define travel_background probe_travel_background
#define battle_draw probe_battle_draw
#define battle_backdrop probe_battle_backdrop
#define hud_draw probe_hud_draw
#define set_command_menu probe_set_command_menu
#define portrait_open probe_portrait_open
#define portrait_close probe_portrait_close
#define portrait_load probe_portrait_load
#define portrait_present probe_portrait_present
#define portrait_caption probe_portrait_caption
#define portrait_start_voice probe_portrait_start_voice
#define portrait_repeat probe_portrait_repeat
#define portrait_pair_begin probe_portrait_pair_begin
#define sprite_draw_ex probe_sprite_draw_ex
#define transition_draw probe_transition_draw
#define map_scene_march_prompt probe_map_scene_march_prompt
#define map_scene_report probe_map_scene_report
#define present_phrase probe_present_phrase
#define present_phrase_section probe_present_phrase_section
#define erase_previous_phrase probe_erase_previous_phrase
#define time_advance probe_time_advance
#define music_fade_out probe_music_fade_out
#define remove_timed_callback probe_remove_timed_callback
#define command_row probe_command_row
#define present_entry_view probe_present_entry_view
#define save_entry_view probe_save_entry_view
#define enable_outdoor_sky probe_enable_outdoor_sky
#define begin_reactions probe_begin_reactions
#define enter_location probe_enter_location
#include "../src/finale.c"
#undef remove_timed_callback
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

_Static_assert(offsetof(World,ticks)==2 && offsetof(World,room)==4 &&
               offsetof(World,stage)==0x2a && offsetof(World,panel_frame)==0xe8 &&
               offsetof(World,current_view)==0xfb && offsetof(World,companions)==0x1152 &&
               offsetof(Session,room_state)==0x46e0-0x46d6 &&
               offsetof(Session,saved_room)==0x4776-0x46d6 &&
               offsetof(Session,saved_room_state)==0x4777-0x46d6 &&
               offsetof(Session,cast_list)==0x4778-0x46d6 &&
               offsetof(Session,scene)==0x477a-0x46d6 &&
               offsetof(Session,room_flags)==0x47a4-0x46d6, "story script state");

void remove_timed_callback(uint16_t handler);

enum { PASSES=40 };

static uint32_t seed;
static unsigned count, row;
static int quiet;
static uint8_t events[64][3];

static unsigned next(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

static void put16(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void event(int type,unsigned value)
{
    if (quiet) return;
    if (count<64) {
        events[count][0]=(uint8_t)type;
        events[count][1]=(uint8_t)value;
        events[count][2]=(uint8_t)(value>>8);
    }
    ++count;
}

int probe_dialogue_event(unsigned actor,unsigned slot,DialogueLine *found)
{
    event('D',actor);
    if (slot!=7) return -1;
    session.speaker=(uint16_t)actor;
    memset(found,0,sizeof *found);
    found->actor=(uint16_t)actor;
    int result=next(3)!=0;
    if (result) quiet=1;
    return result;
}

int probe_location_draw(uint8_t *screen,unsigned *colors,int id,int room,int actor)
{
    (void)screen; (void)colors; (void)id; (void)room;
    if (actor==-1) event('K',0);
    return 1;
}

int probe_travel_background(uint8_t *screen,unsigned *colors) { (void)screen; (void)colors; return 0; }
int probe_battle_draw(uint8_t *screen,unsigned *colors) { (void)screen; (void)colors; return 0; }
int probe_battle_backdrop(uint8_t *screen) { (void)screen; return 0; }
int probe_hud_draw(unsigned char *screen,unsigned int *colors,unsigned int allowed,int location)
{
    (void)screen; (void)colors; (void)allowed; (void)location;
    return 1;
}
void probe_set_command_menu(uint16_t table,uint16_t close,uint8_t level) { (void)table; (void)close; (void)level; }

int probe_portrait_open(int actor,int room,unsigned voice,unsigned voice_section,
                        unsigned char *screen,unsigned *colors)
{
    (void)room; (void)voice; (void)voice_section; (void)screen; (void)colors;
    event('F',(unsigned)actor);
    return 1;
}

int probe_portrait_load(int actor,unsigned troop,const unsigned char *screen,unsigned *colors)
{
    (void)troop; (void)screen; (void)colors;
    event('F',(unsigned)actor);
    return 1;
}

int probe_portrait_present(unsigned voice,unsigned voice_section,unsigned char *screen,unsigned *colors)
{
    (void)voice; (void)voice_section; (void)screen; (void)colors;
    return 1;
}

void probe_portrait_close(void) {}
void probe_portrait_caption(unsigned char *screen,unsigned *colors,const char *text,unsigned mode)
{
    (void)screen; (void)colors; (void)text; (void)mode;
}

int probe_portrait_start_voice(unsigned actor,unsigned voice,unsigned voice_section,
                               unsigned place_voice)
{
    (void)actor; (void)voice; (void)voice_section; (void)place_voice;
    return 1;
}

int probe_portrait_repeat(unsigned actor,unsigned voice,unsigned voice_section,
                          unsigned place_voice,uint8_t *screen)
{
    (void)actor; (void)voice; (void)voice_section; (void)place_voice; (void)screen;
    event('R',0);
    return 0;
}

int probe_portrait_pair_begin(uint8_t *screen,unsigned *colors)
{
    (void)screen; (void)colors;
    event('Q',0);
    return 1;
}

int probe_sprite_draw_ex(const unsigned char *data,size_t size,int index,unsigned char *screen,
                         unsigned int *colors,int x,int y,unsigned flags,unsigned colour_base)
{
    (void)data; (void)size; (void)index; (void)screen; (void)colors;
    (void)x; (void)y; (void)flags; (void)colour_base;
    return 1;
}

void probe_transition_draw(unsigned type,unsigned elapsed_ms,unsigned top,const uint8_t *old_page,
                           const unsigned *old_colors,uint8_t *screen,unsigned *colors)
{
    (void)elapsed_ms; (void)top; (void)old_page; (void)old_colors; (void)screen; (void)colors;
    event('W',type);
}

int probe_map_scene_report(uint8_t *screen) { (void)screen; return 1; }

/* 188AF and 188D2 draw nothing here; 188C2 clears 46EB bit 6. */
int probe_present_phrase(uint16_t phrase)
{
    session.phrase=phrase;
    session.display_flags&=0xbf;
    session.phrase_next=0;
    phrase_suffix=0;
    return 1;
}

int probe_present_phrase_section(unsigned page_section)
{
    (void)page_section;
    session.phrase_next=0;
    phrase_suffix=0;
    return 1;
}

void probe_erase_previous_phrase(unsigned char *screen)
{
    (void)screen;
    event('e',0);
    session.phrase_shown=0;
}

void probe_time_advance(unsigned slots)
{
    while (slots--) {
        event('T',0);
        ++world.ticks;
    }
}

void probe_music_fade_out(void) { event('M',0); }

void probe_remove_timed_callback(uint16_t handler)
{
    event('X',handler);
    remove_timed_callback(handler);
}

int probe_command_row(int x,int y) { (void)x; (void)y; return row ? 1 : 0; }
void probe_present_entry_view(unsigned previous) { (void)previous; }
void probe_save_entry_view(void) { event('L',0); }
void probe_enable_outdoor_sky(void) {}
int probe_begin_reactions(void) { return 1; }
/* 12DB1 is play.c's and stubbed in DOS: 'L' and 12DC7's 47A4. */
int probe_enter_location(void)
{
    event('L',0);
    session.room_flags=0;
    return 1;
}

static void state(void)
{
    put16(session.scene);
    put16(session.cast_list);
    put16(session.speaker);
    put16(session.room_flags);
    put16(world.room);
    put16(session.room_state);
    put16(session.saved_room|session.saved_room_state<<8);
    put16(session.scripted_scene);
    put16(ui.scene_table);
    put16(world.ticks);
    put16(world.current_view);
    put16(world.stage);
    put16(world.panel_frame);
    put16(world.companions[0]|world.companions[1]<<8);
    put16(session.phrase_shown);
    put16(runtime.enter_key);
    put16(ui.time_paused);
}

static void shuffle(void)
{
    session.speaker=(uint16_t)next(16);
    session.room_flags=next(2) ? 0x80 : 0;
    ui.scene_table=next(2) ? MENU_SCENE_DIALOGUE : MENU_SCENE;
    world.panel_frame=(uint8_t)next(256);
    world.companions[0]=(uint8_t)next(256);
    world.companions[1]=(uint8_t)next(256);
    session.phrase_shown=(uint16_t)next(4);
    runtime.enter_key=1;
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (argc!=2 || !archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    seed=(uint32_t)atoi(argv[1]);
    unsigned starts[16], scenes=0;
    starts[scenes++]=SCENES_START;
    for (unsigned at=SCENES_START;at+1<SCENES_END && scenes<16;++at) {
        /* Opcode 00 carries a room and a cast that may hold FFh. */
        unsigned op=story_scenes[at-SCENES_START];
        if (op==0x12) ++at;   /* 11498's 113C8 reads the room after it */
        if (op==0 || op==0x12) at+=1+story_scenes[at+1-SCENES_START];
        else if (op==2 || op==6) ++at;
        else if (op==0xff) starts[scenes++]=at+1;
    }
    world.mode=128;
    world.battle=0;
    int ok=1;
    unsigned clicks=0;
    for (unsigned pass=0;pass<PASSES && ok;++pass) {
        for (unsigned s=0;s<scenes && ok;++s) {
            world.ticks=(uint16_t)(world.ticks&~15u|next(16));
            world.current_view=next(2) ? 0xff : 1;
            static const uint8_t stages[]={0x20,0x48,200};
            world.stage=stages[next(3)];
            world.room=(uint8_t)(1+next(10));
            session.room_state=(uint8_t)next(256);
            if (start_story_scene(starts[s])<0) { ok=0; break; }
            for (int result=1;result>0 && ok;) {
                if (story_scenes[session.scene-SCENES_START]==0x14) {
                    finale_close();
                    break;
                }
                if (next(3)) shuffle();
                row=next(8)==0;
                putchar(1);
                state();
                putchar((int)row);
                count=0;
                quiet=0;
                result=advance_story_scene();
                putchar(quiet);
                quiet=0;
                ok=result>=0 && count<=64 && ++clicks<10000;
                state();
                putchar((int)count);
                fwrite(events,3,count,stdout);
            }
            stage=OFF;
        }
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return !ok || ferror(stdout)!=0;
}

/* Call recording for check_initcall.py: 1E594 (state.c:init_system, built
   from initcall_state.c) and 100B0 (init.c:init_game_data, included here)
   with their callees replaced by recorders. Records on stdout:
     'S' 2942, the event count and events, CEEB and DC46;
     'G' 0:046C, the event count and events, then D824, D826 and D828.
   Each event is a letter, with words for W (AL), B (AX BX CX DX) and
   P (x, y). 100D1 is recorded when it reaches 1CFB9. */
#include "initcall.h"

#define init_map_locations rec_init_map_locations
#define clear_timed_callbacks rec_clear_timed_callbacks
#define update_reminder rec_update_reminder
#define dialogue_voice_bases rec_dialogue_voice_bases
#include "../src/init.c"

#include "archive.h"
#include "state.h"
#include "world.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t events[256];
static unsigned used;

void record(char letter,unsigned count,const unsigned *words)
{
    if (used+1+2*count>sizeof events) return;
    events[used++]=(uint8_t)letter;
    for (unsigned i=0;i<count;++i) {
        events[used++]=(uint8_t)words[i];
        events[used++]=(uint8_t)(words[i]>>8);
    }
}

int rec_init_map_locations(void) { record('I',0,NULL); return 1; }
void rec_clear_timed_callbacks(void) { record('C',0,NULL); }
void rec_update_reminder(void) { record('R',0,NULL); }
void rec_dialogue_voice_bases(void) { record('L',0,NULL); }

static int shim_open_archive(void) { record('A',0,NULL); return 1; }
static void shim_open_video(void) { record('V',0,NULL); }
static void shim_calibrate_stick(void) { record('J',0,NULL); }
static void shim_init_mouse(void) { record('M',0,NULL); }
static void shim_install_timer(void) { record('T',0,NULL); }
static void shim_init_resource_cache(void) { record('K',0,NULL); }
static void shim_attach_video_timer(unsigned flags) { record('W',1,&flags); }
static void shim_set_cursor_bounds(unsigned ax,unsigned bx,unsigned cx,unsigned dx)
{
    unsigned w[4]={ax,bx,cx,dx};
    record('B',4,w);
}
static const SoundPlatform no_sound={0};

static void put(const void *p,size_t n) { fwrite(p,1,n,stdout); }
static void put16(unsigned v) { uint8_t b[2]={(uint8_t)v,(uint8_t)(v>>8)}; put(b,2); }
static void flush_events(void)
{
    put16(used);
    put(events,used);
    used=0;
}

int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    if (!archive_open("data/DUNE.DAT")) return 1;
    const SystemPlatform platform={ shim_open_archive,shim_open_video,shim_calibrate_stick,
        shim_init_mouse,shim_install_timer,shim_init_resource_cache,shim_attach_video_timer,
        shim_set_cursor_bounds,&no_sound };
    for (unsigned v=0;v<256;++v) {
        launch_options.system=(uint8_t)v;
        used=0;
        if (!init_system(&platform)) return 1;
        put("S",1);
        put16(v);
        flush_events();
        uint8_t tail[2]={runtime.language,(uint8_t)runtime.cursor_visible};
        put(tail,2);
    }
    uint16_t ticks=0x1234;
    for (unsigned i=0;i<16;++i) {
        ticks=(uint16_t)(ticks*0x6255u+0x3619u);
        used=0;
        if (!init_game_data(ticks)) return 1;
        put("G",1);
        put16(ticks);
        flush_events();
        put16(random_masked_state());
        put16(random_word_state());
        put16(random_range_state());
    }
    game_shutdown();
    archive_close();
    return 0;
}

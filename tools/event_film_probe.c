/* Emit native event films for tools/check_event_film.py: events.c's
   1C8FB loop through 10E66 (DEAD) and 10E6C (DEAD2), and the ride
   film of 14913 and 1491C. Every wait_irq writes the screen and the
   six-bit DAC; the calls the check stubs on the DOS side (1ACE6,
   1AE04, 1DD63, 388D, AB15, AC30) write a tag, so their order against
   the IRQs is compared too. The probe includes play.c and events.c for
   their static routines. */
#include "../src/play.c"

static void record(int tag)
{
    putchar(tag);
}

static void probe_poll_music(void) { record(4); }
static void probe_pending_music(void) { record(6); }
static void probe_outdoor_sky(void) { record(7); }
static int probe_launch(void) { return 1; }

/* 1DD63 with a key at poll KEY_POLL and Escape at ESCAPE_POLL, counted
   from 1. */
static unsigned polls, key_poll, escape_poll;
static int probe_skip_input(void)
{
    record(5);
    ++polls;
    runtime.escape_key=polls==escape_poll;
    return polls==key_poll || polls==escape_poll;
}

#define poll_music probe_poll_music
#define poll_pending_music probe_pending_music
#define enable_outdoor_sky probe_outdoor_sky
#define play_launch probe_launch
#define check_skip_input probe_skip_input
#include "../src/events.c"
#undef poll_music
#undef poll_pending_music
#undef enable_outdoor_sky
#undef play_launch
#undef check_skip_input

#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_dac(const unsigned *colors)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((colors[i]>>shift)&63);
}

static void put_screen(int tag)
{
    putchar(tag);
    fwrite(page,1,sizeof page,stdout);
    put_dac(palette);
}

static void tick(void)
{
    put_screen(1);
    ++runtime.ticks;
}

static void effect(unsigned id)
{
    record(3);
    putchar(id==EFFECT_WORM ? 0 : 0xfe);
}

static void release(void)
{
    record(3);
    putchar(0xff);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

/* The screen and DAC patterns the check also writes. */
static void pattern(unsigned start)
{
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*13+i/320);
    for (unsigned i=0;i<256;++i) {
        unsigned c=0;
        for (unsigned k=0;k<3;++k) {
            unsigned v=(i*3+k+start)%64;
            c=c<<8|(v<<2|v>>4);
        }
        palette[i]=c;
    }
}

/* 10E66 (DEAD) or 10E6C with 0Dh (DEAD2) from the panel at START. */
static int panel(unsigned id,unsigned start)
{
    pattern(start);
    hud_save_panel_background(page);
    world.panel_frame=(uint8_t)start;
    if (!hud_panel_animation(page,start)) return 0;
    runtime.ticks=0x1000;
    int status=id==DEFEAT ? play_defeat_movie() :
               play_hnm_with_panel_callback(id,rewind_panel_animation);
    if (status<0) return 0;
    put_screen(0);
    putchar(world.panel_frame);
    return !ferror(stdout);
}

/* 14913 then 1491C, with a key at poll PRESS and Escape at poll STOP
   (0 for none). */
static int ride(unsigned press,unsigned stop)
{
    pattern(7);
    runtime.ticks=0x1000;
    polls=0;
    key_poll=press;
    escape_poll=stop;
    if (event_worm()!=1) return 0;
    put_screen(0);
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={.tick=tick,.effect=effect,.release_loop=release};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !resource("DNVGA.HSQ") || !resource("ICONES.HSQ")) return 1;
    play_set_waits(&hooks);
    for (unsigned start=0;start<=10;start+=10)
        if (!panel(DEFEAT,start) || !panel(RESTORE,start)) return 1;
    if (!ride(0,0) || !ride(30,40)) return 1;
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

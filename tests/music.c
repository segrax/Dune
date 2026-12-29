#include "archive.h"
#include "music.h"
#include "play.h"
#include "text.h"
#include "mixer.h"
#include "init.h"
#include "state.h"
#include <stdio.h>
#include <string.h>

static unsigned count, invalid, events;

static void receive(uint32_t message)
{
    unsigned status = message&255;
    if (status<128 || status>=240 || (message&0xff808000u)) ++invalid;
    if ((status&240)==144 && message>>16) ++events;
    ++count;
}

/* The 200 Hz interrupt and the main loop's 1ACE6, five ms apart. */
static unsigned played;
static void run(unsigned ms)
{
    for (; ms>=5; ms-=5) {
        ++runtime.ticks;
        music_tick(5);
        poll_music();
        if (music_track()) played|=1u<<music_track();
    }
}

static int starts(unsigned scene,unsigned expected)
{
    events=0;
    if (!music_scene(scene,receive)) return 0;
    poll_music();
    if (music_track()!=expected) return 0;
    for (int i=0; i<500 && !events; ++i) music_tick(10);
    return events && !invalid;
}

/* Expose only the CD control state, independently of a playback device. */
static int trace_controls(void)
{
    if (!text_init()) return 1;
    for (unsigned flags=0;flags<16;++flags) {
        ui.audio_flags=(flags&2) ? 16 : 0;
        ui.music_mode=(uint8_t)(flags>>2);
        mixer_devices(MIXER_DEVICE,flags&1);
        uint8_t selected=prepare_music_options();   /* 1AC3A */
        printf("menu %u %d",flags,selected==0xff ? -1 : (int)selected);
        for (int j=0;j<5;++j) printf(" %u",ui.options_menu[j].text);
        putchar('\n');
    }
    text_close();
    for (unsigned i=0;i<4096;++i) {
        session.scripted_scene=(i&127)==0;
        session.defeat=(i&63)==1;
        runtime.globe=(i&31)==2;
        world.current_view=(i&15)==3 ? 128 : 0;
        world.book_enabled=(i&15)==4;
        world.contact_mode=(i&15)==5 ? 1 : (i&15)==6 ? 255 : 0;
        world.stage=(uint8_t)(71+(i/128)%3);
        world.room=(uint8_t)(1+(i/4)%4);
        world.type=(uint8_t)((i/16)%35);
        world.mode=i&1024 ? 128 : 0;
        world.flight=(uint8_t)(i&3);
        printf("scene %u %u %u %u %u %u %u %u %u %u %u %u\n",
               session.scripted_scene,session.defeat,runtime.globe,world.current_view,
               world.book_enabled,world.contact_mode,world.stage,world.room,
               world.type,world.mode,world.flight,music_context(MUSIC_GAME));
    }
    const unsigned intervals[]={0,1,99,199,200,201,256,65535};
    for (unsigned i=0;i<4096;++i) {
        uint16_t start=i%7 ? (uint16_t)(i*1597) : 0;
        uint16_t at=(uint16_t)(start+intervals[i%8]), previous=start;
        int voice=(i>>3)&1,opening=(i>>4)&1;
        int ready=music_cd_ready(at,&start,voice,opening);
        printf("gap %u %u %d %d %d %u\n",previous,at,voice,opening,ready,start);
    }
    for (unsigned i=0;i<128;++i) {
        runtime.ticks=(uint16_t)(i*1931);
        music_shuffle();
        printf("shuffle %u ",(unsigned)runtime.ticks);
        for (int j=0;j<9;++j) printf("%u",ui.playlist[j]);
        putchar('\n');
    }
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    if (argc==2 && !strcmp(argv[1],"--dos")) {
        int result=trace_controls();
        game_shutdown();
        archive_close();
        return result;
    }
    /* Exercise the startup defaults before any call to music_mode. The
       default playlist mode starts its first song once the driver idles. */
    world.current_view=0;
    if (!starts(MUSIC_TITLE,6) || !starts(MUSIC_CREDITS,3) ||
        !starts(MUSIC_GAME,3) || (music_stop(),!starts(MUSIC_GAME,9))) {
        printf("Startup silent, flags %02x track %u events %u\n",
               ui.audio_flags,music_track(),events);
        return 1;
    }
    music_stop();
    int ok = !music_play("missing.M32",receive) &&
             !music_play("MAP.HSQ",receive) && !music_active();
    int tested=0;
    for (int i=0; i<archive_count(); ++i) {
        const char *name=archive_name(i);
        if (!strstr(name,".M32")) continue;
        ++tested;
        count=events=0;
        if (!music_play(name,receive)) ok=0;
        for (int n=0; n<6000 && music_active(); ++n) music_tick(101);
        printf("%s %u messages\n",name,count);
        if (music_active() || !events || invalid) ok=0;
        music_stop();
    }
    /* Each playlist song plays once, then 1ACE6 waits 200 ticks. */
    ui.opening=0;
    if (!music_playlist(receive) || music_track()!=9) ok=0;
    count=played=0;
    run(3000000);
    printf("playlist %u messages, tracks %03x\n",count,played);
    if (count<7000 || played!=0x3fe) ok=0;
    /* 1ACBF under a fixed clock, with DS:D828 initially 42. */
    static const uint8_t shuffled[9]={8,5,3,4,6,7,9,2,1};
    runtime.ticks=9377;
    if (!game_init(42) || !music_mode(MUSIC_SHUFFLE,receive) ||
        music_track()!=ui.playlist[0] ||
        memcmp(ui.playlist,shuffled,sizeof shuffled)) ok=0;
    unsigned mask=0;
    for (int i=0; i<9; ++i) mask|=1u<<ui.playlist[i];
    if (mask!=0x3fe) ok=0;
    /* 1AC6E lets the shuffled song finish its pass before the cue. */
    world.current_view=0;
    if (!music_mode(MUSIC_RELATIVE,receive) || music_track()!=shuffled[0] ||
        music_state.pending!=9) ok=0;
    music_stop();
    poll_music();
    if (music_track()!=9 || !music_scene(MUSIC_GLOBE,receive)) ok=0;
    /* DNMID fades 230 to 0 in 77 steps, first at tick 1, last at 305. */
    music_tick(304*5);
    if (music_track()!=9 || !(music_state.status&0x40)) ok=0;
    music_tick(5);
    if (music_track() || music_active()) ok=0;
    poll_music();
    if (music_track()!=2 || !music_scene(MUSIC_TITLE,receive) ||
        music_track()!=6 || !music_scene(MUSIC_CRYO,receive) ||
        music_track()!=10 || !music_scene(MUSIC_CREDITS,receive) ||
        music_track()!=3 || !music_mode(MUSIC_OFF,NULL) || music_active() ||
        !music_scene(MUSIC_GAME,receive) || music_active()) ok=0;
    music_stop();
    count=0;
    music_tick(5000);
    if (count || music_active()) ok=0;
    game_shutdown();
    archive_close();
    return !ok || tested!=10;
}

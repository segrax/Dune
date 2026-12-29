#include "archive.h"
#include "fm.h"
#include "init.h"
#include "music.h"
#include "portrait.h"
#include "state.h"
#include <stdio.h>
#include <stdlib.h>

static int midi;
static void receive(uint32_t msg) { (void)msg; ++midi; }
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while (0)

/* Each rendered block is one 200 Hz tick, followed by the main loop's
   1ACE6. */
static int peak(int ticks)
{
    int16_t samples[2*FM_FRAMES];
    int maximum=0;
    while (ticks--) {
        ++runtime.ticks;
        music_render(samples);
        poll_music();
        for (int i=0;i<2*FM_FRAMES;++i)
            if (abs(samples[i])>maximum) maximum=abs(samples[i]);
    }
    return maximum;
}

int main(void)
{
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) && state_init());
    music_use_fm(1);
    world.current_view=0; /* play_new enters the palace view. */
    CHECK(music_scene(MUSIC_TITLE,receive) && music_track()==6 && peak(1000)>100);
    CHECK(music_scene(MUSIC_CREDITS,receive) && music_track()==3 && peak(1000)>100);
    /* 1AC6E: the credits finish their pass before the palace cue. */
    CHECK(music_mode(MUSIC_RELATIVE,receive) && music_track()==3);
    music_stop();
    CHECK(peak(1000)>100 && music_track()==9);
    CHECK(music_scene(MUSIC_GLOBE,receive));
    /* Default packed level EE falls by one per side on ticks 1,5,...53;
       the next 1ACE6 starts the globe song. */
    peak(52);
    CHECK(music_track()==9);
    peak(1);
    CHECK(music_track()==2 && peak(1000)>100);
    /* 1ADE0 and 1ADED move the gain without changing the song. */
    music_speech(1);
    peak(200);
    music_speech(0);
    CHECK(peak(1000)>100 && music_track()==2);
    ui.opening=0;
    CHECK(music_playlist(receive) && music_track()==9);
    unsigned mask=0;
    for (int i=0;i<9;++i) {
        unsigned id=music_track();
        CHECK(id && id<=9);
        int level=peak(1000);
        printf("Track %u, peak %d\n",id,level);
        CHECK(level>100);
        mask|=1u<<id;
        for (int j=0;j<120000 && music_track()==id;++j) music_tick(5);
        CHECK(!music_track());
        /* 1ACE6 waits while a voice plays, then 200 ticks from its first
           idle poll. */
        begin_film_voice();
        peak(300);
        CHECK(!music_track());
        clear_voice_active();
        peak(200);
        CHECK(!music_track());
        peak(1);
        CHECK(music_track());
    }
    CHECK(mask==0x3fe && !midi);
    CHECK(music_mode(MUSIC_OFF,NULL) && !music_active() && !peak(2));
    game_shutdown();
    archive_close();
    return 0;
}

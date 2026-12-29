#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "audio_win.h"
#include "archive.h"
#include "effects.h"
#include "init.h"
#include "mixer.h"
#include "music.h"
#include "fm.h"
#include "speech.h"
#include "state.h"
#include <stdio.h>
#include <string.h>

static void ignore(uint32_t message) { (void)message; }

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"waveOut line %d: %s\n",__LINE__,#x); return 1; } } while (0)

/* The game's poll: 1A9B9 refills while the WinMM callback drains. */
static int finish(void)
{
    for (int i=0;i<200 && !speech_finished();++i) {
        refill_voice_buffer();
        fm_pump(0);
        Sleep(10);
    }
    if (!speech_finished()) return 0;
    stop_digital_output();
    return 1;
}

int main(void)
{
    if (!waveOutGetNumDevs() || !audio_probe()) return 77;
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !fm_open()) return 1;
    speech_set_driver(audio_speech_driver());
    mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,mixer_device_bits(1));
    allocate_digital_buffer();
    CHECK(speech_state.buffer!=NULL);
    music_use_fm(1);
    ui.volume[1].level=ui.volume[2].level=0;
    if (!music_scene(MUSIC_GAME,ignore)) return 1;
    fm_pump(0);
    /* Exercise the real device queue without producing audible sound.
       12000 bytes stream as two 2000h-byte blocks. */
    static unsigned char silence[12000];
    ui.volume[0].level=255;
    ui.pan[0].level=120;
    memset(silence,128,sizeof silence);
    for (int i=0;i<8;++i) {
        unsigned rate=i==4 ? 11025 : 22050;
        size_t length=i&1 ? 4096 : sizeof silence;
        CHECK(speech_play_recording(silence,length,rate));
        if (i==2) {
            fm_pump(1);
            audio_pause(1);
            Sleep(700); /* Longer than the 544 ms recording. */
            refill_voice_buffer();
            CHECK(!speech_finished());
            audio_pause(0);
            fm_pump(0);
        }
        if (i==5) {
            if (!music_mode(MUSIC_OFF,NULL)) return 1;
            fm_flush();
            CHECK(!speech_finished());
        }
        if (i==3 || i==6) {
            audio_pause(1);
            stop_digital_output();
            CHECK(speech_finished());
        } else if (!finish()) {
            fprintf(stderr,"Voice %d never completed\n",i);
            return 1;
        }
    }
    /* DNSBP has one digital output. 1AB15 stops a line for another
       effect, and a line replaces an effect. */
    ui.volume[0].level=0;
    play_sound_effect(EFFECT_EXTERIOR);
    CHECK(audio_active_effect()==EFFECT_EXTERIOR && speech_finished());
    CHECK(speech_play_recording(silence,4096,22050));
    CHECK(!audio_active_effect() && !speech_finished());
    play_sound_effect(EFFECT_PANEL);
    CHECK(audio_active_effect()==EFFECT_PANEL && speech_finished());
    play_sound_effect(0);
    CHECK(!audio_active_effect());
    CHECK(!speech_play_recording(NULL,1,22050) && speech_finished());

    /* SN6 has two separate repeat sections. Without both releases
       it runs for over seven seconds. Keep digital output muted. */
    play_sound_effect(EFFECT_TAKEOFF);
    CHECK(audio_active_effect()==EFFECT_TAKEOFF);
    Sleep(450);
    release_sound_loop();
    Sleep(850);
    CHECK(audio_active_effect()==EFFECT_TAKEOFF);
    release_sound_loop();
    for (int i=0;i<350 && audio_active_effect();++i) Sleep(10);
    CHECK(!audio_active_effect());

    /* SN1 has an attack, an indefinite repeat and a 1.36-second tail. */
    play_sound_effect(EFFECT_SHIPMENT);
    CHECK(audio_active_effect()==EFFECT_SHIPMENT);
    Sleep(250);
    release_sound_loop();
    Sleep(250);
    CHECK(audio_active_effect()==EFFECT_SHIPMENT);
    for (int i=0;i<300 && audio_active_effect();++i) Sleep(10);
    CHECK(!audio_active_effect());
    /* A repeated request keeps the indefinite loop; 3995 ends it. */
    play_sound_effect(EFFECT_SHIPMENT);
    CHECK(audio_active_effect()==EFFECT_SHIPMENT);
    play_sound_effect(EFFECT_SHIPMENT);
    CHECK(audio_active_effect()==EFFECT_SHIPMENT);
    stop_digital_output();
    CHECK(!audio_active_effect());
    play_sound_effect(EFFECT_SHIPMENT);
    audio_close();
    CHECK(!audio_active_effect() && speech_finished());
    release_digital_buffer();
    fm_close();
    game_shutdown();
    archive_close();
    return 0;
}

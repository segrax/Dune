#include "archive.h"
#include "game.h"
#include "init.h"
#include "mixer.h"
#include "state.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

#define CHECK(x) do { if (!(x)) { printf("Failure at %d\n",__LINE__); return 1; } } while (0)
/* Supply only drivers, graphics, synthetic control values and register
   states to tools/check_mixer.py. No song or voice data is needed. */
static int selector_trace(void)
{
    if (!state_init() || !text_init()) return 1;
    for (int i=0;i<2;++i) {
        size_t size;
        uint8_t *art=archive_load(i ? "MIXR.HSQ" : "DNVGA.HSQ",&size);
        if (!art || size>65535) { free(art); return 1; }
        uint16_t n=(uint16_t)size;
        fwrite(&n,2,1,stdout);
        fwrite(art,1,size,stdout);
        free(art);
    }
    for (int lang=0;lang<7;++lang) {
        for (int mode=0;mode<3;++mode) {
            runtime.language=(uint8_t)lang;
            ui.captions=(uint8_t)mode;
            memset(page,37,sizeof page);
            if (!mixer_draw()) return 1;
            fwrite(page,1,sizeof page,stdout);
        }
    }
    /* 1A4C6 and 1A47D with each speech and music capability set,
       including devices without gain (1A4D9, 1A4F7) or pan. */
    runtime.language=0;
    ui.captions=0;
    for (unsigned set=0;set<16;++set) {
        static const uint8_t bits[]={0,1,5,9,13};
        unsigned speech=bits[set%4+1], music=set<4 ? 0 : bits[set/4];
        if (set==15) speech=0;
        mixer_devices(speech,music);
        for (int i=0;i<3;++i) ui.volume[i].enabled=ui.pan[i].enabled=0;
        putchar(speech);
        putchar(music);
        fwrite(ui.volume,sizeof ui.volume,1,stdout);
        fwrite(ui.pan,sizeof ui.pan,1,stdout);
        memset(page,37,sizeof page);
        if (!mixer_draw()) return 1;
        fwrite(page,1,sizeof page,stdout);
        fwrite(ui.volume,sizeof ui.volume,1,stdout);
        fwrite(ui.pan,sizeof ui.pan,1,stdout);
    }
    mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,MIXER_DEVICE|MIXER_GAIN|MIXER_PAN);
    for (int lang=0;lang<7;++lang) {
        for (int mode=0;mode<3;++mode) {
            for (int row=0;row<13;++row) {
                runtime.language=(uint8_t)lang;
                ui.captions=(uint8_t)mode;
                ui.mixer_control=2;
                if (!mixer_click(182,41+7*row)) return 1;
                putchar(runtime.language);
                putchar(ui.captions);
                putchar(ui.mixer_control);
                putchar(ui.volume[0].level);
                putchar(ui.pan[0].level);
                putchar(ui.audio_flags);
            }
        }
    }
    text_close();
    return ferror(stdout)!=0;
}

static int drag_trace(void)
{
    static const uint8_t levels[2][5]={{0,3,180,230,255},{0,10,120,230,240}};
    static const int columns[]={-1,0,5,6,12,13,21,22};
    static const int rows[]={-1,0,4,5,10,11};
    static const int delta[][2]={{0,-64},{0,-1},{0,1},{0,64},{-1,0},{1,0},
                                 {1,1},{-1,-1},{1,-1},{-1,1}};
    if (!state_init()) return 1;
    for (int index=0;index<6;++index) {
        MixerControl *control=index<3 ? &ui.volume[index] : &ui.pan[index-3];
        for (int l=0;l<5;++l) {
            for (int i=0;i<3;++i) {
                ui.volume[i].level=levels[0][l];
                ui.pan[i].level=levels[1][l];
            }
            if (!mixer_draw()) return 1;
            for (int enabled=0;enabled<=1;++enabled) {
                control->enabled=(uint8_t)enabled;
                fwrite(ui.volume,sizeof ui.volume,1,stdout);
                fwrite(ui.pan,sizeof ui.pan,1,stdout);
                for (int i=0;i<8;++i) for (int j=0;j<6;++j) for (int k=0;k<10;++k) {
                    int dx=delta[k][0], dy=delta[k][1];
                    int x=mixer_bounds.left+control->x+columns[i];
                    int y=mixer_bounds.top+control->y+rows[j]+dy;
                    MixerControl original=*control;
                    int16_t input[]={(int16_t)x,(int16_t)y,(int16_t)dx,(int16_t)dy};
                    fwrite(input,sizeof input,1,stdout);
                    mixer_drag(x,y,dx,dy);
                    putchar(ui.mixer_control);
                    putchar(control->level);
                    putchar(control->y);
                    *control=original;
                }
            }
        }
    }
    return ferror(stdout)!=0;
}

static int trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    const char *files[]={"DNSBP.HSQ","DNADP.HSQ","DNMID.HSQ"};
    for (int i=0;i<3;++i) {
        size_t size;
        uint8_t *driver=archive_load(files[i],&size);
        if (!driver) return 1;
        uint32_t bytes=(uint32_t)size;
        fwrite(&bytes,4,1,stdout);
        fwrite(driver,1,size,stdout);
        free(driver);
    }
    for (unsigned pan=0;pan<=240;++pan)
        for (unsigned level=0;level<=255;++level)
            putchar(mixer_gain((uint8_t)level,(uint8_t)pan));
    static const unsigned duration[]={0,95,96,100,191,192,300,383,384,400,767,768};
    for (unsigned i=0;i<sizeof duration/sizeof *duration;++i) {
        MixerFade fm={0}, midi={0};
        fm.current=mixer_gain(230,120);
        midi.current=230;
        mixer_fade(&fm,mixer_gain(180,140),duration[i]);
        mixer_fade(&midi,180,duration[i]);
        for (unsigned tick=0;tick<320;++tick) {
            mixer_step(&fm);
            mixer_midi_step(&midi);
            putchar(fm.current);
            putchar(midi.current);
        }
    }
    return drag_trace() || selector_trace();
}

int main(int argc,char **argv)
{
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    if (argc==2 && !strcmp(argv[1],"--trace")) {
        int error=trace();
        game_shutdown();
        archive_close();
        return error;
    }
    CHECK(state_init() && text_init() && mixer_draw());
    CHECK(mixer_has_music());
    for (unsigned device=0;device<=1;++device) {
        mixer_devices(device,0);
        for (unsigned language=0;language<7;++language) {
            runtime.language=(uint8_t)language;
            ui.captions=MIXER_BALLOONS;
            ui.saved_captions=MIXER_SUBTITLES;
            mixer_default_captions();
            int off=device && (language==0 || language==3);
            CHECK(ui.captions==(off ? MIXER_NO_SUBTITLES : MIXER_BALLOONS));
            CHECK(ui.saved_captions==(off ? MIXER_NO_SUBTITLES : MIXER_SUBTITLES));
        }
    }
    runtime.language=0;
    ui.captions=ui.saved_captions=MIXER_SUBTITLES;
    mixer_devices(0,0);
    CHECK(!mixer_has_music() && mixer_click(90,126)==MIXER_HELD);
    mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,MIXER_DEVICE|MIXER_GAIN|MIXER_PAN);
    CHECK(!mixer_click(40,20) && !mixer_click(50,1));
    CHECK(mixer_click(71,126)==MIXER_HELD && mixer_click(72,126)==MIXER_PREVIEW);
    CHECK(mixer_click(182,120)==1 && mixer_draw());
    CHECK(mixer_caption_mode(0x112,0)==MIXER_BALLOONS);
    CHECK(mixer_click(182,127)==1 && mixer_draw());
    CHECK(mixer_caption_mode(0x112,0)==MIXER_NO_SUBTITLES);
    /* Group 122, phrase 289, has a forced balloon. The next line must
       still follow the player's preference. */
    CHECK(mixer_caption_mode(0xe5c,0)==MIXER_BALLOONS);
    /* 1A0E9 restores 28E8 before 194DD draws the next section. */
    CHECK(mixer_caption_mode(0xe5c,1)==MIXER_NO_SUBTITLES);
    CHECK(mixer_caption_mode(0x112,0)==MIXER_NO_SUBTITLES);
    session.defeat=1;
    CHECK(mixer_caption_mode(0x112,0)==MIXER_BALLOONS);
    session.defeat=0;
    CHECK(mixer_click(182,41)==MIXER_HELD && ui.captions==MIXER_NO_SUBTITLES);
    CHECK(mixer_click(182,48)==1 && ui.captions==MIXER_SUBTITLES);
    CHECK(mixer_click(182,120)==1 && mixer_click(182,41)==1);
    CHECK(ui.captions==MIXER_BALLOONS);
    CHECK(mixer_click(182,113)==1 && mixer_caption_mode(0xe5c,0)==MIXER_SUBTITLES);
    for (int i=0;i<7;++i) {
        char caption[128];
        CHECK(mixer_click(182,41+7*i) && runtime.language==language_rows[i]);
        CHECK(text_read(0,152,0,caption,sizeof caption) && caption[0]);
        CHECK(mixer_draw());
    }
    CHECK(mixer_click(60,80) && !ui.mixer_control && ui.volume[0].level==255);
    CHECK(mixer_click(60,35) && ui.mixer_control==1);
    CHECK(mixer_drag(60,98,0,63) && ui.volume[0].level==3);
    CHECK(!mixer_drag(60,99,0,1) && ui.volume[0].level==3);
    CHECK(mixer_drag(60,35,0,-63) && ui.volume[0].level==255);
    CHECK(mixer_click(63,109) && ui.mixer_control==2 && ui.pan[0].level==100);
    CHECK(mixer_drag(64,110,1,1) && ui.pan[0].level==110);
    CHECK(mixer_drag(64,111,0,1) && ui.pan[0].level==120);
    mixer_devices(MIXER_DEVICE,MIXER_DEVICE|MIXER_GAIN);
    CHECK(mixer_draw() && !ui.volume[0].enabled && ui.volume[1].enabled);
    CHECK(!ui.pan[0].enabled && !ui.pan[1].enabled && !ui.pan[2].enabled);
    CHECK(!mixer_drag(60,36,0,1) && !mixer_drag(64,111,0,1));
    uint8_t input[]={0,128,255}, stereo[6];
    mixer_pcm(stereo,input,3,0);
    CHECK(stereo[0]==0 && stereo[1]==0 && stereo[2]==128 && stereo[3]==128 &&
          stereo[4]==255 && stereo[5]==255);
    CHECK(mixer_gain(255,100)==0xfc && mixer_gain(230,120)==0xee);
    CHECK(mixer_gain(180,140)==0x9b && mixer_gain(7,120)==0);
    ui.pan[0].level=100;
    mixer_pcm(stereo,input,3,0);
    CHECK(stereo[0]==0 && stereo[1]==26 && stereo[4]==255 && stereo[5]==229);
    MixerFade fade={0xee,0,0};
    mixer_fade(&fade,0x9b,100);
    mixer_step(&fade);
    CHECK(fade.current==0xdd);
    for (int i=0;i<8;++i) mixer_step(&fade);
    CHECK(fade.current==0x9b);
    mixer_fade(&fade,0xee,400);
    for (int i=0;i<33;++i) mixer_step(&fade);
    CHECK(fade.current==0xee);
    CHECK(mixer_click(90,126)==2 && !mixer_click(0,0));
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

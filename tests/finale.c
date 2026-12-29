#include "archive.h"
#include "finale.h"
#include "game.h"
#include "init.h"
#include "portrait.h"
#include "play.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "transition.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 116D6 completes the fade before polling the movie and input.
   Compare each frame with a direct sequential decode of CREDITS. */
static int credit_duration(int trace)
{
    unsigned phrase=world.credits_phrase;
    static uint8_t expected[64000];
    unsigned colors[256]={0};
    unsigned age=SCENE_FADE_MS;
    if (finale_tick(age)!=1) return -1;
    unsigned duration=SCENE_FADE_MS+3005;
    /* The cast callbacks start the portrait clock after the fade.
       Keep the caption intact through all 37 complete animation ticks. */
    if (phrase>=290 && phrase<=302) {
        memcpy(expected,page,sizeof expected);
        int changed=0;
        for (int tick=1;tick<=37;++tick) {
            if (finale_tick(80)!=1 || memcmp(page+320*152,expected+320*152,320*48)) return -1;
            if (memcmp(page,expected,320*152)) changed=1;
            age+=80;
        }
        if (!changed) {
            fprintf(stderr,"Static cast portrait on slide %u\n",phrase);
            return -1;
        }
    }
    if (phrase==303) {
        Movie reference={0};
        if (!movie_open(&reference,"CREDITS.HNM",colors)) return -1;
        for (int i=1;i<=3324;++i) {
            if (i>2) {
                if (finale_tick(34)!=1 || memcmp(page,expected,320*152)) return -1;
                if (finale_tick(1)!=1) return -1;
                age+=35;
            }
            if (movie_next(&reference,expected,colors)!=1) return -1;
            if (i==1) continue;
            if (world.credits_phrase!=phrase || memcmp(page,expected,320*152)) return -1;
            if (trace) printf("frame %d %u\n",i,age);
        }
        if (reference.offset!=reference.size) return -1;
        movie_close(&reference);
        duration=SCENE_FADE_MS+39*3005;
    }
    if (finale_tick(duration-age-1)!=1 || world.credits_phrase!=phrase) return -1;
    if (finale_tick(1)!=1 || world.credits_phrase!=phrase+1) return -1;
    if (trace) printf("slide %u %u\n",phrase,duration);
    return 1;
}

static int write_resource(const char *name)
{
    size_t size;
    uint8_t *data=archive_load(name,&size);
    if (!data || size>65535) { free(data); return 0; }
    uint16_t length=(uint16_t)size;
    int ok=fwrite(&length,2,1,stdout)==1 && fwrite(data,1,size,stdout)==size;
    free(data);
    return ok;
}

static void emit_dac(void)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
}

static int scene_menu_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!write_resource("DNCHAR.BIN") || !write_resource("DNCHAR2.BIN")) return 1;
    for (unsigned language=0;language<7;++language) {
        char name[24];
        sprintf(name,"COMMAND%u.HSQ",language+1);
        if (!state_init() || !text_language(language) ||
            !write_resource(name)) return 1;
        session.scene_blink=0;
        world.current_view=0;
        if (finale_begin()!=1) return 1;
        for (int speech=0;speech<2;++speech) {
            if (speech && finale_next()!=1) return 1;
            for (int blink=0;blink<2;++blink) {
                for (int row=0;row<5;++row)
                    for (int y=0;y<7;++y)
                        fwrite(page+320*(160+row*8+y)+93,1,134,stdout);
                /* 1D9D2 reaches 1176B after 64h ticks; 1D50F repaints. */
                time_callbacks_tick(100);
                if (finale_tick(0)!=1) return 1;
            }
        }
        finale_close();
    }
    return ferror(stdout)!=0;
}

static int fade_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!write_resource("DNVGA.HSQ")) return 1;
    for (int phase=FADE_COURT;phase<=FADE_TITLE;++phase) {
        for (unsigned i=0;i<256;++i) palette[i]=(i*137491u+0xb56789u)&0xffffff;
        emit_dac();
        scene_fade_begin(phase);
        emit_dac();
        int left;
        do {
            left=scene_fade_step();
            emit_dac();
        } while (left);
    }
    return ferror(stdout)!=0;
}

static int credit_labels(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!write_resource("DNVGA.HSQ") || !write_resource("GENERIC.HSQ")) return 1;
    for (unsigned language=0;language<7;++language) {
        char name[24];
        sprintf(name,"COMMAND%u.HSQ",language+1);
        if (!text_language(language) || !write_resource(name)) return 1;
        for (int phrase=289;phrase<=304;++phrase) {
            memset(page,37,64000);
            memset(palette,0,256*sizeof *palette);
            if (!text_credit(page,palette,phrase)) return 1;
            fwrite(page,1,64000,stdout);
            for (int i=0;i<256;++i)
                for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
        }
    }
    return ferror(stdout)!=0;
}

/* CS:12D9 starts the ending sequence, which 114C9 runs to the end in
   one 11707 call: 28h, 30h and 20h fade steps 16 ticks apart around
   the roll (ROLL_MS) and 1152D's 300 ticks. Passive, and with a skip
   at every poll, which ends each wait but no palette step. */
static unsigned ending_ticks, ending_marks;
static int ending_skip;

static void ending_tick(void)
{
    time_interrupt(1,1);
    ++ending_ticks;
    if (ending_ticks==640 && page[0]==51 && !palette[128]) ending_marks|=1;  /* court darkened */
    if (ending_ticks==641 && page[0]!=51) ending_marks|=2;                   /* landscape */
}

static int ending_skip_input(void)
{
    return ending_skip;
}

static int ending_clock(void)
{
    static uint8_t snapshot[64000];
    static unsigned colors[256];
    static const PlayWaits hooks={.tick=ending_tick,.skip_input=ending_skip_input};
    play_set_waits(&hooks);
    int ok=1;
    for (ending_skip=0;ok && ending_skip<2;++ending_skip) {
        if (!state_init()) { ok=0; break; }
        time_reset();
        world.stage=200;
        memset(page,51,sizeof page);
        memset(palette,0xff,sizeof colors);
        ending_ticks=ending_marks=0;
        ok=start_story_scene(0x12d9)==1 && finale_next()==1;
        if (!ending_skip)
            ok=ok && ending_marks==3 && ending_ticks==640+768+ROLL_MS/5+300+512;
        else ok=ok && ending_ticks==ROLL_MS/5+300 &&
                !memcmp(snapshot,page,sizeof snapshot) && !memcmp(colors,palette,sizeof colors);
        memcpy(snapshot,page,sizeof snapshot);
        memcpy(colors,palette,sizeof colors);
        ok=ok && finale_tick(1000)==1 && !memcmp(snapshot,page,sizeof snapshot) &&
           finale_next()==1 && finale_credits();
        finale_close();
    }
    play_set_waits(NULL);
    return ok && state_init();
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--clock");
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    if (argc==2 && !strcmp(argv[1],"--scene-menu")) return scene_menu_trace();
    if (argc==2 && !strcmp(argv[1],"--fade")) return fade_trace();
    if (argc==2 && !strcmp(argv[1],"--labels")) return credit_labels();
    if (!trace && !ending_clock()) { fprintf(stderr,"Ending clock failed\n"); return 1; }
    static const unsigned scenes[][2] = {
        {12,0x1321}, {72,0x1313}, {88,0x12fb}, {21,0x134f},
        {44,0x1370}, {92,0x12db}, {15,0x12f8}
    };
    for (size_t i=0; i<sizeof scenes/sizeof scenes[0]; ++i) {
        time_reset();
        world.stage=(uint8_t)scenes[i][0];
        if (world.stage==92) world.final_assault_stage=1;
        /* In the palace: 19FD8 gives scene 12F8's chief a face (46EB clear). */
        if (world.stage==15) world.current_view=0;
        if (world.stage==88) { world.type=16; world.site=63; world.room=2; }
        if (world.stage==72) {
            world.type=25; world.mode=252; world.site=0; world.room=21;
            world.last_site=0x100;
        }
        /* 11771 marks the scene; the first click runs 11707. */
        int room=world.room, status=start_story_scene(scenes[i][1]), pages=0;
        if (status!=1 || !session.scripted_scene || session.scene!=scenes[i][1]) return 1;
        status=finale_next();
        while (status>0 && ++pages<50) status=finale_next();
        /* 11736 leaves 477A on the FFh. */
        if (status || pages<2 || world.room!=room || session.scripted_scene ||
            session.scene<SCENES_START || session.scene>=SCENES_END ||
            story_scenes[session.scene-SCENES_START]!=0xff ||
            !state_init()) return 1;
    }
    time_reset();
    world.current_view=0;   /* 14078 runs on arrival in a room */
    int result=finale_begin(), count=0, voices=0, credits=0;
    if (!trace) {
        unsigned blink=session.scene_blink;
        time_callbacks_tick(99);
        if (result!=1 || finale_tick(0)!=1 || blink!=session.scene_blink) return 1;
        time_callbacks_tick(1);
        if (finale_tick(0)!=1 || session.scene_blink!=(blink^255) ||
            page[160*320+93]!=(session.scene_blink ? 243 : 250)) return 1;
    }
    while (result>0 && count++<100) {
        if (finale_credits()) ++credits;
        if (test_voice_active()) {
            if (!trace && !voices) {
                char name[16];
                uint16_t cursor=session.scene;
                strcpy(name,dialogue_voice_name());
                if (finale_repeat(100,160) || finale_repeat(92,170) ||
                    finale_repeat(100,170)!=1 || cursor!=session.scene) return 1;
                if (!test_voice_active() || strcmp(name,dialogue_voice_name())) return 1;
            }
            ++voices;
        }
        if (credits && credits<16) result=credit_duration(trace);
        else {
            if (finale_tick(credits==16 ? 230000 : 150)!=1) return 1;
            result=finale_next();
        }
    }
    if (!trace) printf("Finale pages %d, voices %d, credit slides %d\n",count,voices,credits);
    finale_close();
    game_shutdown();
    text_close();
    archive_close();
    return result || voices<14 || credits!=16;
}

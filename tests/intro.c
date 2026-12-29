#include "archive.h"
#include "init.h"
#include "game.h"
#include "intro.h"
#include "events.h"
#include "effects.h"
#include "play.h"
#include "stars.h"
#include "state.h"
#include "text.h"
#include "timegame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Binary trace for tools/check_prologue.py. Keep the indexed image
   and DAC separate so the checker can identify the first bad pixel. */
static void write_slide(void)
{
    uint8_t dac[256][3];
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[i][j]=(uint8_t)((palette[i]>>(18-j*8))&63);
    fwrite(page,1,320*152,stdout);
    fwrite(dac,1,sizeof dac,stdout);
}

/* 10D45's DAC after each step: the first of the three waits of 1E353
   that follow it, before the film (1C8FB). */
static unsigned flash_waits;
static void flash_tick(void)
{
    if (!event_clip_running() && flash_waits++%3==0)
        for (int i=0;i<256;++i)
            for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
    time_interrupt(1,1);
}


/* DNCDPRG 102E3, 1094A and 10301 with the CD DNVGA driver.
   Hash the unscaled pixels and the displayed six-bit VGA components. */
static int slide_matches(const char *name,uint32_t indices,uint32_t dac)
{
    uint32_t pixels=2166136261u,rgb=2166136261u;
    for (int i=0;i<152*320;++i) {
        unsigned c=palette[page[i]];
        pixels=(pixels^page[i])*16777619u;
        for (int shift=18;shift>=2;shift-=8)
            rgb=(rgb^((c>>shift)&63u))*16777619u;
    }
    if (pixels==indices && rgb==dac) return 1;
    printf("%s mismatch, pixels %08x, VGA colours %08x\n",name,pixels,rgb);
    return 0;
}

/* 1021C runs through its 1DDB0 waits. The hooks see each IRQ 0 tick
   after the timer list has run, and each 1AB4F narrator cue. */
static int tracing, prologue_ok;
static unsigned narrated, skipped, waited, sky_last; /* 42h before XPLAIN9 */

static void prologue_voice(unsigned id)
{
    if (id!=narrated+1) prologue_ok=0;
    narrated=id;
    waited=0;
    /* 10235 completes the scene fade before starting narration. */
    if (tracing) {
        if (id<=2) write_slide();                         /* stars, globe initial */
        return;
    }
    if (!memchr(page+320*152,6,320*48)) prologue_ok=0;
    if (id==2 && palette[6]!=0xaa5500) prologue_ok=0;
    if (id==3) {
        /* The dunes begin at row 60. Sky must show through every gap. */
        if (!slide_matches("Desert",0x99b6688bu,0x83c5ba21u)) prologue_ok=0;
        for (int i=60*320;i<80*320;++i)
            if (!palette[page[i]]) {
                printf("Black desert horizon at %d,%d\n",i%320,i/320);
                prologue_ok=0;
                break;
            }
    }
}

static void prologue_tick(void)
{
    time_interrupt(1,1);
    if (runtime.menu_transition) return;                  /* 1C108 */
    ++waited;
    if (narrated==2 || (narrated==6 && !tracing)) {
        /* The first 110 DNVGA 3915h calls republish the same disc.
           The next 110 publish the first one-cell rotation. */
        if (tracing && waited%110==0 && waited<=4000) write_slide();
        if (!tracing && waited==219 && !slide_matches("Globe",0xe8ebf4b8u,0x9a7d3339u)) prologue_ok=0;
        if (!tracing && waited==220 && !slide_matches("Rotated globe",0xaf707f9bu,0x6e824c88u)) prologue_ok=0;
    }
    /* The checked slide 8 waits all 4,001 polls of 1DDB0. */
    if (narrated<8 || waited<=(tracing ? 0u : 4001u)) return;
    /* 10264 dissolves to XPLAIN9, waits 200 ticks, then 13916
       interpolates bank 12 in 64 steps during a 1,200-tick wait. */
    if (sky_last==0x42) {
        sky_last=0x41;
        if (tracing) write_slide();                       /* sky initial */
        else if (!slide_matches("XPLAIN9",0xd9fc7a97u,0xf0baa903u)) prologue_ok=0;
    }
    if (session.sky_delay && sky_last==0x41) sky_last=0x40;
    if (sky_last<=0x40 && session.sky_delay<sky_last) {
        sky_last=session.sky_delay;
        if (tracing) write_slide();                       /* sky step */
        else if (sky_last==32 && !slide_matches("Sky halfway",0xd9fc7a97u,0xb4ec0fbau)) prologue_ok=0;
        else if (!sky_last && !slide_matches("Sky end",0xd9fc7a97u,0xde25a682u)) prologue_ok=0;
    }
}

/* The trace skips slides 1 and 3 to 8 once each; 10292 follows the
   last wait. */
static int prologue_skip(void)
{
    if (!tracing || narrated==2 || skipped==narrated) return 0;
    skipped=narrated;
    return 1;
}

static int run_prologue(int trace)
{
    static const PlayWaits hooks={prologue_tick,prologue_voice,NULL,prologue_skip};
    tracing=trace;
    prologue_ok=1;
    narrated=skipped=waited=0;
    sky_last=0x42;
    uint8_t captions=ui.captions;
    ui.captions=2;
    play_set_waits(&hooks);
    int status=intro_prologue();
    play_set_waits(NULL);
    ui.captions=captions;
    for (int i=0;i<320*152;++i) if (page[i]) prologue_ok=0;
    if (!trace) printf("Prologue status %d narrated %u sky %u\n",status,narrated,sky_last);
    return !status && prologue_ok && narrated==8 && !sky_last && !intro_active();
}
/* The montage for tools/check_prologue.py: rows 1 and 14 after each
   10826 step, then each VER frame of row 31, then a key. TRACE_STATE
   counts the records of a row, a step being seen as the 0826h entry's
   count wrapping; the hooks see the view montage_tick has presented. */
static int trace_state, trace_ok, trace_had, trace_sky_row;
static unsigned trace_frame, trace_elapsed;
static int trace_sky_entry(void)
{
    for (unsigned i=0;i<runtime.callbacks.count;++i)
        if (runtime.callbacks.entries[i].handler==0x0826) return (int)i;
    return -1;
}
static void trace_view(void)
{
    fwrite(page+24*320,1,320*152,stdout);
    for (int i=128;i<208;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
}
static void trace_tick(void)
{
    int sky=trace_sky_entry();
    unsigned elapsed=sky>=0 ? runtime.callbacks.entries[sky].elapsed : 0;
    if (sky>=0 && trace_sky_row<2 && (!trace_state ? !trace_had : elapsed<trace_elapsed)) {
        trace_view();
        if (trace_state++==(trace_sky_row ? 40 : 60)) {
            trace_state=0;
            ++trace_sky_row;
        }
    }
    trace_had=sky>=0;
    trace_elapsed=elapsed;
    if (trace_frame && (unsigned)movie.shown!=trace_frame && trace_frame<53) {
        trace_frame=movie.shown;
        fwrite(page,1,64000,stdout);
        if (trace_frame==53) trace_ok=1;
    }
    time_interrupt(1,1);
}
static void trace_effect(unsigned id)
{
    if (id!=EFFECT_WORM || trace_sky_row!=2) return;
    uint32_t length=(uint32_t)movie.size;
    fwrite(&length,4,1,stdout);
    fwrite(movie.data,1,length,stdout);
    trace_frame=1;
}
static void trace_release(void)
{
    if (movie.shown!=11) trace_ok=0;
}
static int trace_skip(void)
{
    return trace_ok;
}

static int prologue_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    static const char *const files[]={
        "DNVGA.HSQ","FRESK.HSQ","STARS.HSQ","SKYDN.HSQ","XPLAIN9.HSQ",
        "MAP.HSQ","TABLAT.BIN","GLOBDATA.HSQ","SUNRS.HSQ","SKY.HSQ"
    };
    for (unsigned i=0;i<sizeof files/sizeof *files;++i) {
        size_t length;
        uint8_t *data=archive_load(files[i],&length);
        if (!data) return 1;
        uint32_t n=(uint32_t)length;
        fwrite(&n,sizeof n,1,stdout);
        fwrite(data,1,length,stdout);
        free(data);
    }
    if (!run_prologue(1)) return 1;
    static const PlayWaits hooks={trace_tick,NULL,NULL,trace_skip,NULL,NULL,
                                  trace_release,NULL,NULL,trace_effect};
    trace_state=trace_ok=trace_had=trace_sky_row=0;
    trace_frame=trace_elapsed=0;
    play_set_waits(&hooks);
    ui.audio_flags|=16;                 /* Music Off: 1AD57 and 1AD95 start no song */
    int montage=intro_begin();
    ui.audio_flags&=~16u;
    play_set_waits(NULL);
    if (montage!=1 || !trace_ok) return 1;
    intro_close();
    ui.opening=0;
    for (int desert=0;desert<=1;++desert) {
        world.mode=128;
        world.room=5;
        world.type=desert ? 32 : 16;
        for (int phase=0;phase<128;phase+=7) {
            world.ticks=(uint16_t)phase;
            session.defeat=2;
            for (unsigned i=0;i<256;++i)
                palette[i]=(i<<16)|((255-i)<<8)|i;
            static const PlayWaits flash={flash_tick,NULL,NULL,NULL};
            flash_waits=0;
            play_set_waits(&flash);
            int status=event_defeat();
            play_set_waits(NULL);
            if (status!=1 || flash_waits!=198) return 1;
        }
    }
    return ferror(stdout)!=0;
}

/* 10580 from row 0337h without music, 1DDF0 waiting each sixth word,
   to a key back at row 0337h. The Irulan film adds its voice
   (BOOK_START_SOUND) and its 1AC14 stop to the montage's. */
static unsigned voices, effects, releases;
static void count_audio(int phase)
{
    if (phase==BOOK_START_SOUND) ++voices;
}
static void count_effect(unsigned id)
{
    if (id==3 || id==EFFECT_WORM) ++effects;
}
static void count_stop(void)
{
    ++effects;
}
static void count_release(void)
{
    ++releases;
}

/* The attract loop of 10580 runs until a key: press one when the second pass
   is back at row 0337's film. */
static int left_virgin;
static int sequence_skip(void)
{
    if (movie.descriptor && movie.descriptor!=0x15) left_virgin=1;
    return left_virgin && movie.descriptor==0x15;
}

static int sequence(void)
{
    static const PlayWaits hooks={NULL,NULL,NULL,sequence_skip,NULL,NULL,count_release,
                                  NULL,count_audio,count_effect,count_stop};
    voices=effects=releases=0;
    left_virgin=0;
    unsigned start=(unsigned)runtime.ticks;
    play_set_waits(&hooks);
    ui.audio_flags|=16;                 /* Music Off: 1AD57 and 1AD95 start no song */
    int status=intro_begin();
    ui.audio_flags&=~16u;
    play_set_waits(NULL);
    unsigned ticks=(unsigned)runtime.ticks-start;
    printf("Sequence status %d ticks %u voices %u effects %u releases %u\n",
           status,ticks,voices,effects,releases);
    return status==1 && !intro_active() && voices==8 && effects==4 && releases==1 &&
           world.ticks==2;
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    time_reset();
    if (argc==2 && !strcmp(argv[1],"--dos")) {
        int result=prologue_trace();
        text_close();
        game_shutdown();
        archive_close();
        return result;
    }
    static unsigned char sky[64000];
    static unsigned colors[256];
    for (unsigned tick=0;tick<1148;tick+=4) {
        int expected=tick<288 ? SHIP_PAN : tick<488 ? SHIP_NARRATION :
                     tick<716 ? SHIP_LAUNCH : tick<848 ? SHIP_COAST : SHIP_PAN;
        if (shipment_frame(tick,sky,colors)!=expected) return 1;
    }
    if (shipment_frame(1148,sky,colors)!=SHIP_COMPLETE) return 1;
    if (!sequence() || !run_prologue(0)) return 1;
    intro_close();
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

/* Emit native phrase erase pages for tools/check_phrase.py. Each case
   opens the merchant (troop 3 for the ticks) on a random room page with a separate backdrop,
   draws a dialogue phrase as subtitles or a balloon (portrait_load,
   portrait_phrase and portrait_present, against DOS 191A0, 18B11 and
   1978E), then
   takes it away through one of: portrait ticks with the subtitles up
   (1908C restore_caption_strip inside refresh) then 18C8A
   erase_previous_phrase and 198AF erase_caption_and_portrait; 198AF
   alone; or 1A0F1 check_phrase_balloon_override with a random 28E7
   and record bit 10h, followed by 198AF. After every step the probe
   writes the full 320x200 page, the D824 seed and the DS words the
   routines store.

   The probe includes dialogue.c for check_phrase_balloon_override. */
#include "../src/dialogue.c"
#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x13579bdfu;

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

/* 199BE steps the body; the timer list advances by the same CE7A
   ticks (tests/text.c voice_step). */
static int step(unsigned ms)
{
    static unsigned last;
    if (ms<last) last=0;
    int result=portrait_step(ms,page,palette);
    if (result<0) return result;
    time_callbacks_tick(ms/5-last/5);
    last=ms;
    return 0;
}

static void emit(unsigned tag)
{
    putchar((int)tag);
    fwrite(page,1,sizeof page,stdout);
    put_word(random_masked_state());
    put_word(session.phrase_shown);       /* 479E */
    put_word(session.portrait_frame!=0);  /* 47C8 */
    putchar(session.mirror_portraits);    /* 47C3 */
    put_word(ui.caption.flags);           /* 1BEA */
    put_word(ui.portrait.flags);          /* 1BF8 */
    put_word(ui.viewport.flags);          /* 1C06 */
    putchar(ui.captions);                 /* 28E7 */
}

static int send_file(const char *name)
{
    size_t size;
    uint8_t *file=archive_load(name,&size);
    if (!file) return 0;
    uint32_t length=(uint32_t)size;
    fwrite(&length,4,1,stdout);
    fwrite(file,1,size,stdout);
    free(file);
    return 1;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !text_init()) return 1;
    const char *files[]={"DNVGA.HSQ","DNCHAR.BIN","DNCHAR2.BIN","ICONES.HSQ","SMUG.HSQ","FRM1.HSQ"};
    for (unsigned i=0;i<sizeof files/sizeof *files;++i)
        if (!send_file(files[i])) return 1;
    enum { CASES=72 };
    for (unsigned k=0;k<CASES;++k) {
        char s[1024];
        unsigned mode=k&1, scenario=k/2%3;
        if (!game_init(42) || !state_init() || !text_language(0)) return 1;
        if (!text_read(1,1+5*k,0,s,sizeof s)) return 1;
        if (!mode && !scenario) {
            /* The tallest strips, for the body's dirty rectangle. */
            static unsigned id=1;
            static uint8_t trial[64000];
            for (;;++id) {
                if (id>479) return 1;
                if (text_read(1,id,0,s,sizeof s) && text_subtitles(trial,s,240) &&
                    session.caption_top<110) break;
            }
            ++id;
        }
        world.location=(uint16_t)site_offset(world.sites);
        world.sites[0].region=1;
        world.current_view=0;
        ui.opening=0;
        session.display_flags=0;
        ui.caption.flags=ui.caption.handler=ui.viewport.flags=0;
        ui.captions=(uint8_t)mode;
        for (unsigned i=0;i<320*200;++i) page[i]=(uint8_t)rnd(256);
        memset(palette,0,sizeof palette);
        uint16_t size=(uint16_t)strlen(s);
        putchar((int)k);
        put_word(size);
        fwrite(s,1,size,stdout);
        fwrite(page,1,sizeof page,stdout);
        /* The ticks use troop 3 (FRM1), whose body reaches row 144. */
        if (!portrait_load(scenario ? 13 : 14,scenario ? 0 : 3,page,palette)) return 1;
        static const uint16_t margins[2][4]={{0,5,0,1},{40,16,16,16}}; /* 19F6A for a balloon */
        memcpy(&session.margin_left,margins[mode!=0],sizeof margins[0]);
        portrait_phrase(page,palette,s,mode);
        if (!portrait_present(0,0,page,palette)) return 1;
        emit(0);
        if (scenario==0) {
            for (unsigned i=1;i<=48;++i) {
                if (step(i*40)<0) return 1;
                emit(1);
            }
            erase_previous_phrase(page);
            emit(2);
        } else if (scenario==2) {
            uint8_t record[4]={0,0,(uint8_t)(rnd(2)<<4|rnd(16)),0};
            ui.captions=(uint8_t)(mode ? 1+rnd(2) : 0);
            putchar(ui.captions);
            putchar(record[2]);
            check_phrase_balloon_override(record);
            emit(4);
        }
        erase_caption_and_portrait(page);
        emit(3);
    }
    portrait_close();
    game_shutdown();
    text_close();
    archive_close();
    return ferror(stdout)!=0;
}

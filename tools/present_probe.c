/* Emit native 188D2 present_phrase_section cases for
   tools/check_present.py.

   The probe includes phrase.c and renames portrait_phrase, the 18B11
   leaf, to a recorder that keeps whether a page was laid out (mode below
   2 and a nonempty page); the state takes 18CCD's balloon or subtitle
   branch. Each case substitutes a page (the first or a
   later section) through text_spoken_page (18944 into A6B0), stores 47B6
   as 188D2 does and runs present_phrase_page (188DA).

   The trace starts with COMMAND1.HSQ, PHRASE11.HSQ and PHRASE12.HSQ. A
   case is tag 1, its input (DS:0000..3CBB, Session at 46D6, the 1E3B7
   seed D824, the bank, the phrase, its section and the caption mode) and
   its result: the page, the laid-out flag, the leaf count, DS, Session
   and the seed. Tag 0 ends it. */
#include "portrait.h"

static int laid_out, caption_calls;
static void rec_portrait_phrase(unsigned char *screen,unsigned *colors,const char *s,unsigned mode)
{
    (void)screen; (void)colors;
    ++caption_calls;
    laid_out|=mode<2 && s && *s;
}
#define portrait_phrase rec_portrait_phrase
#include "../src/phrase.c"
#undef portrait_phrase
#include "dos_image.h"
#include "init.h"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x51e3d07u;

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

static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    put_word(random_masked_state());
}

static unsigned phrases[3];
static void present_case(void)
{
    unsigned bank=1+rnd(2);
    unsigned number=1+rnd(phrases[bank]);
    unsigned captions=rnd(3);
    session.defeat=(uint8_t)(rnd(6)==0);
    /* 1A0FE: mixer_caption_mode keeps 28E7 below 2 for the defeat. */
    if (session.defeat && captions==MIXER_NO_SUBTITLES) captions=MIXER_BALLOONS;
    ui.captions=(uint8_t)captions;
    session.phrase_shown=(uint16_t)rnd(4);
    world.current_view=(uint8_t)rnd(256);
    ui.viewport.flags=(uint16_t)rnd(65536);
    ui.caption.flags=(uint16_t)rnd(65536);
    ui.caption.bounds=(PanelBounds){(int16_t)rnd(320),(int16_t)rnd(200),(int16_t)rnd(320),(int16_t)rnd(200)};
    /* 18CCD takes the balloon or the subtitles: no map (46EB), obituary
       (47C4 FFFFh) or opening strip (227D). */
    session.display_flags=0;
    session.speaker=0;
    ui.opening=0;
    putchar(1);
    emit_state();
    char caption[1024];
    unsigned suffix, part=0;
    uint16_t next;
    if (!text_spoken_page(bank,number,0,caption,sizeof caption,0,&suffix,&next)) caption[0]=0;
    while (next && rnd(4) && text_spoken_page(bank,number,part+1,caption,sizeof caption,0,&suffix,&next))
        ++part;
    putchar((int)bank);
    put_word(number);
    putchar((int)part);
    putchar((int)captions);
    session.phrase_next=next;                           /* 189C8 */
    laid_out=caption_calls=0;
    memcpy(phrase_page,caption,sizeof caption);
    present_phrase_page();
    size_t n=strlen(caption);
    put_word((unsigned)n);
    fwrite(caption,1,n,stdout);
    putchar(laid_out);
    putchar(caption_calls);
    emit_state();
}

static uint8_t *resource(const char *name,size_t *size)
{
    uint8_t *data=archive_load(name,size);
    if (!data || *size>=65536) {
        free(data);
        return NULL;
    }
    put_word((unsigned)*size);
    fwrite(data,1,*size,stdout);
    return data;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    size_t size;
    uint8_t *data=resource("COMMAND1.HSQ",&size);
    if (!data) return 1;
    free(data);
    for (unsigned bank=1;bank<=2;++bank) {
        data=resource(bank==1 ? "PHRASE11.HSQ" : "PHRASE12.HSQ",&size);
        if (!data) return 1;
        phrases[bank]=(data[0]|data[1]<<8)/2;
        free(data);
    }
    for (unsigned i=0;i<1500;++i) present_case();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

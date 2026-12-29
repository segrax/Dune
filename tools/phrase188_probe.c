/* Emit native cases for tools/check_phrase188.py: a dialogue line in
   room 1 of a site after initial_game_view, presented the way 19F9E
   does for a local speaker. Each case is tag 1, the speaker, the phrase
   (0800h or'ed, or 0) and its bank, then three states: after
   load_portrait (19FEF 13AF9, 19FF3 191A0), after present_phrase (188AF)
   and after present_portrait (1A0AA 1978E, without a voice). A second
   phrase of the same speaker follows on some cases (tag 2 and its
   phrase, bank and the two later states), which 18C8A erases first.
   Each state is DS:0000..3CBB, the session at 46D6..4725, the page and
   the DAC, then the whole session and the D824 random states. 180DF
   (46EB bit 6) is a recorder: the
   check stubs it in DOS, where check_chiefreport runs it. Tag 0 ends. */
#include "map.h"
static int marches;
static int rec_march(uint8_t *screen,unsigned *colors,uint16_t phrase)
{
    (void)screen; (void)colors; (void)phrase;
    ++marches;
    return 1;
}
#define map_scene_march_prompt rec_march
#include "../src/play.c"
#include "../src/phrase.c"
#undef map_scene_march_prompt
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include "intro.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static_assert(sizeof(Session)==0x188, "46D6..485D");
static_assert(offsetof(Session,phrase)==0x4780-0x46d6, "4780");
static_assert(offsetof(Session,phrase_words)==0x478c-0x46d6, "478C");
static_assert(offsetof(Session,phrase_shown)==0x479e-0x46d6, "479E");

static uint32_t seed=0x188afu;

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

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,0x50,stdout);
    fwrite(page,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
    fwrite(&session,1,sizeof session,stdout);
    putchar(marches);
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state()};
    fwrite(words,1,sizeof words,stdout);
}

static int start(unsigned site)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=(uint16_t)(0x100+28*(site-1));
    set_start_location((unsigned)world.sites[site-1].type<<8|1u,site<<8|128u);
    world.last_site=world.location;
    world.current_view=0xff;
    return initial_game_view();
}

/* A random record of the dialogue: the line's phrase, bank and flags. */
static unsigned pick_line(void)
{
    for (;;) {
        unsigned group=rnd((unsigned)dialogue.count);
        unsigned begin=dialogue.bytes[2*group]|dialogue.bytes[2*group+1]<<8;
        unsigned end=group+1<dialogue.count ?
            (unsigned)(dialogue.bytes[2*group+2]|dialogue.bytes[2*group+3]<<8) : (unsigned)dialogue.size;
        if (end<begin+4) continue;
        unsigned off=begin+4*rnd((end-begin)/4);
        const uint8_t *record=dialogue.bytes+off;
        if ((record[0]|record[1]<<8)==0xffff) continue;
        memset(&line,0,sizeof line);
        line.actor=session.speaker;
        line.bank=dialogue_phrase_bank(off);
        line.phrase=(unsigned)((record[2]&3)<<8|record[3]);
        line.offset=off;
        line.action=record[0]&15;
        session.line_flags=(uint16_t)(record[0]|record[1]<<8); /* 19FF9 47DE */
        return 0x800|line.phrase;
    }
}

static void phrase_case(unsigned tag)
{
    unsigned phrase=rnd(16) ? pick_line() : 0;
    if (!phrase) memset(&line,0,sizeof line);
    session.phrase_mode=(uint8_t)rnd(256);
    ui.captions=(uint8_t)rnd(3);
    session.display_flags=(uint8_t)(rnd(10) ? 0 : 0x40);
    marches=0;
    putchar((int)tag);
    put_word(phrase);
    putchar((int)line.bank);
    putchar(session.phrase_mode);
    putchar(ui.captions);
    putchar(session.display_flags);
    put_word(session.line_flags);
    if (tag==1) {
        put_word(session.speaker);
        put_word(ui.portrait_id);
        prepare_dialogue_display();  /* 19F31 19F40: the 4784 margins */
        if (!load_portrait(session.speaker)) exit(5);
        put_state();
    }
    phrase_select_line(&line);
    if (!present_phrase((uint16_t)phrase)) exit(6);
    put_state();
    if (!present_portrait(session.speaker,0,0)) exit(7);
    put_state();
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    static const unsigned sites[]={1,5,12,26};
    for (unsigned i=0;i<48;++i) {
        if (!start(sites[i%4])) return 2;
        session.speaker=(uint16_t)rnd(14);
        session.phrase_shown=(uint16_t)rnd(2);
        phrase_case(1);
        if (rnd(2)) phrase_case(2);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

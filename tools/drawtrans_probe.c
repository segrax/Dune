/* Emit native 1C108 draw_with_transition and 1C102 cases for
   tools/check_drawtrans.py.

   Each case gives its kind, the old page and DAC and the new ones the
   composition draws, then every distinct page and palette the native
   shows at its waits (marker 2), 0, the DCE6 hold seen while composing
   and the page, palette and DCE6 after. Kinds 0 and 1 are
   transition.c's draw_map_transition with transitions 0 (DX FFFFh, the
   1B8DB globe reveal 2CFE) and 2 (15A50, the map spiral 2A68); kinds 2
   to 4 are intro.c's draw_with_transition with 10h, 36h and 38h after
   3959h (105AB; 38h as 12D04, without it or a new palette), and kind 5 is 1C102, 3959h and 3Ah. The probe includes
   intro.c for its static draw_with_transition and save_and_fade. */
#include "../src/intro.c"
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x51c3a7u;
static uint8_t old_page[64000], new_page[64000], last[64000];
static unsigned old_dac[256], new_dac[256], last_dac[256];
static unsigned hold;
static int shown;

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

static void put_palette(const unsigned *dac)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8)
            putchar((dac[i]>>shift)&63);
}

static int resource(const char *name)
{
    size_t n;
    uint8_t *bytes=archive_load(name,&n);
    if (!bytes) return 0;
    put_word((unsigned)(n&0xffff));
    put_word((unsigned)(n>>16));
    fwrite(bytes,1,n,stdout);
    free(bytes);
    return 1;
}

/* wait_irq: the screen as shown, when it changed. */
static void tick(void)
{
    ++runtime.ticks;
    if (shown && !memcmp(last,page,sizeof last) && !memcmp(last_dac,palette,sizeof last_dac))
        return;
    shown=1;
    memcpy(last,page,sizeof last);
    memcpy(last_dac,palette,sizeof last_dac);
    putchar(2);
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
}

static int compose_map(void)
{
    hold=runtime.menu_transition;
    memcpy(page,new_page,sizeof page);
    memcpy(palette,new_dac,sizeof palette);
    return 1;
}

static int compose_intro(void)
{
    hold=runtime.menu_transition;
    memcpy(front_page,new_page,sizeof new_page);
    memcpy(colors,new_dac,sizeof colors);
    return 1;
}

static void fill(uint8_t *p,unsigned *dac)
{
    unsigned style=rnd(3);
    for (unsigned i=0;i<64000;++i)
        p[i]=(uint8_t)(style==0 ? rnd(256) : style==1 ? (i/320*3+i%320)/7 : rnd(8)*31);
    for (unsigned i=0;i<256;++i) {
        unsigned c=0;
        for (int shift=2;shift<=18;shift+=8) {
            unsigned v=rnd(64);
            c|=((v<<2)|(v>>4))<<shift;
        }
        dac[i]=c;
    }
}

static int run_case(unsigned kind)
{
    static const unsigned types[]={0,2,0x10,0x36,0x38,0x3a};
    fill(old_page,old_dac);
    fill(new_page,new_dac);
    /* 12D04's 38h BP draws a page without installing a palette. */
    if (types[kind]==0x38) memcpy(new_dac,old_dac,sizeof new_dac);
    putchar((int)kind);
    fwrite(old_page,1,sizeof old_page,stdout);
    put_palette(old_dac);
    fwrite(new_page,1,sizeof new_page,stdout);
    put_palette(new_dac);
    memcpy(page,old_page,sizeof page);
    memcpy(palette,old_dac,sizeof palette);
    memcpy(colors,old_dac,sizeof colors);
    memcpy(frame,old_page,sizeof frame);
    shown=0;
    hold=0;
    int ok;
    if (kind<2) ok=draw_map_transition(types[kind],compose_map,page,palette,tick);
    else if (types[kind]==0x3a) ok=save_and_fade(compose_intro);
    else {
        /* 105AB's 3959h for 10h and 36h; 38h (12D04) keeps the DBDEh
           page and 5BFh DAC the case starts with, which are the same. */
        intro_capture();
        ok=draw_with_transition(types[kind],compose_intro);
    }
    if (ok!=1) return 0;
    putchar(0);
    putchar((int)hold);
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
    putchar(runtime.menu_transition);
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    if (!resource("DNVGA.HSQ")) return 1;
    play_set_waits(&hooks);
    for (unsigned round=0;round<2;++round)
        for (unsigned kind=0;kind<6;++kind)
            if (!run_case(kind)) return 1;
    putchar(255);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

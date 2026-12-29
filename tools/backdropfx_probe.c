/* Emit native cases of 1C0D5 run_backdrop_effect for
   tools/check_backdropfx.py, one frame per DOS tick or call:
     00  globe_zoom.c pixelate passes (DNVGA 3581), one per CE7A tick;
     0A  transition.c draw_report_signal (3500), one per six-tick call;
     0C  ripple.c advance (276C), one per twelve-tick call;
     12  transition.c backdrop_effect slide_up steps (3429);
     18  menu_motion.c effect passes 17..1 (3382), one per 1D280 call.

   The DNVGA resource comes first. Each record starts with its effect
   byte and its inputs; frames are whole 320 by 200 pages. 255 ends the
   trace. */
#ifdef _MSC_VER
#pragma warning(disable:4459)
#endif
#include "../src/globe_zoom.c"
#include "../src/ripple.c"
#include "../src/menu_motion.c"
#include "archive.h"
#include "game.h"
#include "init.h"
#include "state.h"
#include "transition.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { PAGE=320*200 };
static uint8_t back[PAGE], screen[PAGE];
static uint32_t seed=0x51c0d5u;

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

static void fill(uint8_t *page,unsigned style)
{
    for (unsigned i=0;i<PAGE;++i)
        page[i]=(uint8_t)(style==0 ? rnd(256) : style==1 ? i%320+i/320 : rnd(4)*51+style);
}

static void pages(void)
{
    fill(back,rnd(4));
    fill(screen,rnd(4));
    fwrite(back,1,PAGE,stdout);
    fwrite(screen,1,PAGE,stdout);
}

static void frame(void)
{
    putchar(1);
    fwrite(screen,1,PAGE,stdout);
}

/* 1BD00 passes the box less one pixel on each side; HOLD is its 0Ah.
   1BC99 grows its first box to ten columns and five rows (at least six
   by five after clipping), so every box has a pixel pair. */
static void pixelation(Box box)
{
    putchar(0);
    put_word((unsigned)box.left);
    put_word((unsigned)box.top);
    put_word((unsigned)box.right);
    put_word((unsigned)box.bottom);
    pages();
    pixelate_globe_interior(screen,back,box,frame);
    putchar(0);
}

static void signal(unsigned calls)
{
    putchar(0x0a);
    pages();
    put_word(calls);
    for (unsigned i=0;i<calls;++i) {
        draw_report_signal(screen,back);
        fwrite(screen,1,PAGE,stdout);
    }
}

/* Sky above row 80, water below with a few dry and bright pixels. */
static int pool(unsigned calls)
{
    putchar(0x0c);
    for (unsigned i=0;i<PAGE;++i) {
        unsigned x=i%320, y=i/320;
        screen[i]=(uint8_t)(y<80 ? x%128 : rnd(40)==0 ? rnd(128) : rnd(60)==0 ? 240+rnd(16)
                            : 128+(x/8+y/6)%100);
    }
    fwrite(screen,1,PAGE,stdout);
    put_word(calls);
    if (!ripple_start(screen)) return 0;
    for (unsigned i=0;i<calls;++i) {
        advance();
        fwrite(screen,1,PAGE,stdout);
    }
    ripple_stop();
    return 1;
}

static void slide(const unsigned rect[4])
{
    static uint8_t start[PAGE];
    putchar(0x12);
    for (unsigned i=0;i<4;++i) put_word(rect[i]);
    pages();
    memcpy(start,screen,PAGE);
    for (unsigned n=1;;++n) {
        memcpy(screen,start,PAGE);
        if (backdrop_effect(0x12,rect,n,back,screen)<n) break;
        frame();
    }
    putchar(0);
}

static void menu(void)
{
    putchar(0x18);
    pages();
    save(&motion.old_menu,screen);
    save(&motion.new_menu,back);
    memcpy(motion.page,screen,PAGE);
    for (unsigned pass=17;pass;--pass) {
        effect(pass);
        fwrite(motion.page,1,PAGE,stdout);
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    if (!resource("DNVGA.HSQ")) return 1;
    static const Box boxes[]={{140,60,180,80},{96,15,234,134},{150,70,153,73},
                              {100,30,131,47},{200,100,204,104},{120,50,122,53}};
    for (unsigned i=0;i<sizeof boxes/sizeof *boxes;++i) pixelation(boxes[i]);
    for (unsigned i=0;i<4;++i) {
        Box box={96+(int)rnd(100),15+(int)rnd(80),0,0};
        box.right=box.left+6+(int)rnd(130-(unsigned)(box.left-96)/2);
        box.bottom=box.top+2+(int)rnd(40);
        pixelation(box);
    }
    signal(155);
    signal(160);
    if (!pool(70)) return 2;
    static const unsigned rects[][4]={{0,0,320,152},{0,0,320,200},{8,10,300,40},{17,3,178,9}};
    for (unsigned i=0;i<sizeof rects/sizeof *rects;++i) slide(rects[i]);
    for (unsigned i=0;i<3;++i) {
        unsigned rect[4]={rnd(150),rnd(100),0,0};
        rect[2]=rect[0]+1+rnd(320-rect[0]);
        rect[3]=rect[1]+6+rnd(100);
        slide(rect);
    }
    menu();
    menu();
    putchar(255);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

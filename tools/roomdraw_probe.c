/* Emit native cases for tools/check_roomdraw.py: the panel loops of
   play.c (117E6 advance_panel_animation, 1181E rewind_panel_animation,
   11803 retract_panel_over_saved_strip) and 137AD draw_desert_sun of
   rescue.c. The probe includes both files for their static routines. */
#include "../src/play.c"
#include "../src/rescue.c"
#include "../src/dispatch.c"
#include "archive.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t base[64000];

static uint32_t seed=0x5eed1u;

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
static unsigned ticks;

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

/* 1E387 wait_ticks(8) is eight wait_irq calls; emit the page at the
   first of each eight, where DOS enters 1E387. */
static void tick(void)
{
    if (ticks++%8==0) {
        putchar(1);
        fwrite(page,1,sizeof page,stdout);
    }
    ++runtime.ticks;
}

static int panel(int entry,unsigned start,unsigned flag)
{
    memcpy(page,base,sizeof page);
    hud_save_panel_background(page);
    world.panel_frame=(uint8_t)start;
    if (!hud_panel_animation(page,start)) return 0;
    world.flight=(uint8_t)(entry==0 ? flag : 0);
    ui.captions=(uint8_t)(entry==2 ? flag : 0);
    ticks=0;
    int ok=entry==0 ? advance_panel_animation() :
           entry==1 ? rewind_panel_animation()>0 : retract_panel_over_saved_strip()>0;
    if (!ok) return 0;
    if (ticks%8) return 0;
    putchar(0);
    putchar(world.panel_frame);
    fwrite(page,1,sizeof page,stdout);
    world.flight=0;
    ui.captions=0;
    return !ferror(stdout);
}

/* 1A541 close_options over the panel at each pose, with and without
   the opening's flag that skips the 1C517 redraw. */
static int options(void)
{
    static const PanelBounds inside={10,10,300,190};
    for (unsigned captions=0;captions<3;++captions)
        for (unsigned frame=0;frame<=10;frame+=5)
            for (unsigned opening=0;opening<2;++opening) {
                for (unsigned i=0;i<sizeof page;++i) {
                    page[i]=(uint8_t)(i*13+i/320);
                    options_backdrop[i]=(uint8_t)(i*5+i/320*3+captions);
                }
                ui.captions=(uint8_t)captions;
                ui.saved_captions=0xee;
                ui.opening=(uint8_t)opening;
                world.panel_frame=(uint8_t)frame;
                set_cursor_rectangle(&inside);
                set_input_handlers(INPUT_MAP);
                if (close_options()!=DISPATCH_REDRAW) return 0;
                putchar(ui.saved_captions);
                putchar((int)choose_cursor_shape(100,100));
                put_word(ui.input_handlers);
                fwrite(page,1,sizeof page,stdout);
            }
    ui.captions=0;
    ui.opening=0;
    world.panel_frame=0;
    return !ferror(stdout);
}

static int sun(void)
{
    for (int pass=0;pass<3;++pass) {
        for (unsigned i=0;i<sizeof page;++i)
            page[i]=(uint8_t)(pass==0 ? 0 : pass==1 ? i*7+i/320 : 255-i%251);
        memset(palette,0,sizeof palette);
        if (!draw_desert_sun()) return 0;
        fwrite(page,1,sizeof page,stdout);
        for (int i=0;i<256;++i)
            for (int shift=18;shift>=2;shift-=8)
                putchar((palette[i]>>shift)&63);
    }
    return !ferror(stdout);
}

/* 139B9 under event_defeat: room_sky into a separate target palette. */
static int sky(void)
{
    static unsigned target[256];
    for (int desert=0;desert<2;++desert)
        for (int opening=0;opening<2;++opening)
            for (int bank=8;bank<=40;++bank) {
                for (unsigned i=0;i<256;++i) {
                    unsigned c=0;
                    for (unsigned k=0;k<3;++k) {
                        unsigned v=(i*3+k)%64;
                        c=c<<8|(v<<2|v>>4);
                    }
                    target[i]=c;
                }
                ui.opening=(uint8_t)opening;
                if (!room_sky(target,bank,desert)) return 0;
                for (int i=0;i<256;++i)
                    for (int shift=18;shift>=2;shift-=8)
                        putchar((target[i]>>shift)&63);
            }
    ui.opening=0;
    return !ferror(stdout);
}

/* 1DC20 update_cursor in dispatch.c with 1DC6A's rectangle, the mixer
   control and the last drawn hotspot and mask. */
static int cursor(void)
{
    static PanelBounds r;
    for (unsigned n=0;n<4000;++n) {
        int16_t x=(int16_t)(rnd(360)-20),y=(int16_t)(rnd(240)-20);
        r.left=(int16_t)rnd(200);
        r.top=(int16_t)rnd(120);
        r.right=(int16_t)(r.left+1+rnd(120));
        r.bottom=(int16_t)(r.top+1+rnd(60));
        int rectangle=rnd(8)!=0;
        ui.mixer_control=(uint8_t)(rnd(10)==0);
        runtime.pointer_x=x;
        runtime.pointer_y=y;
        runtime.cursor_x=rnd(2) ? x : (int16_t)(x+rnd(3)-1);
        runtime.cursor_y=rnd(2) ? y : (int16_t)(y+rnd(3)-1);
        static const int8_t visible[]={0,0,-1,1,-128};
        runtime.cursor_visible=visible[rnd(5)];
        runtime.cursor_offset=(uint16_t)(CURSOR_SHAPES_BASE+0x44*rnd(6));
        if (rectangle) set_cursor_rectangle(&r); else clear_cursor_rectangle();
        putchar(ui.mixer_control);
        putchar(rectangle);
        put_word((uint16_t)r.left); put_word((uint16_t)r.top);
        put_word((uint16_t)r.right); put_word((uint16_t)r.bottom);
        put_word((uint16_t)x); put_word((uint16_t)y);
        put_word((uint16_t)runtime.cursor_x); put_word((uint16_t)runtime.cursor_y);
        putchar((uint8_t)runtime.cursor_visible);
        put_word(runtime.cursor_offset);
        putchar(update_cursor());
        put_word((uint16_t)runtime.cursor_x); put_word((uint16_t)runtime.cursor_y);
        putchar((uint8_t)runtime.cursor_visible);
        put_word(runtime.cursor_offset);
    }
    clear_cursor_rectangle();
    ui.mixer_control=0;
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !resource("DNVGA.HSQ") || !resource("ICONES.HSQ") ||
        !resource(resource_name(34))) return 1;
    play_set_waits(&hooks);
    for (unsigned i=0;i<sizeof base;++i) base[i]=(uint8_t)(i*13+i/320);
    for (int entry=0;entry<3;++entry)
        for (unsigned start=0;start<=10;++start)
            for (unsigned flag=0;flag<(entry==1 ? 1u : 3u);++flag)
                if (!panel(entry,start,flag)) return 1;
    if (!options() || !sun() || !sky() || !cursor()) return 1;
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

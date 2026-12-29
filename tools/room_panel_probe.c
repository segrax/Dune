/* Emit native records of 1D717 select_room_panel (hud.c) for
   tools/check_room_panel.py. Each case randomizes 46EB, 11C9, the right
   panel sprite at 1B0C and the flags and sprites of the 1C76 room
   template, then calls select_room_panel on a page filled with 55h.
   The probe includes hud.c for its statics. sprite_draw is a drawing
   callee: its index and position are logged. The 38DD and 38D9 fills
   stay in the page. Each record carries DS:0000..3CBB and Session
   before and after the call, the drawn sprites and the page. */
#define sprite_draw probe_sprite_draw
#include "../src/hud.c"
#undef sprite_draw
#include "dos_image.h"
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint16_t drawn[16][3];
static unsigned drawn_count;

int probe_sprite_draw(const unsigned char *data,size_t size,int index,
                      unsigned char *screen,unsigned int *colours,int x,int y)
{
    (void)data; (void)size; (void)screen; (void)colours;
    if (drawn_count<16) {
        drawn[drawn_count][0]=(uint16_t)index;
        drawn[drawn_count][1]=(uint16_t)x;
        drawn[drawn_count][2]=(uint16_t)y;
    }
    ++drawn_count;
    return 1;
}

static uint32_t seed=0x1d717u;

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
}

static uint16_t random_flags(void)
{
    static const uint16_t flags[]={0,0x20,0x40,0x60,0x80,0xc0,0xa0};
    return flags[rnd(sizeof flags/sizeof *flags)];
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    World base_world=world;
    Session base_session=session;
    Interface base_ui=ui;
    static uint8_t screen[64000];
    static unsigned pal[256];
    static const uint8_t tiles[1]={0};
    for (unsigned i=0;i<600;++i) {
        world=base_world;
        session=base_session;
        ui=base_ui;
        session.display_flags=(uint8_t)(rnd(2) ? 0 : rnd(256));
        world.flight=(uint8_t)(rnd(2) ? 0 : rnd(256));
        ui.hud_items[2].sprite=(uint16_t)(rnd(4) ? rnd(9) : rnd(65536));
        PanelControl *item=&ui.room_panel.background;
        for (unsigned k=0;k<6;++k) {
            item[k].flags=random_flags();
            if (rnd(4)==0) item[k].sprite=rnd(2) ? 0xffff : (uint16_t)rnd(100);
        }
        putchar(1);
        emit_state();
        memset(screen,0x55,sizeof screen);
        drawn_count=0;
        int ok=select_room_panel(tiles,sizeof tiles,screen,pal);
        emit_state();
        putchar(ok);
        putchar((int)drawn_count);
        for (unsigned k=0;k<drawn_count && k<16;++k)
            for (unsigned j=0;j<3;++j) put_word(drawn[k][j]);
        fwrite(screen,1,sizeof screen,stdout);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

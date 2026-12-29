/* Emit native panel view changes for tools/check_viewfx.py.

   Each case is a palace room page with the HUD and the room menu: the
   page, palette and DS 0000..3CBB before, then after 118EE
   open_palace_plan, after 119FC close_palace_plan and after 1A3F0
   play_options. Then 1AEDE open_book from a panel pose: the
   backdrop under the panel, the page at the first of each eight ticks
   of its 1181E rewind, every 15 ms frame of the 34h dissolve and the
   page, palette and DS after, then 1B18B close_book the same way.
   The probe includes play.c and dispatch.c
   for their statics. */
#include "../src/play.c"
#include "../src/dispatch.c"
#include "archive.h"
#include "dos_image.h"
#include "sprite.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t ds[0x3cbc];

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes) return 0;
    put_word((unsigned)(size&0xffff));
    put_word((unsigned)(size>>16));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static void put_palette(const unsigned *colors)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8)
            putchar((colors[i]>>shift)&63);
}

static void put_state(void)
{
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    put_word(random_masked_state());
}

static unsigned ticks,book_ticks;
static int book_mode;

/* wait_irq. During draw_book_transition each call follows a 5 ms
   step; DNVGA 2572 waits once per 15 ms pass of 34h. Otherwise
   1E387 wait_ticks(8) is entered once per eight calls. */
static void tick(void)
{
    const unsigned *colors=NULL;
    const uint8_t *frame=book_mode ? book_frame(&colors) : NULL;
    if (frame) {
        if (book_ticks++%3==0) {
            putchar(2);
            fwrite(frame,1,64000,stdout);
            put_palette(colors);
        }
    } else if (book_mode && ticks++%8==0) {
        putchar(1);
        fwrite(page,1,sizeof page,stdout);
    }
    ++runtime.ticks;
}

static int book_case(unsigned pose,unsigned start)
{
    for (unsigned i=0;i<256;++i) palette[i]=(i*0x10305u+pose*0x40404u)&0xfcfcfcu;
    size_t size;
    uint8_t *por=archive_load("POR.HSQ",&size);
    static uint8_t scratch[64000];
    int drawn=por && sprite_draw(por,size,0,scratch,palette,0,0);
    free(por);
    if (!drawn) return 0;
    world.type=0x20;
    world.room=(uint8_t)(2+pose%10);
    world.ticks=(uint16_t)((pose/2)*64);
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*13+i/320+pose);
    if (!hud_draw(page,palette,0,9)) return 0;
    reset_menu_stack();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
    hud_save_panel_background(page);
    fwrite(page,1,sizeof page,stdout);
    world.panel_frame=(uint8_t)start;
    if (!hud_panel_animation(page,start)) return 0;
    put_state();
    /* 1B150 reads the pages 100B9/100BC's reminders add to CS:00AA
       through their DS:AA78 phrase records. */
    fwrite(story_history,1,sizeof story_history,stdout);
    fwrite(script_data,1,sizeof script_data,stdout);
    ticks=book_ticks=0;
    book_mode=1;
    int opened=open_book();
    book_mode=0;
    putchar(0);
    if (opened<0) return 0;
    put_state();
    /* 1B18B close_book: the page, palette and DS that 12DB1 leaves,
       every 15 ms pass of the 34h dissolve and the page at each 40 ms
       117E6 rise pose, then the page, palette and DS after. */
    if (close_book()<0) return 0;
    /* 12DB1 leaves the room under the panel at pose E8, the target of
       the dissolve, whose last pass is that page. */
    static uint8_t frames[64][64000];
    static unsigned shades[64][256];
    static uint8_t kinds[64],closed[0x3cbc];
    dos_data_segment(closed,&world,&ui);
    PanelBackdrop under=hud_panel_background();
    unsigned seed=random_masked_state(),count=0,target=0;
    const unsigned *colors;
    const uint8_t *frame;
    for (unsigned elapsed=0;(frame=hud_view_frame(&colors))!=NULL;elapsed+=5) {
        if (count<64 && (elapsed<DISSOLVE_MS ? elapsed%15==0 : (elapsed-DISSOLVE_MS)%40==0)) {
            if (elapsed<DISSOLVE_MS) target=count;
            kinds[count]=elapsed<DISSOLVE_MS ? 2 : 4;
            memcpy(frames[count],frame,64000);
            memcpy(shades[count++],colors,sizeof shades[0]);
        }
        hud_view_advance(5);
    }
    putchar(3);
    fwrite(frames[target],1,64000,stdout);
    put_palette(palette);
    fwrite(closed,1,sizeof closed,stdout);
    put_word(seed);
    fwrite(under.pixels,1,sizeof under.pixels,stdout);
    for (unsigned i=0;i<count;++i) {
        putchar(kinds[i]);
        fwrite(frames[i],1,64000,stdout);
        put_palette(shades[i]);
    }
    putchar(0);
    put_state();
    return !ferror(stdout);
}

static int room_case(unsigned room,unsigned seed,unsigned stage)
{
    for (unsigned i=0;i<256;++i) palette[i]=(i*0x10305u+seed*0x40404u)&0xfcfcfcu;
    size_t size;
    uint8_t *por=archive_load("POR.HSQ",&size);
    static uint8_t scratch[64000];
    int drawn=por && sprite_draw(por,size,0,scratch,palette,0,0);
    free(por);
    if (!drawn) return 0;
    world.type=0x20;
    world.room=(uint8_t)room;
    world.stage=(uint8_t)stage;
    for (unsigned i=0;i<16;++i) {
        Actor *a=&world.actors[i];
        a->site=(uint8_t)((i*seed)%5==0 ? world.site+1 : world.site);
        a->room=(uint8_t)(seed==6 ? 4 : 1+(i*7+seed)%14);
        /* Seed 6 crowds room 4 past 119DF's five dots in both rows. */
        a->flags=(uint8_t)((seed==6 ? i%2 : (i+seed)%3==0) ? a->flags|64 : a->flags&~64);
    }
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*11+i/320+seed);
    if (!hud_draw(page,palette,0,9)) return 0;
    reset_menu_stack();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
    put_state();
    /* 118EE through the 10h effect and 2012. */
    if (open_palace_plan(0)!=DISPATCH_REDRAW) return 0;
    put_state();
    /* 119FC with 12h. */
    if (close_palace_plan()!=DISPATCH_REDRAW) return 0;
    put_state();
    /* 1A3F0 over the room menu. */
    reset_menu_stack();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
    put_state();
    play_options();
    put_state();
    if (close_options()<0) return 0;
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !text_init()) return 1;
    static const char *const files[]={"DNVGA.HSQ","ICONES.HSQ","PALPLAN.HSQ",
                                      "MIXR.HSQ","DNCHAR.BIN","DNCHAR2.BIN",
                                      "COMMAND1.HSQ","POR.HSQ","BOOK.HSQ",
                                      "PERS.HSQ"};
    for (size_t i=0;i<sizeof files/sizeof *files;++i)
        if (!resource(files[i])) return 1;
    static const unsigned cases[][3]={{2,1,0},{5,2,0x15},{9,3,0x1f},{12,4,0x20},{3,7,0x18},{0,5,0x14},{4,6,0x15}};
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i)
        if (!room_case(cases[i][0],cases[i][1],cases[i][2])) return 1;
    putchar(255);
    play_set_waits(&hooks);
    static const unsigned books[][2]={{0,10},{5,4},{12,0}};
    for (size_t i=0;i<sizeof books/sizeof *books;++i)
        if (!book_case(books[i][0],books[i][1])) return 1;
    putchar(255);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

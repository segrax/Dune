/* Emit native command hover states for comparison with the CD routines
   1D397 refresh_command_menu, 1D50F update_command_hover and its pickers
   19285 pick_room_actor_or_aircraft and 192C9 pick_companion_portrait.

   Each case writes the DS state (World, Session and the panel and menu
   tables 1B48..2200), the pointer, the rows that 1D397 drew with the
   hover row of its 1D410 tail, then one record per pointer position:
   the result of 1D50F, DCE7 and the CRC-32 of rows 152..199, with the
   rows themselves at the listed positions. The pointer (0,0) is run as
   1D64E clear_command_hover. */
#include "archive.h"
#include "dos_image.h"
#include "dispatch.h"
#include "game.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { TABLES=0x1b48, TABLES_END=0x2200, MENU_STACK=0x21be,
       ROWS=152*320, ROWS_SIZE=48*320, MAX_POINTS=6000 };

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_long(uint32_t value)
{
    put_word(value&0xffff);
    put_word(value>>16);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    put_word((unsigned)size);
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static uint32_t crc32(const uint8_t *p,size_t n)
{
    uint32_t crc=0xffffffffu;
    while (n--) {
        crc^=*p++;
        for (int k=0;k<8;++k) crc=crc>>1^(0xedb88320u&(0u-(crc&1)));
    }
    return ~crc;
}

static void emit_rows(void)
{
    fwrite(page+ROWS,1,ROWS_SIZE,stdout);
    for (int i=0;i<5;++i) put_word(ui.command_rows[i].flags);
}

typedef struct { int16_t x, y; uint8_t blink, full; } HoverPoint;
static HoverPoint points[MAX_POINTS];
static unsigned count;

static void add(int x,int y,int full)
{
    if (count>=MAX_POINTS || x<0 || y<0 || x>=320 || y>=200) return;
    points[count++]=(HoverPoint){(int16_t)x,(int16_t)y,0,(uint8_t)full};
}

static void add_rect(const PanelBounds *r)
{
    add((r->left+r->right)/2,(r->top+r->bottom)/2,1);
    add(r->left,r->top,1);
    add(r->left+1,r->top+1,1);
    add(r->right-1,r->bottom-1,1);
    add(r->right,r->bottom,1);
    add(r->left+1,r->bottom,1);
}

/* The figure box of 19285 is [x+1,x+32] by [y+1,y+80]. */
static void add_anchor(unsigned i)
{
    int x=session.anchors[i].x, y=session.anchors[i].y;
    add(x,y,1);
    add(x+1,y+1,1);
    add(x+32,y+80,1);
    add(x+33,y+40,1);
    add(x+16,y+81,1);
    add(x+16,y+40,1);
}

static void add_common(void)
{
    add_rect(&ui.caption.bounds);
    add_rect(&ui.portrait.bounds);
    add_rect(&ui.viewport.bounds);
    for (int i=0;i<2;++i) add_rect(&ui.companion_slots[i].bounds);
    for (int i=0;i<5;++i) add_rect(&ui.command_rows[i].bounds);
    for (unsigned i=0;i<23;++i)
        if ((int16_t)session.anchors[i].x>=0) add_anchor(i);
    if (session.aircraft_x) {
        int x=session.aircraft_x, y=session.aircraft_y;
        add(x,y,1); add(x+1,y,1); add(x+78,y+59,1);
        add(x+79,y+10,1); add(x+10,y+60,1); add(x+10,y-1,1);
    }
    add(0,0,1); add(5,100,1); add(319,199,1); add(10,160,1); add(250,175,1);
    for (int y=0;y<200;y+=4)
        for (int x=(y/4)&3;x<320;x+=4) add(x,y,0);
}

static void reset(uint16_t table)
{
    for (unsigned i=0;i<23;++i) session.anchors[i]=(ActorAnchor){0xffff,0xffff};
    session.aircraft_x=session.aircraft_y=0;
    world.companions[0]=world.companions[1]=0xff;
    world.flight=0;
    session.scripted_scene=session.scene_blink=0;
    session.speaker=0;
    session.prospector_slot=0;
    /* 1BE2 and 1BF0 hold the shown caption and portrait; these overlap
       the figures and the viewport so that the order of the tests counts. */
    ui.caption.bounds=(PanelBounds){20,10,140,50};
    ui.portrait.bounds=(PanelBounds){120,30,200,100};
    ui.caption.flags&=(uint16_t)~0x80;
    ui.portrait.flags&=(uint16_t)~0x80;
    ui.viewport.flags&=(uint16_t)~0x80;
    memset(ui.active_menu,0,sizeof ui.active_menu);
    memset(ui.conversation_menu,0,sizeof ui.conversation_menu);
    memset(ui.strategy_menu,0,sizeof ui.strategy_menu);
    memset(ui.scene_dialogue,0,sizeof ui.scene_dialogue);
    ui.conversation_end=ui.strategy_end=ui.scene_dialogue_end=0;
    ui.room_menu_header.page=ui.conversation_header.page=0;
    ui.strategy_header.page=ui.scene_dialogue_header.page=0;
    ui.menu_top=MENU_STACK;
    ui.menu_stack[0].table=table;
    ui.menu_stack[0].close=CLOSE_NONE;
    runtime.pointer_x=runtime.pointer_y=0;
    count=0;
}

static void room(int flight,int portrait)
{
    reset(MENU_ROOM);
    world.flight=(uint8_t)flight;
    if (portrait) ui.portrait.flags|=0x80;
    session.speaker=3;
    session.prospector_slot=2;
    world.companions[0]=3;
    world.companions[1]=5;
    session.anchors[0]=(ActorAnchor){40,30};
    session.anchors[1]=(ActorAnchor){50,35};   /* 121 is not listed */
    session.anchors[3]=(ActorAnchor){100,40};
    session.anchors[5]=(ActorAnchor){0xff80,20}; /* skipped (js) */
    session.anchors[15]=(ActorAnchor){160,20};  /* chief slot 0: 135 */
    session.anchors[16]=(ActorAnchor){200,50};  /* prospector: 17h, 143 */
    session.aircraft_x=250;
    session.aircraft_y=60;
    static const uint16_t texts[]={120,123,135,143};
    for (int i=0;i<4;++i) ui.active_menu[i]=(MenuEntry){texts[i],NEAR_ROW(i)};
    runtime.pointer_x=45;
    runtime.pointer_y=60;
    add_common();
}

static void conversation(int caption,int portrait,uint16_t speaker)
{
    reset(MENU_CONVERSATION);
    if (caption) ui.caption.flags|=0x80;
    if (portrait) ui.portrait.flags|=0x80;
    ui.viewport.flags|=0x80;
    session.speaker=speaker;
    world.companions[0]=3;
    world.companions[1]=5;
    static const uint16_t texts[]={0x20,0x21,0x4022,0x23};
    for (int i=0;i<4;++i) ui.conversation_menu[i]=(MenuEntry){texts[i],NEAR_ROW(i)};
    runtime.pointer_x=(int16_t)((ui.caption.bounds.left+ui.caption.bounds.right)/2);
    runtime.pointer_y=(int16_t)((ui.caption.bounds.top+ui.caption.bounds.bottom)/2);
    add_common();
}

static void strategy(int8_t first)
{
    reset(MENU_STRATEGY);
    static const uint16_t texts[]={0x48,0x8049,0xc04a,0x18,0x115};
    for (int i=0;i<5;++i) ui.strategy_menu[i]=(MenuEntry){texts[i],NEAR_ROW(i)};
    ui.strategy_header.page=first;
    runtime.pointer_x=150;
    runtime.pointer_y=(int16_t)(ui.command_rows[1].bounds.top+2);
    add_common();
}

static void scene(void)
{
    reset(MENU_SCENE_DIALOGUE);
    session.scripted_scene=1;
    ui.scene_dialogue[0]=(MenuEntry){0x29,NEAR_ADVANCE_SCENE};
    ui.scene_dialogue[1]=(MenuEntry){0x2a,NEAR_REPEAT_VOICE};
    add_common();
    for (unsigned i=0;i<count;++i) points[i].blink=(uint8_t)(i/3&1 ? 0xff : 0);
}

static void pattern(void)
{
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*7+i/320);
}

static void run(void)
{
    putchar(1);
    fwrite(&world,1,sizeof world,stdout);
    fwrite(&session,1,sizeof session,stdout);
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds+TABLES,1,TABLES_END-TABLES,stdout);
    put_word((uint16_t)runtime.pointer_x);
    put_word((uint16_t)runtime.pointer_y);
    pattern();
    refresh_command_menu();
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    emit_rows();
    put_word(count);
    for (unsigned i=0;i<count;++i) {
        const HoverPoint *p=&points[i];
        put_word((uint16_t)p->x);
        put_word((uint16_t)p->y);
        putchar(p->blink);
        putchar(p->full);
        session.scene_blink=p->blink;
        /* (0,0) goes through 1D64E clear_command_hover. */
        putchar(p->x||p->y ? update_command_hover_at(p->x,p->y) : clear_command_hover());
        putchar(runtime.hover_row);
        put_long(crc32(page+ROWS,ROWS_SIZE));
        if (p->full) emit_rows();
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_language(0) ||
        !resource("DNVGA.HSQ") || !resource("DNCHAR.BIN") ||
        !resource("DNCHAR2.BIN") || !resource("COMMAND1.HSQ")) return 1;
    room(0,1); run();
    room(0,0); run();
    room(1,1); run();
    conversation(1,1,5); run();
    conversation(1,1,3); run();
    conversation(1,0,5); run();
    conversation(0,1,5); run();
    strategy(0); run();
    strategy(0x10); run();
    scene(); run();
    putchar(0);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

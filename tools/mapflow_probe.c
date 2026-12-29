/* Emit native cases for tools/check_mapflow.py: 180AC
   prepare_prospector_menu, 17EFB unpack_assigned_gear, 17F11
   repack_assigned_gear, 1780A open_troop_contact_menu (with 17847 and
   17C63), 1878C install_strategy_commands and 1B941 set_globe_commands.
   The probe includes play.c for its static routines.

   Each case is tag 1, the operation, DS:0000..3CBB, DCE4..DCE8, the five
   drawn rows, then the operation's inputs outside the image and its
   native result: 1F0E..21DB, DCE4..DCE8, the rows, whether a slide ran,
   47BA, the returned row and 4705..470B. Tag 0 ends the trace. */
#include "../src/play.c"
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x6a90f1u;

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

static const uint16_t tables[]={
    MENU_CONVERSATION,MENU_CHOICE,MENU_BOOK,MENU_GEAR,MENU_SIGHTING,MENU_DANGER,
    MENU_SCENE_DIALOGUE,MENU_SCENE,MENU_FLY_SITE,MENU_RIDE_SITE,MENU_STRATEGY,MENU_CHIEF,
    MENU_DISTANT_CHIEF,MENU_GLOBE,MENU_GLOBE_HOVER,MENU_TRANSMISSION_LIST,MENU_TRANSMISSION,
    MENU_MIRROR,MENU_DEFEAT,MENU_EXIT,MENU_SAVE,MENU_LOAD,MENU_OPTIONS,MENU_MUSIC_ORDER,
    MENU_INSET,MENU_PROSPECTOR_INSET,MENU_SPECIAL_CHIEF,MENU_ORDERS_JOB2,MENU_ORDERS_GROUP0,
    MENU_ORDERS_GROUP1,MENU_ORDERS_JOB5,MENU_ORDERS_GROUP2,MENU_ROOM
};
enum { TABLES=sizeof tables/sizeof tables[0] };

/* Close handlers that are a RET in DOS (10F66, 1D917). */
static void randomize_stack(void)
{
    unsigned depth=1+rnd(7);
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    for (unsigned i=1;i<7;++i) {
        ui.menu_stack[i].table=tables[rnd(TABLES)];
        ui.menu_stack[i].close=rnd(2) ? CLOSE_NONE : NEAR_RETN;
    }
    ui.menu_top=(uint16_t)(0x21be+4*(depth-1));
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    runtime.pointer_x=runtime.pointer_y=0;
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
}

/* The highlight and disabled bits of the rows these routines write. */
static void randomize_flags(MenuEntry *rows,unsigned count)
{
    for (unsigned i=0;i<count;++i) {
        if (!rows[i].text) continue;
        rows[i].text&=0x3fff;
        rows[i].text|=(uint16_t)(rnd(4)<<14);
    }
}

static void emit_menus(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds+0x1f0e,1,0x21dc-0x1f0e,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
}

static uint16_t site_number(unsigned i)
{
    return (uint16_t)(0x100+28u*(i-1));
}

/* Gear keeps bit 0 clear, as 17F11 packs it; 17F27 would subtract an
   eighth item from 4705. The player at a site (mode 80h) or on a parallel within 4880's rows;
   the troop near or far from it. */
static void randomize_world(Troop *t)
{
    world.stage=(uint8_t)rnd(8);
    world.telepathy_range=(uint16_t)(rnd(2) ? rnd(4) : rnd(40));
    world.current_type=(uint8_t)(rnd(3)==0 ? 0xff : rnd(0x40));
    world.last_room=(uint8_t)rnd(6);
    world.location=rnd(12)==0 ? 0 : site_number(1+rnd(70));
    world.mode=(uint8_t)(rnd(2) ? 128 : (uint8_t)(int8_t)((int)rnd(197)-98));
    world.longitude=(uint16_t)rnd(65536);
    if (world.mode==128 && !world.location) world.location=site_number(1+rnd(70));
    int x,y;
    if (!get_world_position(&x,&y)) x=y=0;
    t->task=(uint8_t)(rnd(3)==0 ? rnd(256) : rnd(4)==0 ? 0x22 : rnd(16)|(rnd(3)==0 ? 0x40 : 0));
    t->status=(uint8_t)rnd(256);
    t->progress=(uint8_t)rnd(256);
    t->gear=(uint8_t)(rnd(3) ? 0 : rnd(128)<<1);
    t->location=site_number(1+rnd(70));
    unsigned span=rnd(2) ? 4 : 400;
    t->longitude=(uint16_t)(x+(int)rnd(span*600)-(int)(span*300));
    t->latitude=(int16_t)(y+(int)rnd(span)-(int)(span/2));
    if (rnd(4)==0) world.location=t->location;
    Site *s=(Site *)site_at(t->location);
    if (s) {
        s->flags=(uint8_t)rnd(256);
        if (rnd(2)) s->type=(uint8_t)rnd(0x50);
        for (unsigned j=0;j<7;++j) s->equipment[j]=(uint8_t)(rnd(2) ? 0 : rnd(4));
    }
    Site *here=(Site *)site_at(world.location);
    if (here)
        for (unsigned j=0;j<7;++j) here->equipment[j]=(uint8_t)(rnd(2) ? 0 : rnd(4));
    for (unsigned i=0;i<67;++i)
        if (rnd(4)==0) world.troops[i].gear=(uint8_t)(rnd(128)<<1);
    session.local_orders=(uint8_t)(rnd(2) ? 0 : 1+rnd(255));
    session.route_count=(uint8_t)(rnd(3) ? rnd(5) : rnd(256));
    session.next_line=(uint16_t)rnd(65536);
    runtime.globe_results=(uint8_t)(rnd(2) ? 0 : rnd(2) ? 0xff : 1+rnd(255));
    randomize_flags(ui.strategy_menu,5);
    randomize_flags(ui.chief_menu,5);
    randomize_flags(ui.globe_menu,5);
    randomize_flags(ui.prospector_inset_menu,4);
    randomize_flags(ui.distant_chief_menu,2);
    randomize_flags(ui.special_chief_menu,3);
}

static void one_case(void)
{
    static uint8_t ds[0x3cbc];
    play_menu_transition();
    randomize_stack();
    unsigned id=1+rnd(67);
    Troop *t=&world.troops[id-1];
    randomize_world(t);
    for (unsigned j=0;j<7;++j) session.assigned_gear[j]=(uint8_t)(rnd(8) ? rnd(2) : rnd(256));
    unsigned op=rnd(6);
    /* The callers of 1780A (186A8, 11762) leave 1786A's range test in
       the port's byte; 17C63 computes it in DOS. */
    world.out_of_range=map_troop_in_range(id) ? 0 : 255;
    putchar(1);
    putchar((int)op);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
    put_word(troop_offset(t));
    putchar(session.local_orders);
    putchar(session.route_count);
    put_word(session.next_line);
    putchar(runtime.globe_results);
    fwrite(session.assigned_gear,1,7,stdout);
    unsigned row=0, slide=0;
    switch (op) {
    case 0: row=prepare_prospector_menu(); break;
    case 1: unpack_assigned_gear(t); break;
    case 2: repack_assigned_gear(t); break;
    case 3: open_troop_contact_menu(id); slide=(unsigned)play_menu_transition(); break;
    case 4: install_strategy_commands(); break;
    default: set_globe_commands(); break;
    }
    emit_menus();
    putchar((int)slide);
    put_word(session.next_line);
    putchar((int)row);
    fwrite(session.assigned_gear,1,7,stdout);
    putchar(t->gear);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    putchar(2);
    for (unsigned i=0;i<99;++i) put_word(reciprocal[i]);
    for (unsigned i=0;i<3000;++i) one_case();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

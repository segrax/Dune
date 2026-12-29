/* Emit native cases for tools/check_report.py: 18770
   restore_strategy_menu_after_report, 18763 close_report_or_return_to_game
   with 46F3 clear, 17B36 dismiss_map_panels and 186CC play_contact without
   recruited troops (186B8). The probe includes play.c for its static
   routines.

   Each case is tag 1, the operation, DS:0000..3CBB, DCE4..DCE8, the five
   drawn rows and the session fields (FIELDS) and the reminder state, then after the operation
   DS:0000..3CBB, DCE4..DCE8, the rows, the session fields and the
   result. The session fields are followed by the
   reminder state CS:00AA and DS:AA76 that 1121F (via 11EBE) updates.
   chief_case records follow for 168EB, then route_case
   records for 18256. The trace opens with the condition scripts and ends with tag 0. */
#include "../src/play.c"
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include "init.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x51b7e3u;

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

/* 46D8, 46EB, 46EF, 46F1, 46F3, 46F4, 46F5, 46F7, 46F8, 4718..471D, 4738
   and 47BA, in the order of check_report.py's FIELDS. */
static void emit_session(void)
{
    putchar(session.skip_panel_close);
    putchar(session.display_flags);
    put_word(session.contact_troop);
    put_word(session.moving_troop);
    putchar(session.local_orders);
    putchar(session.report_ready);
    putchar(session.inventory_open);
    putchar(session.popup_kind);
    put_word(session.popup_site);
    for (unsigned i=0;i<3;++i) put_word(session.route[i]);
    putchar(session.route_count);
    put_word(session.next_line);
}

static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
    emit_session();
    fwrite(story_history,1,sizeof story_history,stdout);
    fwrite(script_data,1,sizeof script_data,stdout);
}

static void randomize_flags(MenuEntry *rows,unsigned count)
{
    for (unsigned i=0;i<count;++i) {
        if (!rows[i].text) continue;
        rows[i].text&=0x3fff;
        rows[i].text|=(uint16_t)(rnd(4)<<14);
    }
}

/* A report as 186AE leaves it: the room, the strategy commands and the
   chief menu with its close handler 8751, or no report (1954 clear) with
   the strategy commands on top. The popup, the summary, the focus ring
   and the report panel are closed. */
static void randomize(unsigned op)
{
    static const uint16_t chiefs[]={MENU_CHIEF,MENU_DISTANT_CHIEF,MENU_SPECIAL_CHIEF};
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    static const uint8_t stages[]={0x5f,0x60,0x61,0x62,0x63,0x64,0x10,0x40};
    unsigned id=rnd(4) ? 1+rnd(67) : 0;
    Troop *t=&world.troops[(id ? id : 1+rnd(67))-1];
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    ui.menu_stack[1].table=MENU_STRATEGY;
    ui.menu_stack[1].close=CLOSE_NONE;
    ui.menu_stack[2].table=chiefs[rnd(3)];
    ui.menu_stack[2].close=CLOSE_CHIEF;
    ui.menu_top=(uint16_t)(0x21be+(id ? 8 : 4));
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    runtime.pointer_x=runtime.pointer_y=0;
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
    randomize_flags(ui.strategy_menu,5);
    randomize_flags(ui.chief_menu,5);
    world.stage=stages[rnd(8)];
    world.ticks=(uint16_t)rnd(65536);
    world.out_of_range=(uint8_t)(rnd(2) ? 0 : 255);
    world.troops_recruited=(uint8_t)(op==3 ? 0 : rnd(2));
    world.mode=(uint8_t)(rnd(2) ? 128 : rnd(256));
    world.current_type=(uint8_t)(rnd(3)==0 ? 0xff : rnd(0x40));
    t->flags=(uint8_t)rnd(256);
    t->progress=(uint8_t)rnd(256);
    t->status=(uint8_t)rnd(256);
    t->last_day=(uint8_t)rnd(256);
    ui.caption.flags=(uint16_t)(rnd(2) ? 0 : rnd(65536));
    ui.selected_troop=(uint8_t)id;
    remote=id;
    session.contact_troop=(uint16_t)(id ? troop_offset(t) : 0);
    session.moving_troop=(uint16_t)(rnd(2) ? session.contact_troop : rnd(65536));
    session.skip_panel_close=(uint8_t)rnd(2);
    session.display_flags=(uint8_t)(rnd(2) ? 0x80 : rnd(256)&0x3f);
    session.local_orders=(uint8_t)(op==1 || rnd(2) ? 0 : 1+rnd(255));
    session.report_ready=(uint8_t)rnd(2);
    session.inventory_open=(uint8_t)rnd(2);
    session.route_count=(uint8_t)rnd(4);
    for (unsigned i=0;i<3;++i) session.route[i]=(uint16_t)rnd(65536);
    session.next_line=(uint16_t)rnd(65536);
    speaker=id ? 15 : -1;
}

static void one_case(void)
{
    play_menu_transition();
    unsigned op=rnd(4);
    randomize(op);
    putchar(1);
    putchar((int)op);
    emit_state();
    int result=0;
    switch (op) {
    case 0: restore_strategy_menu_after_report(); break;
    case 1: result=close_report_or_return_to_game(); break;
    case 2: dismiss_map_panels(); break;
    default: result=play_contact(0); break;
    }
    emit_state();
    putchar(result&255);
}

/* 168EB chief: tag 2, DS:0000..3CBB, 46EB, 4758..4769, 476C and the
   troop id chief() returns. */
static void chief_case(void)
{
    static uint8_t ds[0x3cbc];
    session.display_flags=(uint8_t)(rnd(2) ? 0x80|rnd(128) : rnd(128));
    ui.selected_troop=(uint8_t)rnd(68);
    for (unsigned i=0;i<8;++i) {
        unsigned k=rnd(4);
        session.chiefs[i]=(uint16_t)(k==0 ? 0 : k==1 ? rnd(0x8aa) : 0x8aa+27*rnd(67));
    }
    session.captain=(uint16_t)(0x8aa+27*rnd(67));
    session.chief_slot=(uint8_t)rnd(8);
    for (unsigned i=0;i<67;++i) if (!rnd(8)) world.troops[i].id=(uint8_t)rnd(256);
    putchar(2);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    putchar(session.display_flags);
    for (unsigned i=0;i<8;++i) put_word(session.chiefs[i]);
    put_word(session.captain);
    putchar(session.chief_slot);
    putchar((int)chief());
}

/* 18256 add_route_stop: tag 3, the state before (as tag 1), the site,
   the state after and the result, with the prospector inset 2136 and its
   close 824D on top of the map menus. */
static void route_case(void)
{
    play_menu_transition();
    randomize(0);
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[1].table=MENU_STRATEGY;
    ui.menu_stack[2].table=MENU_PROSPECTOR_INSET;
    ui.menu_stack[2].close=CLOSE_INSET;
    ui.menu_top=0x21be+8;
    randomize_flags(ui.prospector_inset_menu,3);
    session.display_flags=(uint8_t)(rnd(8) ? 0xc0 : rnd(256));
    ui.selected_troop=(uint8_t)(rnd(4) ? 3 : 1+rnd(67));
    session.route_count=(uint8_t)rnd(4);
    for (unsigned i=0;i<3;++i) session.route[i]=(uint16_t)(i<session.route_count ? 0xe4+28*(1+rnd(70)) : 0);
    unsigned site=0xe4+28*(1+rnd(70));
    Site *s=site_at(site);
    s->type=(uint8_t)(rnd(2) ? rnd(0x20) : 0x20+rnd(0xe0));
    s->flags=(uint8_t)rnd(256);
    putchar(3);
    emit_state();
    put_word(site);
    int result=add_route_stop(site);
    emit_state();
    putchar(result&255);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    uint16_t size=(uint16_t)conditions.size;
    if (size!=conditions.size) return 1;
    put_word(size);
    fwrite(conditions.bytes,1,size,stdout);
    for (unsigned i=0;i<2000;++i) one_case();
    for (unsigned i=0;i<500;++i) chief_case();
    for (unsigned i=0;i<1000;++i) route_case();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

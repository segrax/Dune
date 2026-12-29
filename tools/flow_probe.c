/* Emit native command menu stack cases for tools/check_flow.py: 1D2BD
   unwind_menus_without_transition, 1D2E2 close_menu, 1D2EA
   run_menu_close_handler, 1D2FD restore_parent_menu, 1D316
   begin_menu_transition, 1D280 animate_pending_menu_transition, 1D323
   show_command_menu, 1D32F show_menu_with_selection, 1D338/1D33A
   set_command_menu, 1D36D select_command_menu_row, 1D397
   refresh_command_menu, 1D41B get_active_menu_table, 1D423/1D429 the More
   pages, 1D454 get_command_row, 1D617/1D61D set_talk_command, 1AC7E
   show_music_order, 1AC6E enable_game_relative_music, 1AEAF
   disable_music, 1B2B3 resume_slot_time and 1B2AA open_slot_menu. Tag 2
   records then give 199B2 exchange_word_blocks (mirror.c exchange_words)
   two random spans before and after.

   The probe includes dispatch.c for its static routines. Each case is
   DS:0000..3CBB with DC36, DCE4..DCE8, the operation and its native
   result: the tables and stack 1F0E..21DB, DCE4..DCE8, the five drawn
   rows, 2943, 3810, 2788 and whether a slide (1D280) ran. */
#include "../src/dispatch.c"
/* mirror.c parameters named palette shadow the dispatch.c global. */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4459)
#endif
#include "../src/mirror.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x51f1e5u;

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
static uint16_t random_close(void)
{
    return rnd(2) ? CLOSE_NONE : NEAR_RETN;
}

static uint16_t random_table(void)
{
    return tables[rnd(TABLES)];
}

/* Random texts with the highlight and disabled bits, an occasional
   early end, and a page that stays inside the table's entries. */
static void randomize_tables(void)
{
    for (unsigned i=0;i<TABLES;++i) {
        MenuTable t;
        if (!menu_table(tables[i],&t)) continue;
        for (unsigned e=0;e<t.count;++e) {
            uint16_t text=(uint16_t)(1+rnd(0x1ff));
            if (rnd(4)==0) text|=MENU_HIGHLIGHT;
            if (rnd(5)==0) text|=MENU_DISABLED;
            if (rnd(12)==0) text=0;
            t.entries[e].text=text;
            t.entries[e].handler=(uint16_t)rnd(65536);
        }
        t.header->page=(int8_t)(0x10*rnd((t.count-1)/4+1));
    }
}

static void randomize_stack(void)
{
    unsigned depth=1+rnd(7);
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    for (unsigned i=1;i<7;++i) {
        ui.menu_stack[i].table=random_table();
        ui.menu_stack[i].close=random_close();
    }
    ui.menu_top=(uint16_t)(MENU_STACK+MENU_STACK_ENTRY*(depth-1));
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    runtime.pointer_x=runtime.pointer_y=0;
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
}

static void emit_menu_state(void)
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
    putchar(ds[0x2943]);
    putchar(ds[0x3810]);
    putchar(ds[0x2788]);
}

/* A row inside the table's entries for 1D454 and 1D36D. */
static uint8_t random_row(uint16_t table,int offset)
{
    MenuTable t;
    if (!menu_table(table,&t)) return 0;
    int first=offset/(int)sizeof(MenuEntry);
    int last=(int)t.count-first;
    if (last>5) last=5;
    return (uint8_t)(last>0 ? rnd((unsigned)last) : 0);
}

static void one_case(void)
{
    static uint8_t ds[0x3cbc];
    randomize_tables();
    randomize_stack();
    motion_pending=0;
    ui.audio_flags=(uint8_t)rnd(256);
    ui.music_mode=(uint8_t)rnd(256);
    ui.time_paused=(uint8_t)(rnd(2) ? rnd(3) : rnd(256));
    unsigned op=rnd(20);
    uint16_t table=random_table(), close=random_close();
    uint8_t row=0xff;
    MenuTable t;
    if (op==19) table=rnd(2) ? MENU_SAVE : MENU_LOAD;
    if (op==0 || op==7) {
        /* Rows within the new table, or FFh (1D338). */
        if (rnd(3) && menu_table(table,&t)) row=random_row(table,t.header->page);
    } else if (op==1) {
        uint16_t top=get_active_menu_table();
        if (rnd(4) && menu_table(top,&t)) row=random_row(top,t.header->page);
    } else if (op==8) {
        uint16_t top=get_active_menu_table();
        row=(uint8_t)(rnd(4)==0 ? runtime.more_row : menu_table(top,&t) ? random_row(top,t.header->page) : 0);
    } else if (op==13) {
        /* 1D423 only from a More row: the table continues past the page. */
        uint16_t top=get_active_menu_table();
        row=(uint8_t)(rnd(2) && menu_table(top,&t) && t.header->page/4+5<(int)t.count);
    }
    putchar(1);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) put_word(menu[i]);
    putchar(op);
    put_word(table); put_word(close); putchar(row);
    uint16_t ax=0, bx=0;
    switch (op) {
    case 0: set_command_menu(table,close,row); break;             /* 1D33A */
    case 1: select_command_menu_row(row); break;                  /* 1D36D */
    case 2: refresh_command_menu(); break;                        /* 1D397 */
    case 3: run_menu_close_handler(); break;                      /* 1D2EA */
    case 4: close_menu(0); break;                                 /* 1D2E2 */
    case 5: unwind_menus_without_transition(); break;             /* 1D2BD */
    case 6: show_command_menu(table,close); break;                /* 1D323 */
    case 7: show_menu_with_selection(table,close,row); break;     /* 1D32F */
    case 8: ax=get_command_row(row,&bx); break;                   /* 1D454 */
    case 9: ax=get_active_menu_table(); break;                    /* 1D41B */
    case 10: show_emphasized_talk_command(); break;               /* 1D617 */
    case 11: show_plain_talk_command(); break;                    /* 1D61D */
    case 12: begin_menu_transition(); animate_pending_menu_transition(); break; /* 1D316, 1D280 */
    case 13: if (row) next_menu_page(); else first_menu_page(); break; /* 1D423, 1D429 */
    case 14: restore_parent_menu(); break;                        /* 1D2FD */
    case 15: show_music_order(); break;                           /* 1AC7E */
    case 16: enable_game_relative_music(); break;                 /* 1AC6E */
    case 17: disable_music(); break;                              /* 1AEAF */
    case 18: resume_slot_time(); break;                           /* 1B2B3 */
    default: open_slot_menu(table); break;                        /* 1B2AA */
    }
    emit_menu_state();
    put_word(ax); put_word(bx);
    putchar(motion_pending);
}

/* 199B2 exchange_word_blocks on two word spans. */
static void exchanges(void)
{
    static uint8_t a[400], b[400];
    for (unsigned i=0;i<300;++i) {
        size_t count=1+rnd(200);
        for (size_t k=0;k<2*count;++k) a[k]=(uint8_t)rnd(256), b[k]=(uint8_t)rnd(256);
        putchar(2);
        putchar((int)count);
        fwrite(a,1,2*count,stdout);
        fwrite(b,1,2*count,stdout);
        exchange_words(a,b,count);
        fwrite(a,1,2*count,stdout);
        fwrite(b,1,2*count,stdout);
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    for (unsigned i=0;i<3000;++i) one_case();
    exchanges();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

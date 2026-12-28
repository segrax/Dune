/* The DOS command menu stack (1D280..1D489) and the near-call dispatch of
   the handler words in the menu tables and input records.

   The stack at 21BE holds {table, close handler} pairs; 21DA points at the
   top. Each table starts with a level byte and a page byte (a signed byte
   offset into the entries), followed by {text, handler} words up to a zero
   text word. A deeper menu has a lower level. */
#include "dispatch.h"
#include "play.h"
#include "pointer.h"
#include "hud.h"
#include "game.h"
#include "map.h"
#include "globe.h"
#include "actors.h"
#include "portrait.h"
#include "visions.h"
#include "flight.h"
#include "travel.h"
#include "combat.h"
#include "transmission.h"
#include "mixer.h"
#include "timegame.h"
#include "init.h"
#include "music.h"
#include "slots.h"
#include "messages.h"
#include "events.h"
#include <stddef.h>

enum { MENU_STACK=0x21be, MENU_STACK_LAST=0x21d6, MENU_STACK_ENTRY=4, MORE_TEXT=0xa0 };

typedef struct { MenuHeader *header; MenuEntry *entries; unsigned count; } MenuTable;

#define TABLE(offset,head,list,n) case offset: \
    out->header=&ui.head; out->entries=list; out->count=n; return 1

/* The tables this family installs. The DOS code addresses them by DS
   offset; the asserts in world.h pin each named field to its offset. */
static int menu_table(uint16_t table,MenuTable *out)
{
    switch (table) {
    TABLE(MENU_ROOM,room_menu_header,ui.active_menu,27);
    TABLE(MENU_CONVERSATION,conversation_header,ui.conversation_menu,4);
    TABLE(MENU_CHOICE,choice_header,ui.choice_menu,4);
    TABLE(MENU_BOOK,book_header,ui.book_menu,5);
    TABLE(MENU_GEAR,plan_header,&ui.plan_menu,1);
    TABLE(MENU_SIGHTING,sighting_header,ui.sighting_menu,2);
    TABLE(MENU_DANGER,danger_header,ui.danger_menu,3);
    TABLE(MENU_SCENE_DIALOGUE,scene_dialogue_header,ui.scene_dialogue,2);
    TABLE(MENU_SCENE,scene_header,&ui.scene_menu,1);
    TABLE(MENU_FLY_SITE,fly_site_header,ui.fly_site_menu,2);
    TABLE(MENU_RIDE_SITE,ride_site_header,ui.ride_site_menu,2);
    TABLE(MENU_STRATEGY,strategy_header,ui.strategy_menu,5);
    TABLE(MENU_CHIEF,chief_header,ui.chief_menu,5);
    TABLE(MENU_DISTANT_CHIEF,distant_chief_header,ui.distant_chief_menu,2);
    TABLE(MENU_GLOBE,globe_header,ui.globe_menu,5);
    TABLE(MENU_GLOBE_HOVER,globe_hover_header,&ui.globe_hover,1);
    TABLE(MENU_TRANSMISSION_LIST,transmission_list_header,ui.transmission_list,11);
    TABLE(MENU_TRANSMISSION,transmission_header,ui.transmission_menu,2);
    TABLE(MENU_MIRROR,mirror_header,ui.mirror_menu,5);
    TABLE(MENU_DEFEAT,defeat_header,ui.defeat_menu,4);
    TABLE(MENU_EXIT,exit_header,ui.exit_menu,2);
    TABLE(MENU_SAVE,save_header,ui.save_menu,3);
    TABLE(MENU_LOAD,load_header,ui.load_menu,5);
    TABLE(MENU_OPTIONS,options_header,ui.options_menu,5);
    TABLE(MENU_MUSIC_ORDER,order_header,ui.music_order_menu,3);
    TABLE(MENU_INSET,inset_header,&ui.inset_menu,1);
    TABLE(MENU_PROSPECTOR_INSET,prospector_inset_header,ui.prospector_inset_menu,4);
    TABLE(MENU_SPECIAL_CHIEF,special_chief_header,ui.special_chief_menu,3);
    TABLE(MENU_ORDERS_JOB2,orders_job2_header,ui.orders_job2_menu,4);
    TABLE(MENU_ORDERS_GROUP0,orders_group0_header,ui.orders_group0_menu,4);
    TABLE(MENU_ORDERS_GROUP1,orders_group1_header,ui.orders_group1_menu,5);
    TABLE(MENU_ORDERS_JOB5,orders_job5_header,ui.orders_job5_menu,2);
    TABLE(MENU_ORDERS_GROUP2,orders_group2_header,ui.orders_group2_menu,5);
    }
    return 0;
}
#undef TABLE

/* Entry I of the table, or NULL past the end word. */
static MenuEntry *menu_entry(const MenuTable *t,int i)
{
    return i>=0 && (unsigned)i<t->count ? &t->entries[i] : NULL;
}

static uint16_t menu_text(const MenuTable *t,int i)
{
    const MenuEntry *e=menu_entry(t,i);
    return e ? e->text : 0;
}

uint8_t get_menu_level(uint16_t table)
{
    MenuTable t;
    return menu_table(table,&t) ? t.header->level : 0xff;
}

static MenuStackEntry *menu_stack_top(void)
{
    unsigned i=(unsigned)(ui.menu_top-MENU_STACK)/MENU_STACK_ENTRY;
    if (ui.menu_top<MENU_STACK || i>=7) {
        ui.menu_top=MENU_STACK;
        i=0;
    }
    return &ui.menu_stack[i];
}

/* 1D41B */
uint16_t get_active_menu_table(void)
{
    return menu_stack_top()->table;
}

uint16_t get_active_menu_close(void)
{
    return menu_stack_top()->close;
}

/* Port query: a close handler anywhere on the stack 21BE. */
int menu_stack_holds_close(uint16_t close)
{
    MenuStackEntry *top=menu_stack_top();
    for (MenuStackEntry *e=ui.menu_stack; e<=top; ++e)
        if (e->close==close) return 1;
    return 0;
}

/* Port query: a table anywhere on the stack 21BE, bottom to top (21BC). */
int menu_stack_holds(uint16_t table)
{
    MenuStackEntry *top=menu_stack_top();
    for (MenuStackEntry *e=ui.menu_stack; e<=top; ++e)
        if (e->table==table) return 1;
    return 0;
}

/* The slide the port plays after the event returns (menu_motion), once
   1D280 has consumed DCE6. */
static int motion_pending;

/* 1D316 begin_menu_transition. The movie test of 35A6 is in win32's
   menu_changed, which owns the presentation. */
void begin_menu_transition(void)
{
    runtime.menu_transition|=1;
}

/* 1D280 animate_pending_menu_transition. DOS slides the side panels here,
   11h steps of 6 ticks; the port hands the slide to menu_motion through
   play_menu_transition once the event returns. */
int animate_pending_menu_transition(void)
{
    if ((int8_t)runtime.menu_transition<=0) return 0;
    runtime.menu_transition=0;
    motion_pending=1;
    return 1;
}

/* Read once by win32's menu_changed. A request that no 1D280 has played
   (15CDA's) is played the same way. */
int play_menu_transition(void)
{
    int pending=motion_pending || (int8_t)runtime.menu_transition>0;
    motion_pending=0;
    if ((int8_t)runtime.menu_transition>0) runtime.menu_transition=0;
    return pending;
}

/* 1D397 refresh_command_menu. Draws the five rows of the top table from
   its page. Row 4 becomes More (A0h) when the table continues or when a
   later page is shown. DCE4 keeps the page with bit 7 set when there is
   more. menu[] mirrors the drawn text words for the port's readers. */
/* 1B338 label_save_slot writes a log's day and time into the text of
   its row (10Fh..112h); the port keeps the labels of 1B30F here. */
static char slot_labels[4][128];
static int slot_labels_read;

static const char *slot_row_label(uint16_t ax)
{
    unsigned id=(ax&0x0fffu)-0x10fu;
    return slot_labels_read && id<4 ? slot_labels[id] : NULL;
}

void refresh_command_menu(void)
{
    MenuTable t;
    runtime.hover_row=0xff;
    if (!menu_table(get_active_menu_table(),&t)) return;
    runtime.menu_page=t.header->page;
    int first=runtime.menu_page/(int)sizeof(MenuEntry);
    unsigned cx=0;
    runtime.menu_rows=0;
    runtime.more_row=0xff;
    for (; cx<5; ++cx) {
        uint16_t ax=menu_text(&t,first+(int)cx);
        if (!ax) break;
        if (cx>=4 && (runtime.menu_page || menu_text(&t,first+(int)cx+1))) {
            runtime.menu_page=(int8_t)(runtime.menu_page|0x80);
            ax=MORE_TEXT;
            runtime.more_row=(uint8_t)cx;
        }
        ++runtime.menu_rows;
        menu[cx]=ax;
        hud_command_label(page,(int)cx,ax,slot_row_label(ax));
    }
    if (cx<5) {
        uint16_t ax=0;
        if (runtime.menu_page) {
            ax=MORE_TEXT;
            runtime.more_row=(uint8_t)cx;
            ++runtime.menu_rows;
        }
        for (; cx<5; ++cx, ax=0) {
            menu[cx]=ax;
            hud_command_label(page,(int)cx,ax,slot_row_label(ax));
        }
    }
    /* 1D410: DX=DC36, BX=DC38, jmp 1D50F. */
    update_command_hover();
}

/* 1D36D select_command_menu_row. Clears the selection of every entry of
   the top table and selects ROW when it is below 5, counted from the
   table start. */
static void select_command_menu_row(uint8_t row)
{
    MenuStackEntry *top=menu_stack_top();
    MenuTable t;
    if (menu_table(top->table,&t)) {
        for (unsigned i=0; i<t.count && t.entries[i].text; ++i)
            t.entries[i].text&=0x7fff;
        if (row<5 && row<t.count) t.entries[row].text|=MENU_HIGHLIGHT;
    }
    refresh_command_menu();
}

/* 1D338 (ROW FFh) and 1D33A set_command_menu. A table of the same level
   replaces the top, a deeper one is pushed (the last slot is reused), and
   a shallower one first closes the deeper menus above it. */
void set_command_menu(uint16_t table,uint16_t close,uint8_t row)
{
    uint8_t level=get_menu_level(table);
    for (;;) {
        MenuStackEntry *top=menu_stack_top();
        uint8_t current=get_menu_level(top->table);
        if (level==current) break;
        if (level<current) {
            if (ui.menu_top!=MENU_STACK_LAST) ui.menu_top+=MENU_STACK_ENTRY;
            break;
        }
        call_near(top->close,0);
        /* Port guard: the bottom entry is FFh in DOS, so it is never closed. */
        if (ui.menu_top==MENU_STACK) break;
        ui.menu_top-=MENU_STACK_ENTRY;
    }
    MenuStackEntry *top=menu_stack_top();
    top->table=table;
    top->close=close;
    select_command_menu_row(row);
}

/* 1D323 show_command_menu, then 1D410's hover. */
void show_command_menu(uint16_t table,uint16_t close)
{
    begin_menu_transition();
    set_command_menu(table,close,0xff);
    animate_pending_menu_transition();
    update_command_hover();                      /* 1D32C jmp 1D410 */
}

/* 1D621, the common tail of 1D617 (AX=90h) and 1D61D (AX=9Fh). DOS
   hides the pointer around the row (1D63B, 1D64A); the window draws it. */
static void set_talk_command(uint16_t ax)
{
    uint16_t bp=get_active_menu_table();
    int changed=ui.conversation_menu[0].text!=ax;
    ui.conversation_menu[0].text=ax;
    if (!changed || bp!=MENU_CONVERSATION) return;
    uint16_t handler;
    uint16_t text=get_command_row(0,&handler);   /* 1D63E */
    menu[0]=text;
    hud_command_label(page,0,text,NULL);         /* 1D643 draw_command_row */
    runtime.hover_row=0xff;                      /* 1D646 DCE7 */
}

void show_emphasized_talk_command(void)
{
    set_talk_command(0x90);
}

void show_plain_talk_command(void)
{
    set_talk_command(0x9f);
}

/* 1D32F show_menu_with_selection. */
void show_menu_with_selection(uint16_t table,uint16_t close,uint8_t row)
{
    begin_menu_transition();
    set_command_menu(table,close,row);
    animate_pending_menu_transition();
}

/* 1D2FD restore_parent_menu. */
void restore_parent_menu(void)
{
    if (ui.menu_top==MENU_STACK) return;
    ui.menu_top-=MENU_STACK_ENTRY;
    select_command_menu_row(0xff);
}

/* 1D95B reset_input_handlers installs the idle record 2572 and falls
   into 1D95E set_input_handlers, which stores the record offset in
   2570, the record game_event_loop dispatches through. */
void set_input_handlers(uint16_t record)
{
    ui.input_handlers=record;
}

void reset_input_handlers(void)
{
    set_input_handlers(INPUT_IDLE);
}

uint16_t play_input_record(void)
{
    return ui.input_handlers;
}

void reset_menu_stack(void)
{
    ui.menu_top=MENU_STACK;
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
}

/* 1D2EA run_menu_close_handler. Level x Fh has no close handler and
   stays on the stack (1D2F6 returns). The handler word is called with
   AL holding its own low byte; the port passes no buttons. */
static int run_menu_close_handler(void)
{
    MenuStackEntry *top=menu_stack_top();
    if ((get_menu_level(top->table)&0x0f)==0x0f) return 0; /* 1D2F6 */
    int status=call_near(top->close,0);                    /* 1D2FB */
    restore_parent_menu();                                 /* 1D2FD */
    return status;
}

/* 1D2E2 close_menu, the handler D2E2 of the Cancel rows. A close handler
   whose work the window finishes (197CF's return to the game view) passes
   its status on. */
int close_menu(uint8_t buttons)
{
    (void)buttons;
    begin_menu_transition();
    int status=run_menu_close_handler();
    animate_pending_menu_transition();
    return status>DISPATCH_REDRAW ? status : 1;
}

/* 1D2DF dismiss_two_menus. */
int dismiss_two_menus(void)
{
    restore_parent_menu();
    return close_menu(0);
}

/* 1D2BD unwind_menus_without_transition. DCE6=80h keeps 1D280 from
   sliding while every menu down to a level FFh or x0h table closes. */
void unwind_menus_without_transition(void)
{
    uint8_t saved=runtime.menu_transition;
    for (;;) {
        runtime.menu_transition=0x80;
        uint8_t level=get_menu_level(get_active_menu_table());
        if (level==0xff || !(level&0x0f)) break;
        run_menu_close_handler();
    }
    runtime.menu_transition=saved;
}

/* 1D423 next_menu_page and 1D429 first_menu_page, reached from the More
   row with SI at the top table's page byte. */
static int next_menu_page(void)
{
    MenuTable t;
    if (menu_table(get_active_menu_table(),&t))
        t.header->page=(int8_t)(t.header->page+0x10);
    refresh_command_menu();
    return 1;
}

static int first_menu_page(void)
{
    MenuTable t;
    if (menu_table(get_active_menu_table(),&t)) t.header->page=0;
    refresh_command_menu();
    return 1;
}

/* 1D454 get_command_row. The More row answers A0h with next_menu_page
   while DCE4 has bit 7, first_menu_page on a later page, else nothing. */
uint16_t get_command_row(uint8_t row,uint16_t *handler)
{
    MenuTable t;
    if (row==runtime.more_row) {
        *handler=runtime.menu_page<0 ? NEAR_NEXT_PAGE : runtime.menu_page>0 ? NEAR_FIRST_PAGE : 0;
        return MORE_TEXT;
    }
    if (!menu_table(get_active_menu_table(),&t)) {
        *handler=0;
        return 0;
    }
    const MenuEntry *e=menu_entry(&t,t.header->page/(int)sizeof(MenuEntry)+row);
    *handler=e ? e->handler : 0;
    return e ? e->text : 0;
}

/* 1D445, entered from D443 (row 0) .. D42F (row 4). Disabled rows (4000h)
   do nothing; AL still holds the buttons for the row's handler. */
static uint16_t row_text;
static uint8_t row_cx;

static int command_row_handler(uint8_t row,uint8_t buttons)
{
    uint16_t handler;
    uint16_t text=get_command_row(row,&handler);
    if (!handler || (text&MENU_DISABLED)) return 0;
    row_text=text; /* AX */
    row_cx=row;    /* CX */
    return call_near(handler,buttons);
}

/* The record at the DS offset that 2570 holds; NULL for one the port
   does not know. */
static const InputHandlers *input_record(uint16_t record)
{
    switch (record) {
    case INPUT_MAP: return &map_input;
    case INPUT_INSET: return &inset_input;
    case INPUT_PLAN: return &plan_input;
    case INPUT_DESTINATION: return &destination_input;
    case INPUT_MIXER: return &mixer_input;
    case INPUT_GLOBE: return &globe_input;
    case INPUT_IDLE: return &idle_input;
    }
    return NULL;
}

/* The int 33h function 3 sample that the window last fed. */
static struct { int16_t x,y; uint8_t buttons; } mouse_driver;
static uint16_t unported_word;
/* DI and CX of game_event_loop, the pointer's move since the last pass. */
static int pointer_dx, pointer_dy;
static int cursor_redraw; /* Port: result of 1DC20 for this input sample. */

void set_pointer_input(int x,int y,uint8_t buttons)
{
    mouse_driver.x=(int16_t)(x<0 ? 0 : x>319 ? 319 : x);
    mouse_driver.y=(int16_t)(y<0 ? 0 : y>199 ? 199 : y);
    mouse_driver.buttons=(uint8_t)(buttons&3);
}

uint16_t dispatch_unported_handler(void)
{
    return unported_word;
}

/* 1DE7B pause_game. 1DE8C holds the game clock (2788) and 1DE93 keeps
   CE7A, both given back at 1DEF1; 1DE89/1DF01 (E270/E283) keep the
   registers. 1DE9A..1DEA9 (1C08E, 38B9) draw on the visible page, where
   1DEAC..1DED3 put the notice: hud.c draw_pause_notice, which the window
   paints while pause_notice is set. 1DF07 restores the panel and shows
   the cursor; Escape (make code 1) leaves the game paused for a further
   key. */
static int pausing;

int pause_active(void)
{
    return pausing;
}

static void restore_pause_panel(void)
{
    runtime.pause_notice=0;                     /* 1DF07..1DF18 */
    show_cursor();                              /* 1DF1B */
}

/* 1DE68: 1DD5A until CEE8 is empty, then 1F08E and 1DE70 empty the BIOS
   buffer, which is the window's. */
static void flush_keys(void)
{
    runtime.scan_code=0;
}

void pause_game(void)
{
    if (!runtime.pause_key) return;             /* 1DE7B CE9A */
    if (!runtime.pause_enabled) return;         /* 1DE82 CE80 */
    const PlayWaits *hooks=play_get_waits();
    uint8_t held=ui.time_paused;
    ui.time_paused=1;                           /* 1DE8C */
    uint32_t ticks=runtime.ticks;               /* 1DE93 */
    pausing=1;
    if (hooks && hooks->pause) hooks->pause(1);
    hide_cursor();                              /* 1DE97 */
    runtime.pause_notice=1;                     /* 1DEAC..1DED3 */
    while (runtime.pause_key) wait_irq();       /* 1DED6 */
    flush_keys();                               /* 1DEDD */
    uint8_t al;
    do {
        while (!(al=runtime.scan_code)) wait_irq(); /* 1DEE0 1DD5A */
        runtime.scan_code=0;
        flush_keys();                           /* 1DEE6 */
        restore_pause_panel();                  /* 1DEE9 */
    } while (al==1);                            /* 1DEED */
    runtime.ticks=ticks;                        /* 1DEF9 */
    ui.time_paused=held;                        /* 1DEFE */
    pausing=0;
    if (hooks && hooks->pause) hooks->pause(0);
}

/* DS:271C, the table 1E644 puts in DC48: the buttons and the motion of
   the scan codes 47h..53h. 1DF86 drops the buttons. */
static const struct { uint8_t buttons; int16_t dx,dy; } keypad_table[13]={
    {0,-1,-1},{0,0,-1},{0,1,-1},{0,0,0},{0,-1,0},{0,0,0},{0,1,0},{0,0,0},
    {0,-1,1},{0,0,1},{0,1,1},{1,0,0},{2,0,0}};

static void move_pointer(int dx,int dy);

/* 1DF1E poll_pointer_input. Without NOM (2942h bit 6) int 33h function
   3 gives DC36/DC38 and the buttons of DC34; the joystick (1DF53 1DD10)
   is the window's. 1DF56 adds up the motion of the keypad keys held,
   then 1DF79 holds the left button for Space (CEBA), Enter (CE9D) or
   keypad Enter (CEE6): DC57 keeps the keys of the last poll, so a key
   that lets go also releases the button it held. Without a key 1DF9D
   ends the Ctrl motion; with one Ctrl moves the pointer by itself
   (1DFB7) and otherwise 1DFC1 aims at the nearest control. */
static void poll_pointer_input(void)
{
    pause_game();                               /* 1DF1E 1DE7B */
    uint8_t al=0;
    if (!(launch_options.system&64)) {          /* 1DF23 */
        runtime.pointer_x=mouse_driver.x;       /* 1DF2A */
        runtime.pointer_y=mouse_driver.y;
        al=(uint8_t)(mouse_driver.buttons&3);
    }
    runtime.buttons=(uint16_t)((runtime.buttons&0xff00)|al); /* 1DF49 */
    int dx=0, dy=0;                             /* 1DF56 */
    for (unsigned i=0;i<13;++i) {
        uint8_t key=(uint8_t)(runtime.keypad[i]|runtime.keypad_high[i]); /* 1DF66 1DF67 */
        if (!key) continue;
        dx+=keypad_table[i].dx;
        dy+=keypad_table[i].dy;
    }
    uint8_t keys=(uint8_t)((runtime.space_key|runtime.enter_key|runtime.keypad_enter)&1); /* 1DF79 */
    uint8_t old=runtime.fire_keys;
    runtime.fire_keys=keys;
    al=(uint8_t)((runtime.buttons&~old)|keys);
    runtime.buttons=(uint16_t)((runtime.buttons&0xff00)|al);
    if (!dx && !dy) {                           /* 1DF97 */
        runtime.motion.horizontal=runtime.motion.vertical=0; /* 1DF9D */
        runtime.motion.carry_x=runtime.motion.carry_y=0;
        return;
    }
    if (runtime.ctrl_key==0xff) {               /* 1DFB7 */
        move_pointer(dx,dy);                    /* 1DFBE 1E1D1 */
        return;
    }
    aim_pointer((dx>0)-(dx<0),(dy>0)-(dy<0));   /* 1DFC1: the signs of DL, BL */
}

/* 1DB4C read_button_changes. AL the buttons of DC34, AH the sample of the
   last call; DC35 keeps this one. The result has the buttons in bits 0
   and 1 and their changes in bits 2 and 3. */
static uint8_t read_button_changes(void)
{
    uint8_t al=(uint8_t)(runtime.buttons&3);
    uint8_t ah=(uint8_t)(runtime.buttons>>8);
    runtime.buttons=(uint16_t)(al<<8|al);
    ah=(uint8_t)((ah^al)<<2);
    return (uint8_t)(al|ah);
}

/* 1DBB2 hide_cursor. DC46 counts down from 0 and stays down; 1DBC4's
   call 38C5 (the driver's erase) is the window's, which leaves the
   cursor out of the frame while DC46 is negative. */
void hide_cursor(void)
{
    uint8_t al=(uint8_t)runtime.cursor_visible;
    if (!((al-1u)&0x80)) return;                /* 1DBBA: inc back */
    runtime.cursor_visible=(int8_t)(al-1u);
}

/* 1DBEC show_cursor: DC46 counts up to 0, where 1DC0F (38C1) draws the
   cursor at DC36/DC38 again; past 0 it stays at 0 (1DC1B). */
void show_cursor(void)
{
    uint8_t al=(uint8_t)(runtime.cursor_visible+1u);
    if (al && !(al&0x80)) return;               /* 1DC1B: dec back */
    runtime.cursor_visible=(int8_t)al;
}

/* 1DC20 update_cursor. Port: 38C5/38C1 erase and draw on a
   presentation copy. Return whether the window needs to repaint. */
static int update_cursor(void)
{
    int16_t x=runtime.pointer_x, y=runtime.pointer_y;       /* 1DC27 */
    unsigned shape=choose_cursor_shape(x,y);              /* 1DC2F */
    uint16_t old=runtime.cursor_offset;
    runtime.cursor_offset=(uint16_t)(CURSOR_SHAPES_BASE+shape*sizeof(CursorShape));
    int8_t visible=runtime.cursor_visible;
    runtime.cursor_visible=0;                            /* 1DC3A */
    if (visible>=0 && x==runtime.cursor_x && y==runtime.cursor_y &&
        runtime.cursor_offset==old) return 0;            /* 1DC40..1DC50 */
    runtime.cursor_x=x;                                  /* 1DC56 */
    runtime.cursor_y=y;
    return 1;
}

/* 1DFC1..1E067. DL and BL choose the distance of the search, none for
   no motion (1DFE0); 1DFF2 clears CEE8 and the search starts at
   DC36/DC38. 1E068 tests the active menu for 201A and 1E0A2..1E11C
   the 46EB of the session. A target (1E03D) clears CEBA and arms the
   glide of 1D962: DC4C/DC4E, DC4B=64h and DC4A the tick. The joystick
   aims here as well. */
void aim_pointer(int dx,int dy)
{
    int x,y;
    if (!dx && !dy) return;                     /* 1DFE0 */
    runtime.scan_code=0;                        /* 1DFF2 */
    runtime.glide.x=runtime.pointer_x;          /* 1DFF5 */
    runtime.glide.y=runtime.pointer_y;
    if (!pointer_target(runtime.glide.x,runtime.glide.y,dx,dy,
                        get_active_menu_table()==MENU_OPTIONS,session.display_flags,1,&x,&y))
        return;                                 /* 1E041 */
    runtime.space_key=0;                        /* 1E043 */
    cursor_aim(&runtime.glide,x,y,runtime.ticks); /* 1E04D..1E061 */
}

/* 1E1D1. pointer.c pointer_move steps DC51/DC53 with DC50..DC56, then
   1E240 jumps to 1DAAF, which moves DC36/DC38 inside DC3A..DC41 and
   sets the driver's pointer there. */
static void move_pointer(int dx,int dy)
{
    int x=runtime.pointer_x, y=runtime.pointer_y;
    pointer_move(&runtime.motion,dx,dy,runtime.ticks,&x,&y);
    runtime.pointer_x=(int16_t)x;               /* 1DAC6 */
    runtime.pointer_y=(int16_t)y;
    runtime.glide.x=x;
    runtime.glide.y=y;
    set_pointer_input(x,y,mouse_driver.buttons); /* 1DAE3 */
}

/* 1D962 glide_pointer, the pass's sample while DC4B counts a key's
   glide: a step every 6 ticks moves DC36/DC38 towards DC4C/DC4E, 1DAAF
   sets the driver's pointer there and 1D9CA clears DC34. It ends in
   1DB4C (1D9CF). */
static uint8_t glide_pointer(void)
{
    if (cursor_step(&runtime.glide,runtime.ticks)) {
        runtime.pointer_x=(int16_t)runtime.glide.x;
        runtime.pointer_y=(int16_t)runtime.glide.y;
        set_pointer_input(runtime.pointer_x,runtime.pointer_y,0); /* 1D9C7 1DAAF */
        runtime.buttons&=0xff00;                /* 1D9CA */
    }
    return read_button_changes();               /* 1D9CF */
}

/* 1D854..1D87B. DC4B takes 1D85B glide_pointer, else 1D860
   poll_pointer_input and 1D863 read_button_changes; then 1D866
   update_cursor and DI/CX, the move from DC62/DC64. */
uint8_t sample_event_input(int *di,int *cx)
{
    uint8_t al;
    if (runtime.glide.remaining) al=glide_pointer(); /* 1D854 */
    else {
        poll_pointer_input();                   /* 1D860 */
        al=read_button_changes();               /* 1D863 */
    }
    cursor_redraw=update_cursor();              /* 1D866 */
    *di=runtime.pointer_x-runtime.last_pointer_x; /* 1D869 */
    *cx=runtime.pointer_y-runtime.last_pointer_y;
    runtime.last_pointer_x=runtime.pointer_x;
    runtime.last_pointer_y=runtime.pointer_y;
    return al;
}

/* 11B0D. 11B12 defers a phase already due while 2788 holds.
   Port: display=0 omits presentation for the headless probes.
   12B2A may start a voice. 11B23 does not repeat the 1ABCC test. */
int poll_game_clock(int display)
{
    if (test_voice_active() || ui.time_paused || world.stage >= 200)
        return 0;
    int status = 0;
    if (!session.defeat && !session.scripted_scene && !world.flight &&
        (!display || get_active_menu_table() == MENU_ROOM) && !(world.current_view & 128)) {
        /* 11B20 12B2A; headless, only its stage 14h branch 12BA1. */
        if (display) status = play_notification();
        else if (world.stage == 20) emperor_poll();
    }
    int refresh = run_pending_time_update(display); /* 11B23 reads live 46EB */
    return status ? status : refresh;
}

/* 1D886: no button change. 1D50F update_command_hover, then [si]; the
   motion test at 1D889 jumps to the call either way. */
static int dispatch_pointer_move(const InputHandlers *si,uint8_t buttons)
{
    int hover=update_command_hover();           /* 1D886 */
    int status=call_near(si->move,buttons);     /* 1D88F */
    return status ? status : hover ? DISPATCH_REDRAW : 0;
}

/* 1D92B..1D941: a fire lets go of Enter and Space (1D92B), DC5E takes
   the tick and the item's handler [di+0C] runs with AL=DC35 (1D935). */
static void release_fire_keys(void)
{
    runtime.enter_key=0;                        /* 1D92B */
    runtime.space_key=0;
}

static int fire_panel_item(uint16_t item,uint8_t buttons)
{
    runtime.repeat_time=(uint16_t)runtime.ticks; /* 1D935 */
    const PanelControl *control=hud_panel_item(item);
    return control ? call_near(control->handler,buttons) : 0; /* 1D93E */
}

/* 1D8DA check_held_panel_repeat: the held 4000h item DC5C fires again
   after 32h ticks while the pointer stays on it (1D6B7). */
static int check_held_panel_repeat(int16_t dx,int16_t bx,uint8_t buttons)
{
    uint16_t bp=runtime.repeat_item;
    if ((uint16_t)((uint16_t)runtime.ticks-runtime.repeat_time)<0x32) return 0; /* 1D8E4 */
    uint16_t item=hit_test_panel(dx,bx);        /* 1D8E6 */
    if (!item || item!=bp) return 0;            /* 1D8E9, 1D8EB */
    hide_cursor();                              /* 1D8EF */
    release_fire_keys();                        /* 1D8F2 */
    return fire_panel_item(item,buttons);
}

/* 1D8C0: a button held. DC5C takes 1D8DA, else a move drags through
   [si+0A] (the right button's word after it). */
static int dispatch_button_held(const InputHandlers *si,int right,int16_t dx,int16_t bx,
                                int di,int cx,uint8_t buttons)
{
    if (runtime.repeat_item) return check_held_panel_repeat(dx,bx,buttons); /* 1D8C6 */
    if (!(di|cx)) return 0;                     /* 1D8CC */
    hide_cursor();                              /* 1D8CE */
    return call_near(si->drag[right],buttons);  /* 1D8D4 */
}

/* 1D918: DC60 takes the item, 1D65A draws it pressed, and an item with
   4000h (byte 9 bit 40h) becomes DC5C, keeping the fire keys. */
static int press_panel_item(int16_t dx,int16_t bx,uint8_t buttons)
{
    int pressed=hud_press_control(page,dx,bx,(uint16_t)runtime.ticks); /* 1D918..1D929 */
    if (!(pressed&HUD_REPEAT)) release_fire_keys(); /* 1D92B */
    int status=fire_panel_item(runtime.pressed_item,buttons); /* 1D935 */
    return status ? status : (pressed&HUD_PRESSED) ? DISPATCH_REDRAW : 0;
}

/* 1D8FE: a press. The left button (SI still [2570]) tests the panel
   (1D6B7) and otherwise 19215 the room or portraits before [si+2]. */
static int dispatch_button_press(const InputHandlers *si,int right,int16_t dx,int16_t bx,
                                 uint8_t buttons)
{
    int status=0;
    if (!right) {                               /* 1D8FE */
        if (hit_test_panel(dx,bx)) return press_panel_item(dx,bx,buttons); /* 1D904 */
        status=dispatch_room_or_companion_click(dx,bx); /* 1D90A */
    }
    int press=call_near(si->press[right],buttons); /* 1D911 */
    return status ? status : press;
}

/* 1D944: a release. A held DC5C item fires (1D92B), else [si+6]. */
static int dispatch_button_release(const InputHandlers *si,int right,uint8_t buttons)
{
    uint16_t item=runtime.repeat_item;          /* 1D944 */
    runtime.repeat_item=0;
    if (item) {                                 /* 1D950 */
        release_fire_keys();
        return fire_panel_item(item,buttons);
    }
    return call_near(si->release[right],buttons); /* 1D955 */
}

/* 1D87D..1D8FC: dispatch the sample AL through the record at 2570. A
   change sets DC5A (1D893); a scripted scene (4774) takes only a left
   press, for 11707 advance_story_scene. Without the left bit the right
   button uses the next word (1D8B5) and AL its bits; AL&5 then is 1
   held, 4 released, 5 pressed. */
static int dispatch_event_input(uint8_t al,int di,int cx)
{
    int16_t dx=runtime.pointer_x, bx=runtime.pointer_y;
    const InputHandlers *si=input_record(ui.input_handlers); /* 1D87D */
    if (!si) return 0;
    uint8_t buttons=(uint8_t)(runtime.buttons>>8); /* DC35 */
    al&=0x0f;                                   /* 1D881 */
    if (!al) return dispatch_pointer_move(si,buttons); /* 1D884 */
    runtime.message_time=(uint16_t)runtime.ticks; /* 1D893 */
    if (session.scripted_scene) {               /* 1D89B */
        if ((al&5)!=5) return 0;                /* 1D8A6 */
        hide_cursor();                          /* 1D8A8 */
        return call_near(NEAR_ADVANCE_SCENE,buttons); /* 1D8AB */
    }
    int right=0;
    if (!(al&5)) {                              /* 1D8B1 */
        right=1;                                /* 1D8B5 */
        al>>=1;
    }
    al=(uint8_t)((al&5)-1);                     /* 1D8BA */
    if (!al) return dispatch_button_held(si,right,dx,bx,di,cx,buttons); /* 1D8BE */
    hide_cursor();                              /* 1D8F4 */
    if (al==3) return dispatch_button_release(si,right,buttons); /* 1D8FA */
    return dispatch_button_press(si,right,dx,bx,buttons);
}

/* 1D815 game_event_loop. DC68 takes CE7A and DC4B clears once, before
   the 1D820 back edge. */
void begin_game_event_loop(void)
{
    runtime.callbacks.last_tick=(uint16_t)runtime.ticks; /* 1D815 */
    runtime.glide.remaining=0;                  /* 1D81B */
}

/* 1D820, one pass of game_event_loop. The window drives the passes.
   Port: a status hands presentation to the window: a new scene,
   landing or warning returns before the pass reads a press, and a
   handler's status ends the pass as its jmp 1D820 does. */
int game_event_loop(void)
{
    unported_word=0;
    /* 1D820: Ctrl (CE9E) with V, scan code 2Fh, the last key taken. */
    if (runtime.scan_code==0x2f && runtime.ctrl_key==0xff)
        visions_append_movies();                /* 1D82E append_book_movie_keys */
    int clock=0;
    if (!session.defeat) {                      /* 1D831 46D9 */
        /* 1D838 blink_companion_portraits. Port: the globe's own page
           hides the left panel. */
        if (hud_blink_companions(page,(uint16_t)runtime.ticks,globe_open()))
            clock=DISPATCH_REDRAW;
        int polled=poll_game_clock(1);          /* 1D83B */
        if (polled) clock=polled;
    }
    dispatch_timed_callbacks();                 /* 1D83E */
    int defeat=session.defeat ? event_defeat() : 0; /* 1D841, 1D848 present_defeat */
    world.combat_cycle=random_word();           /* 1D84B: [0] */
    if (defeat) return defeat;
    int flight=update_flight_view();            /* 1D851 before DC34 is sampled */
    if (flight) return flight;
    if (flying() && !session.flight_updates) return DISPATCH_REDRAW; /* 12E02 */
    if (clock && clock!=DISPATCH_REDRAW) return clock;
    int di,cx;
    uint8_t al=sample_event_input(&di,&cx);     /* 1D854 */
    pointer_dx=di;
    pointer_dy=cx;
    int status=dispatch_event_input(al,di,cx);  /* 1D87D */
    if (status) return status;
    return cursor_redraw ? DISPATCH_REDRAW : clock;
}

/* 13F15 move_up, 13F1A, 13F1F and 13F24 load BP 1..4 (the bits of the
   room record's exits, north east south west) for 13F27
   move_in_direction. Its 1A7A5 stop_dialogue_voice and 13F2B
   release_sound_loop are the driver's (present_play); 13F32.. is
   play_move, which returns at once for a missing exit. */
static int move_in_direction(unsigned bp)
{
    unwind_menus_without_transition();           /* 13F28 */
    return play_move((int)bp-1);
}

static int open_conversation(int actor);

/* 19472 next_dialogue_line. 1949F finish_portrait_gesture lowers the
   speaker's gesture first: the window plays it (DISPATCH_LOWER_PANEL) and
   then the next line, which play_speak finds as 194A2 scan_dialogue_lines
   does. */
static int next_dialogue_line(void)
{
    if (portrait_finish_action(0,page,palette))
        return DISPATCH_LOWER_PANEL;
    return play_speak(speaker);
}

/* 19468, the caption item's handler (18FB2) and the tail of 1945B: no
   line while the choice 1FFE waits. */
static int press_caption(void)
{
    if (get_active_menu_table()==MENU_CHOICE) return 0;      /* 19471 */
    return next_dialogue_line();                              /* 19472 */
}

/* 1945B handle_talk_command on the speaker's own portrait. [479E] is
   nonzero once a line of the conversation is shown. */
static int handle_talk_command(void)
{
    if (!session.phrase_shown) return open_conversation(speaker); /* 19462 */
    return press_caption();
}

/* 12993 and 12997 supply AL=6 or 0 to the common 12999 tail.
   transmission_disconnect also serves the last section of a line. */
static int close_transmission(int event)
{
    return transmission_disconnect(event);
}

/* 1A576 mixer_click, the left press of 1AD6. Outside the panel 2886 it
   is close_menu; mixer_click holds the tests of 28BF (1A553
   play_voice_test), 28C7 (1A5B0, which redraws at 1A3F9 only for a new
   language or a speech mode) and the faders (1A594, no redraw). */
static int mixer_press(uint8_t buttons)
{
    int result=mixer_click(runtime.pointer_x,runtime.pointer_y);
    if (result==MIXER_OUTSIDE) return close_menu(buttons);     /* 1A57E */
    if (result==MIXER_PREVIEW) return DISPATCH_VOICE_TEST;     /* 1A58A */
    if (result!=MIXER_REDRAW) return 0;
    draw_options();                                            /* 1A5DB */
    return DISPATCH_REDRAW;
}

/* 1A5AA, the left release of 1AD6: no control. */
static int mixer_release(void)
{
    ui.mixer_control=0;
    return 0;
}

/* 1A5DF mixer_drag, the left drag of 1AD6 with DI, CX. */
static int drag_mixer_control(void)
{
    if (!mixer_drag(runtime.pointer_x,runtime.pointer_y,pointer_dx,pointer_dy)) return 0;
    return DISPATCH_MIXER;                                 /* 1A616, 1A634 */
}

/* 1AEAF disable_music, row 10Eh of 201A: 2943 bit 10h, close_menu, and
   the driver's stop [3975], which the window does. */
static int disable_music(void)
{
    ui.audio_flags|=0x10;
    close_menu(0);
    return DISPATCH_MUSIC+MUSIC_OFF;
}

/* 1AC6E enable_game_relative_music, row 10Bh: 2943 bit 10h and 3810
   clear, close_menu, then 1AD5E select_scene_music (the window's). */
static int enable_game_relative_music(void)
{
    ui.audio_flags&=0xef;
    ui.music_mode=0;
    close_menu(0);
    return DISPATCH_MUSIC+MUSIC_RELATIVE;
}

/* 1AC7E, row 10Ah: 206A with the close word D917, the row of 3810 bit 1
   selected. */
static int show_music_order(void)
{
    show_menu_with_selection(MENU_MUSIC_ORDER,NEAR_RETN,(uint8_t)((ui.music_mode&2)>>1));
    return DISPATCH_REDRAW;
}

/* 1AC90 (3810 |= 3) and 1AC97 (3810 bit 0 set, bit 1 clear) share
   1ACA1: the playlist 3804 copied to 37FA, the driver stopped, 206A and
   201A closed (1D2FD restore_parent_menu, close_menu), 2943 bit 10h
   clear and 1ACBC restart_music_playlist, which the window runs. */
static int start_cd_order(void)
{
    restore_parent_menu();
    close_menu(0);
    ui.audio_flags&=0xef;
    return DISPATCH_MUSIC+ui.music_mode;
}

static int set_music_order(int shuffle)
{
    if (shuffle) ui.music_mode|=3;                   /* 1AC90 */
    else ui.music_mode=(uint8_t)((ui.music_mode|1)&0xfd); /* 1AC97 */
    return start_cd_order();
}

/* 10EB9 leave_palace_mirror, the row 9Dh of 20C2 and its close word:
   47C3=0, reset_game_pause, 47A6=FFh, then show_initial_location(4) and
   12DB1 enter_location, which the window runs with the transition. */
static int leave_palace_mirror(void)
{
    session.mirror_portraits=0;                                 /* 10EBB */
    reset_game_pause();                                        /* 10EBE */
    session.skip_reactions=0xff;                               /* 10EC1 */
    return DISPATCH_ENTER_LOCATION;
}

/* 10E3E: show_command_menu(20B6,0F66), Quit (1003A) and Cancel (1D2E2). */
static int show_exit_menu(void)
{
    show_command_menu(MENU_EXIT,CLOSE_NONE);
    return DISPATCH_REDRAW;
}

/* 1B30F read_save_header from SI up to Cancel (A3h): a missing log sets
   carry, SBB gives FFFFh, and CX=8000h inverts it. Save rows (8000h)
   are highlighted for the logs that exist, load rows (4000h) disabled
   for the missing ones; 1B347 clears both bits first. */
static void read_save_header(uint16_t cx,MenuEntry *si)
{
    for (unsigned id=1; si->text!=0xa3; ++si, ++id) {    /* 1B353 */
        int present=id<=4 && slot_label(id,slot_labels[id-1],sizeof slot_labels[0]);
        uint16_t ax=present ? 0 : 0xffff;                 /* 1B33C */
        if ((cx>>8)==0x80) ax=(uint16_t)~ax;              /* 1B33E */
        si->text=(uint16_t)((si->text&0x3fff)|(ax&cx));  /* 1B345 */
    }
    slot_labels_read=1;
}

/* 1B2AA: pause_game_time, then show_command_menu(BP,B2B3). */
static void open_slot_menu(uint16_t bp)
{
    pause_game_time();
    show_command_menu(bp,CLOSE_SLOTS);
}

/* 1B28C show_save_menu. Port: without the saves folder the window's
   file dialog stands in (DISPATCH_SAVE_MENU). */
static int show_save_menu(void)
{
    if (!slots_available()) return DISPATCH_SAVE_MENU;
    open_slot_menu(MENU_SAVE);                          /* 1B28F */
    read_save_header(0x8000,ui.save_menu);        /* 1B292 */
    refresh_command_menu();                             /* 1B29B */
    return DISPATCH_REDRAW;
}

/* 1B29E show_load_menu. */
static int show_load_menu(void)
{
    if (!slots_available()) return DISPATCH_LOAD_MENU;
    read_save_header(0x4000,ui.load_menu);        /* 1B2A1 */
    open_slot_menu(MENU_LOAD);                          /* 1B2A7 */
    return DISPATCH_REDRAW;
}

/* 1B2B3, the slots' close: resume the clock without going below 0. */
static int resume_slot_time(void)
{
    if ((int8_t)--ui.time_paused<0) pause_game_time(); /* 1B2B7 */
    return 0;
}

static struct { unsigned remaining; int saved; } slot_notice;

/* 1B35A save_slot, row CX: D816=0002, 1B365 dates the row's label from
   the clock and 1B369 draws it, 1B36D write_save_slot, 1B371 draws 113h
   (or 114h on carry) on row 4, then 1B37C waits 12Ch ticks or input
   (finish_slot_notice); 1B383 close_menu unless the write failed. */
static int save_slot(void)
{
    unsigned row=row_cx;
    hide_cursor();                                      /* 1B362 */
    insert_slot_date_and_time(slot_labels[row],world.ticks); /* 1B365 */
    hud_command_label(page,(int)row,row_text,slot_labels[row]); /* 1B369 */
    int saved=slot_save(row+1u);                        /* 1B36D */
    hud_command_label(page,4,saved ? 0x113 : 0x114,NULL);       /* 1B379 */
    slot_notice.saved=saved;
    slot_notice.remaining=0x12c;                        /* 1B37C */
    return DISPATCH_REDRAW;
}

int slot_notice_pending(void)
{
    return slot_notice.remaining!=0;
}

int finish_slot_notice(unsigned ticks)
{
    if (!slot_notice.remaining) return 0;
    if (ticks<slot_notice.remaining) {
        slot_notice.remaining-=ticks;
        return 0;
    }
    slot_notice.remaining=0;
    return slot_notice.saved ? close_menu(0) : DISPATCH_REDRAW; /* 1B383 */
}

/* Port: drain the native 1B915/1B8F3 slides before the next
   blocking operation. The main loop resumes 1B9AE on return. */
static int finish_globe_slide(void)
{
    while (globe_panel_frame()) {
        wait_irq();
        if (globe_tick(page,palette,1)<=0) return 0;
    }
    return 1;
}

/* 1B3B0 load_save_slot, row CX. With 46D9 set 10E49 restores the log
   beneath the obituary (event_restore_slot). 1B3BA..1B424 read and
   unpack the log, 1B3FD reset_game_pause and 1B41B enter the location
   (the window's change_scene). */
int load_save_slot(uint8_t row)
{
    unsigned slot=(uint8_t)(row+1u);                   /* 1B3BA, FFh restarts */
    if (session.defeat) return event_restore_slot(slot); /* 1B3B7 */
    if (!slot_load(slot)) return DISPATCH_SLOT_FAILED;
    time_reset();                                       /* 1B3FD reset_game_pause */
    if ((world.current_view&128) && globe_open()) {    /* 1B403 */
        if (runtime.globe_results) {
            if (select_globe_results(0)<0 || !finish_globe_slide()) return -1; /* 1B40F */
        }
        if (select_globe_results(1)<0 || !finish_globe_slide()) return -1; /* 1B412 */
        if (centre_globe()<0) return -1;              /* 1B418 */
        return DISPATCH_REDRAW;
    }
    unwind_menus_without_transition();                  /* 1B41B */
    hud_refresh_clock(page,palette);
    music_fade_out();
    return DISPATCH_ENTER_LOCATION;
}

/* 10E47: CL=FFh, then (with 46D9 set) film 0Dh, 46D9=0 and 47C4=0,
   then load_save_slot; the window's restart. */
static int restart_game(void)
{
    return DISPATCH_RESTART;
}

/* 1941D, the handler of the viewport item 1BFE. In the mirror 19430 runs
   20C2's close handler (none at level FFh) and leaves. The flight view (11C9 without 11CA) toggles the map at 19444.
   Without a phrase 12DB1 enter_location redraws the room before 19215
   takes the press. */
static int view_press(uint8_t buttons)
{
    if (session.interruption) return close_transmission(6);  /* 19424 */
    if (get_active_menu_table()==MENU_MIRROR) {                /* 19430 */
        int status=run_menu_close_handler();
        if (status>DISPATCH_REDRAW) return status;
        return leave_palace_mirror();
    }
    if ((world.flight&3) && !world.flight_panel_lock)          /* 19436 */
        return play_toggle_flight_map() ? DISPATCH_REDRAW : 0;  /* 19444 */
    if (!session.phrase_shown) {                              /* 19447 */
        int16_t dx=runtime.pointer_x, bx=runtime.pointer_y;
        if (!play_room()) return -1;                          /* 19450 */
        return dispatch_room_or_companion_click(dx,bx);       /* 19455 */
    }
    return close_menu(buttons);                               /* 19458 */
}

/* 1241A / 12432 / 12453. The sale, reply and offer counter
   precede closing the choice table. 124A0 jumps to 19472. */
static int commit_dialogue_reply(int answer,uint8_t buttons)
{
    if (!record_dialogue_reply(answer)) return 0;
    close_menu(buttons);
    /* Port: let the window complete 1949F before 194A2. */
    return DISPATCH_ANSWER+answer;
}

/* 193AA open_conversation with AL the actor, reached through the actor
   handlers 192F2..1937E. 1932E and 19373 first export the place and the
   troop (play_speak's). 19381 picks the chief of slot AL (8: the
   prospector's, 476B-1) for actor 0Fh. */
static int open_conversation(int actor)
{
    return actor<0 ? 0 : play_speak(actor);
}

/* 197CF close_conversation, the close handler of 1F7E. 1A7A5 stops
   the voice; 197D9 records the contact; in flight 197F2 erases the
   phrase and 19809 continues the flight (14ABE); on the ground 1980C
   (play_close_room_conversation) redraws the room. The window releases
   the audio device and publishes the pages. 12999 runs it first. */
int close_conversation(void)
{
    /* 197D2. 1368B show_flight_companion stored the companion of a flight
       remark in 47C4; the port keeps it out of speaker, which play_react
       reads on arrival. */
    portrait_stop_voice();                               /* 197CF */
    if (session.speaker==0xffff && !play_flight_remark()) return 0;
    if (speaker>=0) actor_close_dialogue((unsigned)speaker); /* 197D9 */
    if (world.flight) {                                  /* 197EB */
        erase_previous_phrase(page);                     /* 197F2 */
        return play_resume();                            /* 19809 */
    }
    if (speaker<0) return 0;
    int status=play_close_room_conversation();           /* 1980C */
    return status>0 ? DISPATCH_CLOSE_CONVERSATION : status;
}

static int open_chief_conversation(unsigned slot)
{
    return open_conversation(actor_from_command(135+slot)); /* 19381 */
}

/* The handler word [FD8+10h*CX+4] of a room figure, 1923D. */
static int call_actor_handler(unsigned cx)
{
    return call_near(world.actors[cx].callback,0);
}

int dispatch_room_or_companion_click(int dx,int bx)
{
    unsigned cx;
    uint16_t bp=get_active_menu_table();        /* 19215 */
    if (bp==MENU_ROOM) {
        if (world.flight) return 0;              /* 1921E 11C9 */
        if (!pick_room_actor_or_aircraft(dx,bx,&cx)) {
            /* 19263 */
            if (world.last_room!=1 || (uint16_t)bx>=0x98 ||
                world.current_type==0x21 || world.battle) return 0;
            return call_near(NEAR_MOVE_UP,0);    /* 1927E */
        }
        if (cx==0x2f) return call_near(NEAR_BOARD_ORNITHOPTER,0); /* 19282 */
        if (cx<0x0f) return call_actor_handler(cx);               /* 1923D */
        return open_chief_conversation(cx-0x0f);                   /* 19240 */
    }
    if (bp!=MENU_CONVERSATION) return 0;         /* 19248 */
    if (!pick_companion_portrait(dx,bx,&cx)) return 0;
    if (cx==session.speaker) return call_near(NEAR_TALK,0); /* 19253 47C4 */
    unwind_menus_without_transition();           /* 1925D */
    /* 19260 returns to 19234 with CX intact. The actor's own
       presentation supplies the new background. */
    if (cx<0x0f) return call_actor_handler(cx);  /* 19234 */
    return open_chief_conversation(cx-0x0f);
}

/* 11AE7, the move handler of the idle record 2572. Only the conversation
   menu 1F7E polls the portrait zoom clock: once per CE7A tick (4770),
   after 4772 ticks from 476E it restarts the timer (11B06) and zooms
   (11B09 play_portrait_zoom). The waits service IRQ and presentation,
   but do not dispatch another idle handler during the strip. */
static int idle_portrait_poll(void)
{
    if (get_active_menu_table()!=MENU_CONVERSATION) return 0; /* 11AEE */
    int speaking=music_speech_active();
    uint16_t ax=(uint16_t)runtime.ticks;                      /* 11AF0 */
    if (ax!=session.idle_poll) {                              /* 11AF3 */
        session.idle_poll=ax;                                 /* 11AF9 */
        if ((uint16_t)(ax-session.idle_start)>=session.idle_period) { /* 11B00 */
            reset_portrait_idle_timer();                      /* 11B06 */
            if (play_portrait_zoom(speaking)) {              /* 11B09 */
                while (portrait_zoom_step(0,page) && portrait_zoom_view())
                    wait_ticks(1);
                return DISPATCH_REDRAW;
            }
        }
    }
    return 0;
}

/* 1AED6, the handler of the hud item 1B10: no book while 11C9 is set,
   else 1AEDE open_book. */
static int open_book_item(void)
{
    if (world.flight) return 0;
    return open_book();
}

static int redraw_status(int status)
{
    return status>0 ? DISPATCH_REDRAW : status;
}

/* 14AD0 (AH FCh) and 14AD7 (AH 4), the side items of 1D72
   (flight.c turn_flight_item, 14ADC and 15119 turn_ornithopter). */
static int turn_flight(int8_t ah,uint8_t buttons)
{
    return turn_flight_item(ah,buttons) ? DISPATCH_REDRAW : 0;
}

/* Near call through a handler word: CS offset -> C routine. DOS handlers
   return nothing; the result here is the port's presentation status (0
   nothing to show, 1 redraw, <0 a present_play code), and
   DISPATCH_UNPORTED for a word the port still handles elsewhere. */
/* Parenthesised: a probe may wrap the calls with a call_near macro. */
int (call_near)(uint16_t handler,uint8_t buttons)
{
    switch (handler) {
    case NEAR_NULLSUB: case NEAR_RETN: return 0;
    case NEAR_CLOSE_MENU: return close_menu(buttons);
    case NEAR_NEXT_PAGE: return next_menu_page();
    case NEAR_FIRST_PAGE: return first_menu_page();
    case NEAR_ROW0: return command_row_handler(0,buttons);
    case NEAR_ROW1: return command_row_handler(1,buttons);
    case NEAR_ROW2: return command_row_handler(2,buttons);
    case NEAR_ROW3: return command_row_handler(3,buttons);
    case NEAR_ROW4: return command_row_handler(4,buttons);
    case NEAR_FLY_TO_SITE: return fly_to_site_popup();
    case NEAR_RIDE_TO_SITE: return ride_to_site_popup();
    /* 15F91 close_site_popup, the close handler of 20DA and 20E6. */
    case CLOSE_SITE: return close_site_popup(page);
    /* 18751, the close handler of 210A, 2122 and 214A. */
    case CLOSE_CHIEF: close_chief_report_menu(); return 1;
    /* 1824D, the close handler of 212E and 2136. */
    case CLOSE_INSET: return close_dispatch_inset();
    /* 17D68, the close handler of 2012 as the inventory menu. */
    case CLOSE_GEAR: return close_inventory_menu();
    /* The records 1A9E and 1AAC. */
    case NEAR_MAP_HOVER: return check_map_instructions_and_inset(page,palette,runtime.pointer_x,runtime.pointer_y) ? DISPATCH_REDRAW : 0;
    case NEAR_LEFT_CLICK_MAP: return left_click_map(buttons);
    case NEAR_TROOP_SUMMARY: return right_click_troop_summary(buttons);
    case NEAR_FINISH_OVERVIEW_DRAG: return finish_overview_drag(buttons);
    case NEAR_MOVE_OVERVIEW: return move_overview_outline(buttons);
    case NEAR_PICK_DISPATCH_SITE: return pick_dispatch_site(buttons);
    /* The map panel 1CCA and the globe item. */
    /* A scrolled or recentred map only repaints; any voice goes on. */
    case NEAR_RECENTER_MAP: return redraw_status(recenter_active_map(buttons));
    case NEAR_SCROLL_NORTH: return redraw_status(scroll_map_north(buttons));
    case NEAR_SCROLL_EAST: return redraw_status(scroll_map_east(buttons));
    case NEAR_SCROLL_SOUTH: return redraw_status(scroll_map_south(buttons));
    case NEAR_SCROLL_WEST: return redraw_status(scroll_map_west(buttons));
    case NEAR_OPEN_GLOBE: return open_globe_screen(buttons);
    /* 20F2. */
    case NEAR_CONTACT_NEXT_TROOP: return play_contact(0);
    case NEAR_SPICE_OVERVIEW: return play_overlay(0);
    case NEAR_TAKE_ORNITHOPTER: return take_ornithopter();
    case NEAR_ENTER_GAME_VIEW: return return_to_game_view(buttons);
    case NEAR_FIND_PROSPECTOR: return find_prospector_troop(buttons);
    /* 210A, 2122 and 214A. */
    case NEAR_TROOP_REPORT: return play_troop_command(77);
    case NEAR_OCCUPATION_MENU: return play_troop_command(79);
    case NEAR_INVENTORY: return play_troop_command(78);
    case NEAR_TROOP_MOVE_MENU: return play_troop_command(80);
    case NEAR_CLOSE_REPORT: return close_report_or_return_to_game();
    case NEAR_END_DISTANT_REPORT: return play_end_report();
    case NEAR_NEXT_REPORT: return play_next_report();
    /* 2136. */
    case NEAR_ROUTE_CONTINUE: return play_route(91);
    case NEAR_ROUTE_CLEAR: return play_route(92);
    case NEAR_SEND_TROOP: return play_send_troop();
    /* 215A..21A6. */
    case NEAR_SPICE: return play_troop_command(117);
    case NEAR_MILITARY: return play_troop_command(118);
    case NEAR_ECOLOGY: return play_troop_command(119);
    case NEAR_SEARCH_GROUP0: case NEAR_SEARCH_GROUP1: case NEAR_SEARCH_GROUP2:
        return play_troop_command(93);
    case NEAR_ESPIONAGE: return play_troop_command(95);
    case NEAR_JOB6: return play_troop_command(96);
    case NEAR_JOB9: return play_troop_command(97);
    /* 1F0E and the companion slots 1C14 and 1C22. */
    case NEAR_ROOM_OR_COMPANION_CLICK:
        return dispatch_room_or_companion_click(runtime.pointer_x,runtime.pointer_y);
    case NEAR_BOARD_ORNITHOPTER: return play_destination();
    case NEAR_WAIT_UNTIL_EVENING: return wait_until_evening();
    case NEAR_WAIT_UNTIL_MORNING: return wait_until_morning();
    case NEAR_CALL_SANDWORM: return play_worm();                                     /* 142D1 */
    case NEAR_RESOLVE_PLAYER_BATTLE: /* 17317 */
        if (!world.battle) return 0;
        combat_begin_battle();
        return DISPATCH_ATTACK;
    case NEAR_WAIT_UP_TO_ONE_DAY: return play_fight();                                 /* 10FC5 */
    case NEAR_MOVE_UP: return move_in_direction(1);
    case NEAR_MOVE_RIGHT: return move_in_direction(2);
    case NEAR_MOVE_DOWN: return move_in_direction(3);
    case NEAR_MOVE_LEFT: return move_in_direction(4);
    case NEAR_TALK: return handle_talk_command();
    case NEAR_TALK_ACTOR12: return open_conversation(12);
    case NEAR_TALK_ACTOR13: return open_conversation(13);
    case NEAR_TALK_ACTOR14: return open_conversation(14);
    case NEAR_TALK_CHIEF: return open_conversation(actor_from_command(row_text&MENU_TEXT)); /* 1937E */
    /* The idle record 2572 and the room hud. */
    case NEAR_IDLE_PORTRAIT: return idle_portrait_poll();
    case NEAR_OPEN_BOOK: return open_book_item();
    case NEAR_OPEN_PLAN: return open_palace_plan(buttons);
    /* 119FC, the close handler of 2012 as the palace plan. */
    case CLOSE_PLAN: return close_palace_plan();
    /* The conversation table 1F7E and its close handler. */
    case NEAR_NEXT_DIALOGUE_LINE: return next_dialogue_line();
    case NEAR_OPEN_LOCAL_CHIEF_ORDERS: return play_troop_command(147);
    case NEAR_OVERPOWER_PRISONER: return play_troop_command(156);
    case NEAR_RECRUIT_TROOP: return play_troop_command(row_text&MENU_TEXT); /* 195C1 */
    case NEAR_ASK_ACTOR_TO_FOLLOW: case NEAR_ASK_ACTOR_TO_STAY: return play_follow();
    case NEAR_REPEAT_VOICE: return DISPATCH_REPEAT_VOICE;
    case NEAR_ADVANCE_SCENE: return DISPATCH_ADVANCE_SCENE;
    case NEAR_CAPTION: return press_caption();
    case NEAR_VIEW_PRESS: return view_press(buttons);
    /* The choice table 1FFE. */
    case NEAR_ACCEPT: return commit_dialogue_reply(1,buttons);
    case NEAR_REFUSE: return commit_dialogue_reply(0,buttons);
    case NEAR_ARGUE: return commit_dialogue_reply(2,buttons);

    case NEAR_BOOK_TOPIC0: return select_book_topic(0);
    case NEAR_BOOK_TOPIC1: return select_book_topic(1);
    case NEAR_BOOK_TOPIC2: return select_book_topic(2);
    case NEAR_BOOK_TOPIC3: return select_book_topic(3);
    case NEAR_NEXT_BOOK_PAGE: return next_book_page();
    case NEAR_PREVIOUS_BOOK_PAGE: return previous_book_page();
    case NEAR_CLOSE_BOOK: return close_book();          /* play.c 1B18B */
    case NEAR_PLAY_BOOK_CLIP: return play_book_clip();
    case NEAR_CHANGE_DESTINATION: return play_change_destination();
    case NEAR_SKIP_FLIGHT: return play_skip_flight();
    case NEAR_BACK_TO_START: return redraw_status(play_back_to_start());   /* 150A5 */
    case NEAR_NEAREST_PLACE: return redraw_status(play_towards_nearest()); /* 150C4 */
    case NEAR_TURN_LEFT: return turn_flight(-4,buttons);
    case NEAR_TURN_RIGHT: return turn_flight(4,buttons);
    case NEAR_RESUME_FLIGHT_VIEW: return play_resume_flight_view();
    case CLOSE_FLIGHT_VIEW: return play_resume();          /* 14ABE */
    case CLOSE_CONVERSATION: return close_conversation();
    case NEAR_GLOBE_HOVER: return update_globe_commands();
    case NEAR_GLOBE_PRESS: return play_globe_map(runtime.pointer_x,runtime.pointer_y);
    case NEAR_OPEN_MAP_FROM_GLOBE: return open_map_from_globe();
    case NEAR_OPEN_GLOBE_RESULTS: return select_globe_results(1);
    case NEAR_CLOSE_GLOBE_RESULTS: return select_globe_results(0);
    case NEAR_TILT_GLOBE_UP: return turn_globe(0,buttons);
    case NEAR_TURN_GLOBE_RIGHT: return turn_globe(1,buttons);
    case NEAR_TILT_GLOBE_DOWN: return turn_globe(2,buttons);
    case NEAR_TURN_GLOBE_LEFT: return turn_globe(3,buttons);
    case NEAR_CENTRE_GLOBE: return centre_globe();
    case NEAR_DESTINATION_HOVER: return play_destination_hover(runtime.pointer_x,runtime.pointer_y);
    case NEAR_PICK_DESTINATION: return play_choose_destination(runtime.pointer_x,runtime.pointer_y);
    case CLOSE_DESTINATION: return DISPATCH_CLOSE_DESTINATION;
    case NEAR_READ_NEW_TRANSMISSIONS: return play_messages(0); /* 1283A */
    case NEAR_READ_OLD_TRANSMISSIONS: return play_messages(1); /* 1283E */
    case NEAR_READ_TRANSMISSION: return play_read(row_cx);
    case NEAR_CANCEL_TRANSMISSIONS: return transmission_cancel(); /* 129D4 */
    case NEAR_DISCONNECT: return close_transmission(6);
    case CLOSE_TRANSMISSION: return close_transmission(0);
    case NEAR_OPEN_MIRROR: return play_mirror();
    case NEAR_LEAVE_MIRROR: return leave_palace_mirror();
    case NEAR_RESTART_GAME: return restart_game();
    case NEAR_LOAD_MENU: return show_load_menu();
    case NEAR_SAVE_MENU: return show_save_menu();
    case NEAR_SAVE_SLOT: return save_slot();
    case NEAR_LOAD_SLOT: return load_save_slot((uint8_t)row_cx);
    case CLOSE_SLOTS: return resume_slot_time();
    case NEAR_EXIT_MENU: return show_exit_menu();
    case NEAR_QUIT: return DISPATCH_QUIT;            /* 1003A */
    case NEAR_OPEN_MIXER: play_options(); return DISPATCH_OPEN_MIXER; /* 1A3F0 */
    case CLOSE_MIXER: return close_options();      /* 1A541 */
    case NEAR_MIXER_PRESS: return mixer_press(buttons);
    case NEAR_MIXER_RELEASE: return mixer_release();
    case NEAR_MIXER_DRAG: return drag_mixer_control();
    case NEAR_MUSIC_OFF: return disable_music();
    case NEAR_MUSIC_RELATIVE: return enable_game_relative_music();
    case NEAR_MUSIC_ORDER: return show_music_order();
    case NEAR_MUSIC_SHUFFLE: return set_music_order(1);
    case NEAR_MUSIC_SEQUENTIAL: return set_music_order(0);
    case NEAR_DISMISS_TWO_MENUS: return dismiss_two_menus();
    }
    if (handler>=NEAR_TALK_ACTOR0 && handler<=NEAR_TALK_ACTOR11 && !((handler-NEAR_TALK_ACTOR0)%5))
        return open_conversation((handler-NEAR_TALK_ACTOR0)/5); /* 192F2..19329 */
    unported_word=handler;
    return DISPATCH_UNPORTED;
}

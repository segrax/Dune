/* Emit native conversation flow cases for tools/check_talkflow.py:
   19215 dispatch_room_or_companion_click, 1241A/12432/12453
   commit_dialogue_reply, and 1283A/1283E play_messages and 128A1
   show_message_sender run by transmission_tick.

   The probe includes play.c and dispatch.c for their statics. In
   dispatch.c the conversation, move, boarding, gesture and flight
   resume leaves are renamed to recorders, which keep the first leaf
   reached with its argument and the menu state at that moment.

   A case is tag 1, the operation, its input (DS:0000..3CBB, Session at
   46D6, DCE4..DCE8, the drawn rows, the pointer, the 1E3B7 seed D824) and its result: the
   leaf, its argument and chief slot, the menu state at the leaf (or at
   the end), then DS and Session. Tag 2 is a transmission case (4:
   1283A/1283E, 5: 128A1) with the same input, the page and DAC and the
   read flag or sender; its result is DS, Session, page, DAC, the seed
   whether play_message_line was reached and the signal and connect
   frames drawn. Tag 3 (6: 197CF close_conversation) has the tag 1 input;
   its result is the drawing leaves reached in order (137B5 location,
   1C412 backdrop, 11834 panel snapshot, 1C43E attack view), the flight
   resume flag, then DS and Session. The trace starts with DNVGA.HSQ,
   COMM.HSQ, DNCHAR.BIN, DNCHAR2.BIN and COMMAND1.HSQ; tag 0 ends it. */
#include "location.h"
#include "hud.h"
#include "battle.h"
#include "harvester.h"
#include "room.h"
#include "timegame.h"
#include "portrait.h"

/* In a close case the drawing leaves only record their address. */
static int closing;
static uint32_t drawn[16];
static unsigned drawn_count;
static void draw_leaf(uint32_t address)
{
    if (drawn_count<16) drawn[drawn_count++]=address;
}
static int rec_location_draw(uint8_t *screen,unsigned *colors,int id,int room,int actor)
{
    if (!closing) return location_draw(screen,colors,id,room,actor);
    draw_leaf(0x137b5);
    return 1;
}
static int rec_battle_draw(uint8_t *screen,unsigned *colors)
{
    if (!closing) return battle_draw(screen,colors);
    draw_leaf(0x137b5);
    return 1;
}
static int rec_hud_draw(unsigned char *screen,unsigned *colors,unsigned allowed,int location)
{
    return closing ? 1 : hud_draw(screen,colors,allowed,location);
}
static void rec_harvester_close(void) { if (!closing) harvester_close(); }
static void rec_room_clear_hits(void) { if (!closing) room_clear_hits(); }
static const uint8_t *rec_save_backdrop(const uint8_t *screen)
{
    if (!closing) return portrait_save_backdrop(screen);
    draw_leaf(0x1c412);
    return screen;
}
static void rec_panel_background(const uint8_t *screen)
{
    if (!closing) hud_save_panel_background(screen);
    else draw_leaf(0x11834);
}
static int rec_battle_backdrop(uint8_t *screen)
{
    if (!closing) return battle_backdrop(screen);
    draw_leaf(0x1c43e);
    return 1;
}
/* 137B5 is a recorded leaf in DOS, so its sky start (13809 1388D) stays
   out of the close as well. */
static void rec_time_sky_handler(SkyHandler render)
{
    if (!closing || !render) time_sky_handler(render);
}
static int rec_room_sky(unsigned *target,int bank,int desert)
{
    return closing ? 1 : room_sky(target,bank,desert);
}
#define location_draw rec_location_draw
#define battle_draw rec_battle_draw
#define time_sky_handler rec_time_sky_handler
#define room_sky rec_room_sky
#define hud_draw rec_hud_draw
#define harvester_close rec_harvester_close
#define room_clear_hits rec_room_clear_hits
#define portrait_save_backdrop rec_save_backdrop
#define hud_save_panel_background rec_panel_background
#define battle_backdrop rec_battle_backdrop
#include "../src/play.c"
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include "sprite.h"
#include "console.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { LEAF_NONE, LEAF_SPEAK, LEAF_MOVE, LEAF_BOARD, LEAF_NEXT, LEAF_RESUME };
static int leaf, leaf_arg, leaf_slot=-1;
static uint8_t leaf_menus[0x21dc-0x1f0e+5+10];

static void menu_state(uint8_t *out)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    memcpy(out,ds+0x1f0e,0x21dc-0x1f0e);
    out+=0x21dc-0x1f0e;
    *out++=(uint8_t)runtime.menu_page;
    *out++=runtime.more_row;
    *out++=runtime.menu_transition;
    *out++=runtime.hover_row;
    *out++=runtime.menu_rows;
    for (unsigned i=0;i<5;++i) {
        *out++=(uint8_t)menu[i];
        *out++=(uint8_t)(menu[i]>>8);
    }
}

static int record(int kind,int arg)
{
    if (!leaf) {
        leaf=kind;
        leaf_arg=arg;
        menu_state(leaf_menus);
    }
    return 0;
}

static int rec_speak(int actor) { return record(LEAF_SPEAK,actor); }
static int rec_move(int direction) { return record(LEAF_MOVE,direction+1); }
static int rec_board(void) { return record(LEAF_BOARD,0); }
static int rec_finish(unsigned elapsed,uint8_t *p,unsigned *colors)
{
    (void)elapsed; (void)p; (void)colors;
    return record(LEAF_NEXT,0);
}
static int rec_resume(void) { return record(LEAF_RESUME,0); }
static int rec_actor_from_command(unsigned command)
{
    if (!leaf) leaf_slot=(int)command-135;
    return actor_from_command(command);
}

#define play_speak rec_speak
#define play_move rec_move
#define play_destination rec_board
#define portrait_finish_action rec_finish
#define play_resume rec_resume
#define actor_from_command rec_actor_from_command
#include "../src/dispatch.c"
#undef play_speak
#undef play_move
#undef play_destination
#undef portrait_finish_action
#undef play_resume
#undef actor_from_command

#undef location_draw
#undef battle_draw
#undef hud_draw
#undef harvester_close
#undef room_clear_hits
#undef portrait_save_backdrop
#undef hud_save_panel_background
#undef battle_backdrop

static int message_line_reached;
static unsigned signal_frames, connect_frames;
static int rec_message_line(void) { message_line_reached=1; return 1; }
static int rec_signal(uint8_t *to, unsigned *colors, unsigned at)
{
    ++signal_frames;
    return console_signal(to,colors,at);
}
static int rec_connect(uint8_t *to, unsigned *colors, unsigned at)
{
    ++connect_frames;
    return console_connect(to,colors,at);
}
#define play_message_line rec_message_line
#define console_signal rec_signal
#define console_connect rec_connect
#include "../src/transmission.c"
#undef console_connect
#undef console_signal
#undef play_message_line

static uint32_t seed=0x2f3a9b1u;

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
    MENU_STRATEGY,MENU_CHIEF,MENU_GLOBE,MENU_TRANSMISSION_LIST,MENU_MIRROR,MENU_EXIT,
    MENU_OPTIONS,MENU_ROOM
};
enum { TABLES=sizeof tables/sizeof tables[0] };

/* Close handlers that are a RET in DOS (10F66, 1D917). The base is the
   room table; the top is TOP when nonzero. */
static void randomize_stack(uint16_t top,uint16_t below)
{
    unsigned depth=1+rnd(6);
    if (top && depth<2) depth=2;
    if (below && depth<3) depth=3;
    ui.menu_stack[0].table=MENU_ROOM;
    ui.menu_stack[0].close=CLOSE_NONE;
    for (unsigned i=1;i<7;++i) {
        ui.menu_stack[i].table=tables[rnd(TABLES)];
        ui.menu_stack[i].close=rnd(2) ? CLOSE_NONE : NEAR_RETN;
    }
    if (top) ui.menu_stack[depth-1].table=top;
    if (below) ui.menu_stack[depth-2].table=below;
    if (top==MENU_ROOM && rnd(2)) depth=1;
    ui.menu_top=(uint16_t)(0x21be+4*(depth-1));
    static const uint8_t transitions[]={0,1,0x80,0x81,0x7f};
    runtime.menu_transition=transitions[rnd(5)];
    runtime.menu_page=(int8_t)(rnd(3)==0 ? 0 : rnd(2) ? 0x10 : 0x90);
    runtime.more_row=(uint8_t)(rnd(2) ? 0xff : rnd(5));
    runtime.hover_row=(uint8_t)rnd(256);
    runtime.menu_rows=(uint8_t)rnd(6);
    for (unsigned i=0;i<5;++i) menu[i]=(uint16_t)rnd(65536);
}

static void emit_input(unsigned op)
{
    static uint8_t ds[0x3cbc];
    putchar(op==6 ? 3 : op>=4 ? 2 : 1);
    putchar((int)op);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    uint8_t m[sizeof leaf_menus];
    menu_state(m);
    fwrite(m+0x21dc-0x1f0e,1,15,stdout);
    put_word((uint16_t)runtime.pointer_x);
    put_word((uint16_t)runtime.pointer_y);
    put_word(random_masked_state());
}

static void emit_result(void)
{
    static uint8_t ds[0x3cbc];
    putchar(leaf);
    put_word((unsigned)leaf_arg);
    putchar(leaf_slot&255);
    if (!leaf) menu_state(leaf_menus);
    fwrite(leaf_menus,1,sizeof leaf_menus,stdout);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
}

/* The figures' handlers 192F2..19329, 1932E, 1936F and 19373. */
static uint16_t talk_handler(unsigned actor)
{
    if (actor<12) return (uint16_t)(NEAR_TALK_ACTOR0+5*actor);
    return actor==12 ? NEAR_TALK_ACTOR12 : actor==13 ? NEAR_TALK_ACTOR13 : NEAR_TALK_ACTOR14;
}

/* 19215: anchors at 47F8 near the pointer, the aircraft at 472D, the
   companions at 1152 and their rectangles 1C0C and 1C1A. */
static void click_case(void)
{
    static const uint16_t tops[]={MENU_ROOM,MENU_ROOM,MENU_CONVERSATION,MENU_CONVERSATION,MENU_CHOICE};
    uint16_t top=tops[rnd(5)];
    randomize_stack(top==MENU_ROOM ? 0 : top,0);
    if (top==MENU_ROOM) ui.menu_stack[(ui.menu_top-0x21be)/4].table=MENU_ROOM;
    int x=(int)rnd(320), y=(int)(rnd(2) ? rnd(0x98) : rnd(200));
    if (rnd(3)==0) {
        const PanelBounds *b=&ui.companion_slots[rnd(2)].bounds;
        x=b->left+(int)rnd((unsigned)(b->right-b->left+2));
        y=b->top+(int)rnd((unsigned)(b->bottom-b->top+2));
    }
    unsigned crowd=rnd(4);
    runtime.pointer_x=(int16_t)x;
    runtime.pointer_y=(int16_t)y;
    session.chief_count=(uint8_t)rnd(9);
    for (unsigned i=0;i<23;++i) {
        ActorAnchor *a=&session.anchors[i];
        int near=crowd && rnd(3)==0;
        a->x=(uint16_t)(near ? x-1-(int)rnd(34) : rnd(400));
        a->y=(uint16_t)(near ? y-1-(int)rnd(82) : rnd(200));
        if (!crowd || rnd(3)==0 || (i>=15 && i-15>=session.chief_count)) a->x=0xffff;
    }
    for (unsigned i=0;i<15;++i) world.actors[i].callback=talk_handler(rnd(2) ? i : rnd(15));
    session.aircraft_x=(uint16_t)(rnd(2) ? 0 : x-1-(int)rnd(80));
    session.aircraft_y=(uint16_t)(y-(int)rnd(62));
    world.companions[0]=(uint8_t)(rnd(4)==0 ? 0xff : rnd(16));
    world.companions[1]=(uint8_t)(rnd(4)==0 ? 0xff : rnd(16));
    session.speaker=(uint16_t)(rnd(2) ? world.companions[rnd(2)] : rnd(16));
    speaker=session.speaker<16 ? (int)session.speaker : -1;
    session.phrase_shown=(uint16_t)(rnd(2) ? 0 : 1+rnd(3));
    world.flight=(uint8_t)(rnd(6)==0 ? 1+rnd(3) : 0);
    world.last_room=(uint8_t)(rnd(2) ? 1 : rnd(6));
    world.current_type=(uint8_t)(rnd(4)==0 ? 0x21 : rnd(0x40));
    world.battle=(uint8_t)(rnd(5)==0 ? 1+rnd(3) : 0);
    if (rnd(4)==0) session.speaker=world.companions[rnd(2)], speaker=session.speaker<16 ? (int)session.speaker : -1;
    if (rnd(5)==0) {
        /* 19263: an empty spot of the first room. */
        world.flight=0;
        world.last_room=1;
        world.battle=0;
        if (world.current_type==0x21) world.current_type=0;
    }
    emit_input(0);
    leaf=0; leaf_arg=0; leaf_slot=-1;
    dispatch_room_or_companion_click(x,y);
    emit_result();
}

/* 1241A, 12432 and 12453 under the choice table 1FFE, over 1F7E. The
   smuggler (13) trades with the merchant of a village of its region. */
static void reply_case(void)
{
    randomize_stack(MENU_CHOICE,MENU_CONVERSATION);
    /* 1FFE is only pushed over the conversation of the room view. */
    for (unsigned i=1;i+2<=(unsigned)(ui.menu_top-0x21be)/4;++i) ui.menu_stack[i].table=MENU_ROOM;
    ui.menu_stack[(ui.menu_top-0x21be)/4].close=CLOSE_NONE;
    unsigned answer=rnd(3);
    speaker=rnd(2) ? 13 : (int)rnd(16);
    session.speaker=(uint16_t)speaker;
    session.phrase_shown=(uint16_t)(1+rnd(3));
    world.flight=0;
    world.offer_index=(uint8_t)rnd(256);
    world.reply=(uint8_t)rnd(4);
    world.merchant_mood=(uint8_t)rnd(256);
    world.trade_price=(uint8_t)(1+rnd(255));
    if (speaker==13) {
        /* A village (type 33) and the merchant of its region. */
        unsigned site=0, m=0;
        for (unsigned tries=0;tries<1000 && !site;++tries) {
            unsigned s=0x100+28*rnd(70);
            if (site_at(s)->type!=33) continue;
            for (unsigned i=0;i<6;++i)
                if (world.merchants[i].region==site_at(s)->region) { site=s; m=i; break; }
        }
        if (!site) { site=0x100; m=0; }
        Merchant *mm=&world.merchants[m];
        uint16_t offset=(uint16_t)(offsetof(World,merchants)+m*sizeof(Merchant));
        world.actors[13].state=(uint8_t)offset;
        world.actors[13].action=(uint8_t)(offset>>8);
        world.location=(uint16_t)site;
        unsigned item=rnd(5);
        world.item_text_id=(uint16_t)(232+item);
        mm->inventory[item]=(uint8_t)(1+rnd(9));
        mm->reputation=(uint8_t)rnd(256);
        mm->flags=(uint8_t)rnd(256);
        mm->debt=(uint16_t)(rnd(3)==0 ? 0 : rnd(65536));
        world.smuggler_debt=(uint16_t)rnd(65536);
    }
    emit_input(1+answer);
    leaf=0; leaf_arg=0; leaf_slot=-1;
    commit_dialogue_reply(answer==0 ? 1 : answer==1 ? 0 : 2,0);
    emit_result();
}

/* 197CF from the conversation 1F7E, with the speaker's record at 47A2.
   The phrase and the face are not on the screen (479E below 2, 47C8 and
   the 47C6 strip clear) and the panel is up. A close-up never makes a
   third companion displace the first (1968C), whose remark 19898 would
   scan at once. */
static void close_case(void)
{
    randomize_stack(MENU_CONVERSATION,0);
    unsigned id=rnd(16);
    speaker=(int)id;
    session.speaker=(uint16_t)id;
    uint8_t *raw=(uint8_t *)&session;
    uint16_t record=(uint16_t)(0xfd8+16*id);
    memcpy(raw+0x47a2-0x46d6,&record,2);
    raw[0x47c6-0x46d6]=raw[0x47c7-0x46d6]=0;
    raw[0x47ce-0x46d6]=raw[0x47cf-0x46d6]=0;
    raw[0x47d1-0x46d6]=0;
    session.portrait_frame=0;
    session.phrase_shown=(uint16_t)rnd(2);
    session.mirror_portraits=(uint8_t)(rnd(4)==0);
    session.room_flags=(uint8_t)((rnd(2) ? 0x80 : 0)|(rnd(5)==0 ? 1 : 0)|(rnd(2)<<1));
    Actor *a=&world.actors[id];
    a->flags=(uint8_t)rnd(256);
    for (unsigned i=0;i<2;++i)
        world.companions[i]=(uint8_t)(rnd(3)==0 ? 0xff : rnd(3)==0 ? id : rnd(16));
    if (world.companions[0]==0xff) world.companions[1]=0xff;
    if ((a->flags&0x40) && (session.room_flags&0x80) && world.companions[0]!=0xff &&
        world.companions[1]!=0xff && world.companions[0]!=id && world.companions[1]!=id)
        world.companions[1]=0xff;
    world.flight=(uint8_t)(rnd(8)==0 ? 1+rnd(3) : 0);
    world.battle=(uint8_t)(rnd(6)==0 ? 1+rnd(3) : 0);
    world.event=(uint8_t)(rnd(2) ? 0 : rnd(100));
    world.panel_frame=10;
    world.mode=128;
    /* 137B5 starts the sky (138B0) outdoors and in room 5 of types 16 and 32. */
    world.room=(uint8_t)(rnd(3)==0 ? 1 : rnd(2) ? 5 : 2+rnd(4));
    emit_input(6);
    closing=1;
    drawn_count=0;
    leaf=0;
    close_conversation();
    closing=0;
    putchar((int)drawn_count);
    for (unsigned i=0;i<drawn_count;++i) {
        put_word(drawn[i]&0xffff);
        putchar((int)(drawn[i]>>16));
    }
    putchar(leaf==LEAF_RESUME);
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *data=archive_load(name,&size);
    int ok=data && size<65536;
    if (ok) {
        put_word((unsigned)size);
        fwrite(data,1,size,stdout);
    }
    free(data);
    return ok;
}

/* The front page and the DAC (6-bit), as tests/console.c writes them. */
static void emit_screen(void)
{
    uint8_t dac[768];
    for (int i=0;i<256;++i) {
        dac[3*i]=(uint8_t)(palette[i]>>18);
        dac[3*i+1]=(uint8_t)(palette[i]>>10&63);
        dac[3*i+2]=(uint8_t)(palette[i]>>2&63);
    }
    fwrite(page,1,64000,stdout);
    fwrite(dac,1,sizeof dac,stdout);
}

static void emit_screen_result(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    emit_screen();
    put_word(random_masked_state());
    putchar(message_line_reached);
    putchar((int)signal_frames);
    putchar((int)connect_frames);
}

/* 1283A/1283E play_messages and 128A1 show_message_sender, each run by
   transmission_tick in nine-tick steps until the phase is idle or
   play_message_line is reached. Senders are the console's 9..11. */
static void transmission_case(unsigned op)
{
    randomize_stack(0,0);
    ui.menu_top=0x21be;
    world.transmission_count=(uint8_t)(1+rnd(10));
    unsigned read=rnd(2);
    for (unsigned i=0;i<world.transmission_count;++i) {
        world.transmissions[2*i]=(uint8_t)((rnd(2) ? 0x80 : 0)|(9+rnd(3)));
        world.transmissions[2*i+1]=(uint8_t)rnd(256);
    }
    world.transmissions[2*rnd(world.transmission_count)]=(uint8_t)((read ? 0x80 : 0)|(9+rnd(3)));
    session.portrait_frame=0;
    session.mirror_portraits=(uint8_t)(rnd(4)==0);
    session.interruption=0;
    world.message_actor=(uint8_t)rnd(256);
    unsigned salt=rnd(256);
    for (unsigned i=0;i<64000;++i) page[i]=(uint8_t)(i*13+i/320+salt);
    vga_initial_palette(palette);
    unsigned who=9+rnd(3);
    emit_input(op);
    emit_screen();
    putchar((int)(op==4 ? read : who));
    message_line_reached=0;
    signal_frames=connect_frames=0;
    phase=IDLE;
    if (op==4) play_messages((int)read);
    else {
        sender=who;
        show_message_sender();
    }
    while (transmission_busy() && !message_line_reached) transmission_tick(CONSOLE_FRAME_TICKS,0);
    emit_screen_result();
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    if (!resource("DNVGA.HSQ") || !resource("COMM.HSQ") || !resource("DNCHAR.BIN") ||
        !resource("DNCHAR2.BIN") || !resource("COMMAND1.HSQ")) return 1;
    for (unsigned i=0;i<2000;++i) click_case();
    for (unsigned i=0;i<600;++i) reply_case();
    for (unsigned i=0;i<48;++i) transmission_case(4+i%2);
    for (unsigned i=0;i<600;++i) close_case();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

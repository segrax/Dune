/* Emit native cases for tools/check_eventloop.py: scripts of passes of
   1D815 game_event_loop in room 1 of a site, with the near handlers the
   passes dispatch logged instead of run. A case is the entry (1D815 or
   the 1D820 back edge), the steps, the state before (DS:0000..3CBB, the
   session 46D6..485D, the page, the DAC, the input record and the random
   states), each step's tick, int 33h sample, fire keys, keypad keys,
   Ctrl and P, the keys of a pause, the state after and the log: the
   step, the handler word and AL (DC35). A case on the map (entry bit 2)
   first gives the state 15A1A enters it from. */
#include <stdint.h>
int probe_handler(uint16_t handler,uint8_t buttons);
#define call_near(h,b) probe_handler(h,b)
#include "../src/dispatch.c"
#undef call_near
#include "dos_image.h"
#include "archive.h"
#include "intro.h"
#include "state.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static struct { uint8_t step; uint16_t handler; uint8_t buttons; } calls[64];
static unsigned call_count, step_index;

int probe_handler(uint16_t handler,uint8_t buttons)
{
    if (call_count<sizeof calls/sizeof calls[0]) {
        calls[call_count].step=(uint8_t)step_index;
        calls[call_count].handler=handler;
        calls[call_count].buttons=buttons;
    }
    ++call_count;
    return 0;
}

static void put_word(unsigned w)
{
    putchar((int)(w&255));
    putchar((int)(w>>8&255));
}

/* The fields of the loop in DS order: CE7A, DC34..DC39, DC62..DC65,
   DC5C..DC61, DC5A, DCE4..DCE8, CE9D, CE9E, CEE8, CEBA, CEE6, DC57,
   DC42, DC44, DC46, 2582, DC4A..DC4F, DCF1, DD02, DC66..DCE3, DC50..DC56,
   CEC8..CED4, CE9A, CE80. */
static void put_runtime(void)
{
    put_word((uint16_t)runtime.ticks);
    put_word(runtime.buttons);
    put_word((uint16_t)runtime.pointer_x);
    put_word((uint16_t)runtime.pointer_y);
    put_word((uint16_t)runtime.last_pointer_x);
    put_word((uint16_t)runtime.last_pointer_y);
    put_word(runtime.repeat_item);
    put_word(runtime.repeat_time);
    put_word(runtime.pressed_item);
    put_word(runtime.message_time);
    uint8_t bytes[]={(uint8_t)runtime.menu_page,runtime.more_row,runtime.menu_transition,
                     runtime.hover_row,runtime.menu_rows,runtime.enter_key,runtime.ctrl_key,
                     runtime.scan_code,runtime.space_key,runtime.keypad_enter,runtime.fire_keys};
    fwrite(bytes,1,sizeof bytes,stdout);
    put_word((uint16_t)runtime.cursor_x);
    put_word((uint16_t)runtime.cursor_y);
    putchar((uint8_t)runtime.cursor_visible);
    put_word(runtime.cursor_offset);
    fwrite(&runtime.glide.tick,1,6,stdout);
    putchar(runtime.companion_phase);
    putchar(runtime.globe_results);
    fwrite(&runtime.callbacks,1,sizeof runtime.callbacks,stdout);
    putchar(runtime.motion.tick);
    put_word((uint16_t)runtime.motion.horizontal);
    put_word((uint16_t)runtime.motion.vertical);
    putchar(runtime.motion.carry_x);
    putchar(runtime.motion.carry_y);
    fwrite(runtime.keypad,1,sizeof runtime.keypad,stdout);
    putchar(runtime.pause_key);
    putchar(runtime.pause_enabled);
}

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    fwrite(page,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
    put_runtime();
    put_word(random_masked_state());
    put_word(random_word_state());
    put_word(random_range_state());
}

/* The keys IRQ 1 gives a pause, one at each wait of 1DED6 and 1DEE0:
   FFh lets go of P, another value is the make code for CEE8. */
static const uint8_t *pause_script;
static unsigned pause_at;

/* The phase clock stands still: check_eventloop.py runs DOS without IRQ 0. */
static void tick(void)
{
    if (!pause_active()) return;
    if (!pause_script || pause_at>=4 || !pause_script[pause_at]) exit(6);
    uint8_t key=pause_script[pause_at++];
    if (key==0xff) runtime.pause_key=0;
    else runtime.scan_code=key;
}

static int start(unsigned site)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=(uint16_t)(0x100+28*(site-1));
    set_start_location((unsigned)world.sites[site-1].type<<8|1u,site<<8|128u);
    world.last_site=world.location;
    world.current_view=0xff;
    return initial_game_view();
}

/* keys: bit i holds scan code 47h+i (CEC8+i); ctrl holds CE9E; pause bit
   0 holds P (CE9A) and bit 1 sets CE80. */
typedef struct {
    uint16_t tick; int16_t x,y; uint8_t buttons,space,enter;
    uint16_t keys; uint8_t ctrl,pause;
} Step;
enum { MAX_STEPS=6 };
typedef struct {
    int back_edge;     /* enter at 1D820 rather than 1D815 */
    uint16_t record;   /* 2570, 0 for the room's */
    int scripted;      /* 4774 */
    int panel;         /* the steps' x,y are offsets from a point: 1 the first
                          panel item, 2 a repeating one, 3 a room actor */
    int glide;         /* DC4B */
    Step steps[MAX_STEPS];
    int last_room;     /* 11A1 (room 1 moves up) */
    int held;          /* DC5C holds the point's item, DC34/DC35 the left button */
    uint8_t pause[4];  /* the keys of a pause (pause_script) */
    int map;           /* 11860 enters the map (46EB 80h); 2 adds the inset's 40h */
} Case;

/* Points on panel items: the first item found and one with 4000h; and
   a room actor or the ornithopter 19285 picks. */
static int item_x[3], item_y[3];

static void find_items(void)
{
    item_x[0]=item_x[1]=-1;
    for (int y=152;y<200;y+=2)
        for (int x=0;x<320;x+=2) {
            uint16_t offset=hit_test_panel(x,y);
            const PanelControl *control=hud_panel_item(offset);
            if (!control) continue;
            if (item_x[0]<0) { item_x[0]=x; item_y[0]=y; }
            if (item_x[1]<0 && (control->flags&0x4000)) { item_x[1]=x; item_y[1]=y; }
        }
    if (item_x[1]<0) { item_x[1]=item_x[0]; item_y[1]=item_y[0]; }
    item_x[2]=160;
    item_y[2]=60;
    for (int y=0;y<152;y+=2)
        for (int x=0;x<320;x+=2) {
            unsigned cx;
            if (pick_room_actor_or_aircraft(x,y,&cx) && (cx<0x0f || cx==0x2f)) {
                item_x[2]=x;
                item_y[2]=y;
                return;
            }
        }
}

static const Case cases[]={
    /* A move, then a pass without a change. */
    {0,0,0,0,0,{{0x120,110,90,0,0,0},{0x121,110,90,0,0,0}}},
    /* Left press in the room, drag, held, release. */
    {0,0,0,0,0,{{0x200,160,60,1,0,0},{0x201,170,70,1,0,0},{0x202,170,70,1,0,0},
                {0x203,170,70,0,0,0}}},
    {0,0,0,0,0,{{0x200,40,120,1,0,0},{0x201,40,120,0,0,0}}},
    {0,0,0,0,0,{{0x200,280,40,1,0,0},{0x201,281,41,1,0,0},{0x202,281,41,0,0,0}}},
    /* Right press, drag, release; both buttons. */
    {0,0,0,0,0,{{0x300,200,80,2,0,0},{0x301,210,85,2,0,0},{0x302,210,85,0,0,0}}},
    {0,0,0,0,0,{{0x300,200,80,3,0,0},{0x301,200,80,2,0,0},{0x302,200,80,0,0,0}}},
    {0,0,0,0,0,{{0x300,200,80,1,0,0},{0x301,200,80,3,0,0},{0x302,200,80,1,0,0},
                {0x303,200,80,0,0,0}}},
    /* The panel: a press and release, a held repeat. */
    {0,0,0,1,0,{{0x400,0,0,1,0,0},{0x401,0,0,0,0,0}}},
    {0,0,0,1,0,{{0x400,0,0,2,0,0},{0x401,0,0,0,0,0}}},
    {0,0,0,2,0,{{0x400,0,0,1,0,0},{0x410,0,0,1,0,0},{0x432,0,0,1,0,0},{0x433,0,0,1,0,0},
                {0x470,0,0,1,0,0},{0x471,0,0,0,0,0}}},
    /* DC5C held from 3C0h: 1D8DA fires at 32h ticks on the item, not off
       it; the release fires it again. */
    {0,0,0,1,0,{{0x3f1,0,0,1,0,0},{0x3f2,0,0,1,0,0},{0x3f3,0,0,1,0,0},{0x430,1,0,1,0,0},
                {0x440,0,0,1,0,0},{0x441,0,0,0,0,0}},0,1},
    {0,0,0,1,0,{{0x400,0,0,1,0,0},{0x401,0,0,2,0,0},{0x402,0,0,0,0,0}},0,1},
    /* 19215: an actor or the ornithopter; room 1 below the exit row. */
    {0,0,0,3,0,{{0x380,0,0,1,0,0},{0x381,0,0,0,0,0}}},
    {0,0,0,0,0,{{0x390,160,60,1,0,0},{0x391,160,60,0,0,0},{0x392,160,160,1,0,0},
                {0x393,160,160,0,0,0}},1},
    /* Space and Enter hold the left button. */
    {0,0,0,0,0,{{0x500,160,60,0,1,0},{0x501,160,60,0,1,0},{0x502,160,60,0,0,0}}},
    {0,0,0,1,0,{{0x500,0,0,0,0,1},{0x501,0,0,1,0,1},{0x502,0,0,1,0,0},{0x503,0,0,0,0,0}}},
    /* 4774: only a left press, for 11707. */
    {0,0,1,0,0,{{0x600,160,60,1,0,0},{0x601,160,60,0,0,0},{0x602,160,60,2,0,0},
                {0x603,160,60,0,0,0}}},
    /* A glide from the 1D820 back edge. */
    {1,0,0,0,1,{{0x700,0,0,0,0,0},{0x703,0,0,0,0,0},{0x706,0,0,0,0,0},{0x70c,0,0,0,0,0},
                {0x713,0,0,1,0,0}}},
    /* The map record 1A9E and the idle record 2572. */
    {0,INPUT_MAP,0,0,0,{{0x800,100,50,0,0,0},{0x801,100,50,1,0,0},{0x802,104,52,1,0,0},
                        {0x803,104,52,0,0,0},{0x804,104,52,2,0,0},{0x805,90,52,2,0,0}}},
    {0,INPUT_MAP,0,0,0,{{0x810,100,50,2,0,0},{0x811,100,50,0,0,0},{0x812,100,50,3,0,0},
                        {0x813,100,50,0,0,0}}},
    {0,INPUT_MAP,0,1,0,{{0x800,0,0,1,0,0},{0x801,0,0,0,0,0}}},
    {0,INPUT_IDLE,0,0,0,{{0x900,100,50,0,0,0},{0x901,100,50,1,0,0},{0x902,100,50,0,0,0},
                         {0x903,100,50,2,0,0},{0x904,120,50,2,0,0}}},
    /* 1DF56 keypad aiming: up, right, down, left and the diagonals, held
       and let go, then the 1D962 glide; 4Ch and Ins/Del give no motion. */
    {0,0,0,0,0,{{0xa00,100,100,0,0,0,1<<1},{0xa01,100,100,0,0,0},{0xa07,100,100,0,0,0},
                {0xa0d,100,100,0,0,0},{0xa40,100,100,0,0,0}}},
    {0,0,0,0,0,{{0xa00,100,100,0,0,0,1<<6},{0xa01,100,100,0,0,0,1<<6},{0xa07,100,100,0,0,0},
                {0xa40,100,100,0,0,0}}},
    {0,0,0,0,0,{{0xa00,160,60,0,0,0,1<<9},{0xa01,160,60,0,0,0},{0xa07,160,60,0,0,0},
                {0xa13,160,60,0,0,0},{0xa40,160,60,0,0,0}}},
    {0,0,0,0,0,{{0xa00,280,170,0,0,0,1<<4},{0xa01,280,170,0,0,0},{0xa40,280,170,0,0,0}}},
    {0,0,0,0,0,{{0xa00,40,40,0,0,0,1<<10},{0xa01,40,40,0,0,0},{0xa40,40,40,0,0,0}}},
    {0,0,0,0,0,{{0xa00,200,120,0,0,0,1<<0|1<<2},{0xa01,200,120,0,0,0,1<<8},
                {0xa02,200,120,0,0,0},{0xa40,200,120,0,0,0}}},
    {0,0,0,0,0,{{0xa00,150,90,0,0,0,1<<5|1<<11|1<<12},{0xa01,150,90,0,0,0,1<<1|1<<9},
                {0xa02,150,90,0,0,0}}},
    /* An aim with Space held, and from the panel. */
    {0,0,0,1,0,{{0xa00,0,0,0,1,0,1<<1},{0xa01,0,0,0,0,0},{0xa40,0,0,0,0,0}}},
    {0,0,0,1,0,{{0xa00,0,0,0,0,0,1<<6},{0xa01,0,0,0,0,0},{0xa40,0,0,0,0,0}}},
    /* 1DFB7 Ctrl: 1E1D1 moves the pointer itself, faster as it goes. */
    {0,0,0,0,0,{{0xb00,100,100,0,0,0,1<<6,1},{0xb02,100,100,0,0,0,1<<6,1},
                {0xb05,100,100,0,0,0,1<<6|1<<9,1},{0xb10,100,100,0,0,0,1<<9,1},
                {0xb11,100,100,0,0,0,0,1},{0xb12,100,100,0,0,0}}},
    {0,0,0,0,0,{{0xb00,300,190,0,0,0,1<<10,1},{0xb03,300,190,0,0,0,1<<10,1},
                {0xb30,300,190,0,0,0,1<<10,1},{0xb31,300,190,0,0,0,1<<0,0}}},
    /* Ctrl motion and aiming under the map record without the map: 46EB
       is 0, so 1E0A2..1E11C add nothing to the controls of 1DFFD. */
    {0,INPUT_MAP,0,0,0,{{0xc00,100,50,0,0,0,1<<4,1},{0xc04,100,50,0,0,0,1<<4,1},
                        {0xc05,100,50,0,0,0}}},
    {0,INPUT_MAP,0,0,0,{{0xc10,100,50,0,0,0,1<<1},{0xc11,100,50,0,0,0},{0xc17,100,50,0,0,0},
                        {0xc40,100,50,0,0,0}}},
    {0,INPUT_MAP,0,0,0,{{0xc10,200,120,0,0,0,1<<6},{0xc11,200,120,0,0,0,1<<9},
                        {0xc12,200,120,0,0,0},{0xc40,200,120,0,0,0}}},
    /* The map up (46EB 80h, then C0h): 1E0A2 the sprites of 3CBE, 1E0DB
       the markers of A5C0, and Ctrl motion there. */
    {0,0,0,0,0,{{0xc20,160,80,0,0,0,1<<1},{0xc21,160,80,0,0,0},{0xc27,160,80,0,0,0},
                {0xc60,160,80,0,0,0}},0,0,{0},1},
    {0,0,0,0,0,{{0xc20,100,60,0,0,0,1<<6},{0xc21,100,60,0,0,0,1<<9},{0xc22,100,60,0,0,0,1<<4},
                {0xc23,100,60,0,0,0,1<<0},{0xc24,100,60,0,0,0},{0xc60,100,60,0,0,0}},0,0,{0},1},
    {0,0,0,0,0,{{0xc20,250,40,0,0,0,1<<10},{0xc21,250,40,0,0,0,1<<8},{0xc22,250,40,0,0,0,1<<2},
                {0xc23,250,40,0,0,0},{0xc60,250,40,0,0,0}},0,0,{0},1},
    {0,0,0,0,0,{{0xc20,40,140,0,0,0,1<<1},{0xc21,40,140,0,0,0,1<<6},{0xc22,40,140,0,0,0},
                {0xc60,40,140,0,0,0}},0,0,{0},2},
    {0,0,0,0,0,{{0xc20,200,100,0,0,0,1<<4},{0xc21,200,100,0,0,0,1<<9},{0xc22,200,100,0,0,0},
                {0xc60,200,100,0,0,0}},0,0,{0},2},
    {0,0,0,0,0,{{0xc30,120,70,0,0,0,1<<6,1},{0xc34,120,70,0,0,0,1<<6,1},
                {0xc35,120,70,0,0,0}},0,0,{0},1},
    /* 1DE7B: P without CE80; P held then let go, Escape redraws, Space
       resumes; Enter resumes at once; P with a keypad key held. */
    {0,0,0,0,0,{{0xd00,120,80,0,0,0,0,0,1},{0xd01,120,80,0,0,0}}},
    {0,0,0,0,0,{{0xd00,120,80,0,0,0,0,0,3},{0xd01,120,80,0,0,0}},0,0,{0xff,1,0x39}},
    {0,0,0,0,0,{{0xd00,120,80,1,0,0},{0xd01,120,80,1,0,0,0,0,3},{0xd02,120,80,0,0,0}},0,0,
     {0xff,0x1c}},
    {0,0,0,1,0,{{0xd00,0,0,0,0,0,1<<1,0,3},{0xd01,0,0,0,0,0},{0xd40,0,0,0,0,0}},0,0,
     {0xff,1,1,0x10}},
    {0,INPUT_MAP,0,0,0,{{0xd00,100,50,0,0,0,0,0,3},{0xd01,100,50,0,0,0}},0,0,{0xff,0x39}},
};

static unsigned step_count(const Case *c)
{
    unsigned n=0;
    while (n<MAX_STEPS && (c->steps[n].tick || c->steps[n].x || c->steps[n].buttons)) ++n;
    return n;
}

static void apply(const Case *c,const Step *s)
{
    int x=s->x, y=s->y;
    if (c->panel) { x+=item_x[c->panel-1]; y+=item_y[c->panel-1]; }
    runtime.ticks=s->tick;
    runtime.space_key=s->space;
    runtime.enter_key=s->enter;
    for (unsigned i=0;i<13;++i) runtime.keypad[i]=(uint8_t)(s->keys>>i&1 ? 0xff : 0);
    runtime.ctrl_key=(uint8_t)(s->ctrl ? 0xff : 0);
    runtime.pause_key=(uint8_t)(s->pause&1 ? 0xff : 0);
    runtime.pause_enabled=(uint8_t)(s->pause&2 ? 0xff : 0);
    set_pointer_input(x,y,s->buttons);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    play_set_waits(&hooks);
    static const unsigned sites[]={1,12,48};
    for (size_t i=0;i<sizeof sites/sizeof sites[0];++i)
        for (size_t k=0;k<sizeof cases/sizeof cases[0];++k) {
            const Case *c=&cases[k];
            unsigned n=step_count(c);
            if (!start(sites[i])) return 2;
            if (c->map) {
                /* The state 15A1A starts from, 11860 having negated FB. */
                world.current_view=(uint8_t)-world.current_view; /* 1186E */
                putchar((c->back_edge ? 2 : 1)|4);
                put_state();
                world.current_view=(uint8_t)-world.current_view;
                if (!initial_game_view() || !(session.display_flags&128)) return 8;
                if (c->map==2) session.display_flags|=64; /* 1542F */
            }
            if (c->record) ui.input_handlers=c->record;
            session.scripted_scene=(uint8_t)c->scripted;
            find_items();
            runtime.callbacks.count=0;
            runtime.callbacks.frame=0;
            runtime.cursor_visible=0;
            runtime.pointer_x=runtime.last_pointer_x=100;
            runtime.pointer_y=runtime.last_pointer_y=100;
            runtime.buttons=0;
            runtime.fire_keys=0;
            runtime.repeat_item=runtime.pressed_item=0;
            runtime.glide.remaining=0;
            memset(&runtime.motion,0,sizeof runtime.motion);
            runtime.scan_code=0;
            if (c->last_room) world.last_room=1;
            if (c->held) {
                runtime.repeat_item=hit_test_panel(item_x[c->panel-1],item_y[c->panel-1]);
                runtime.repeat_time=0x3c0;
                runtime.buttons=0x0101;
            }
            if (c->glide) {
                runtime.glide.x=runtime.pointer_x;
                runtime.glide.y=runtime.pointer_y;
                runtime.glide.tick=(uint8_t)(c->steps[0].tick-9);
                runtime.glide.remaining=4;
                runtime.glide.target_x=40;
                runtime.glide.target_y=30;
            }
            apply(c,&c->steps[0]);
            if (!c->map) putchar(c->back_edge ? 2 : 1);
            putchar((int)n);
            put_state();
            for (unsigned s=0;s<n;++s) {
                const Step *t=&c->steps[s];
                int x=t->x, y=t->y;
                if (c->panel) { x+=item_x[c->panel-1]; y+=item_y[c->panel-1]; }
                put_word(t->tick);
                put_word((uint16_t)x);
                put_word((uint16_t)y);
                putchar(t->buttons);
                putchar(t->space);
                putchar(t->enter);
                put_word(t->keys);
                putchar(t->ctrl);
                putchar(t->pause);
            }
            fwrite(c->pause,1,sizeof c->pause,stdout);
            pause_script=c->pause;
            pause_at=0;
            call_count=0;
            for (step_index=0;step_index<n;++step_index) {
                if (step_index) apply(c,&c->steps[step_index]);
                else if (!c->back_edge) begin_game_event_loop();
                game_event_loop();
            }
            if (pause_at<4 && c->pause[pause_at]) return 7;
            put_state();
            if (call_count>sizeof calls/sizeof calls[0]) return 5;
            putchar((int)call_count);
            for (unsigned j=0;j<call_count;++j) {
                putchar(calls[j].step);
                put_word(calls[j].handler);
                putchar(calls[j].buttons);
            }
        }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

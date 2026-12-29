/* Emit native cases for tools/check_delivery.py: 12566 sending a spice
   shipment from the palace communications room (site 1, room 8). Each
   case (a case byte, 0 ending the trace) enters the room through
   initial_game_view from a new game, then sets the quoted amount 1158
   with C0 FFFFh, the demand BC, the stockpile, the demand count C3, the
   flags BF and Duncan (actor 3) present. The native runs 135C8's
   shipment_commit, the room captures and shipment_advance to its end.
   The trace is the case byte, the states (DS:0000..3CBB, the session and
   its tail 46D6..487F, the page and the DAC) before and after
   initial_game_view, the state and the random states D824..D829 before
   the shipment, then the state with the shipment's last page and DAC
   and the random states after it. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "console.h"
#include "init.h"
#include "intro.h"
#include "messages.h"
#include "stars.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t held[4*(0x3cbc+sizeof(Session)+sizeof(SessionTail)+64000+768)+12];
static size_t used;

static void put(const void *data,size_t n)
{
    memcpy(held+used,data,n);
    used+=n;
}

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    put(ds,sizeof ds);
    put(&session,sizeof session);
    put(&session_tail,sizeof session_tail);
    put(page,64000);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    put(dac,sizeof dac);
}

/* The random states D824, D826 and D828. */
static void put_seeds(void)
{
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state()};
    put(words,sizeof words);
}

/* No window: wait_irq's guard advances CE7A one tick per wait. */
static void tick(void)
{
}

static int start(void)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=0x100;
    return 1;
}

static uint32_t seed=4242;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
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
    static Interface initial_ui;
    initial_ui=ui;
    /* The ratios 12587 classes: below, at and above 80h, from C0h, the
       1FFh limit at 1257F and the minimum 1 at 1258B. */
    static const unsigned ratio[]={40,128,150,220,128,90,600,0};
    for (unsigned c=0;c<8;++c) {
        ui=initial_ui;
        runtime.pointer_x=runtime.pointer_y=0;
        if (!start()) return 2;
        set_start_location((unsigned)world.sites[0].type<<8|8u,1u<<8|128u);
        world.last_site=world.location;
        world.current_view=0xff;
        /* Duncan stands in the room, or follows Paul there for 140E6. */
        world.actors[3].room=world.room;
        world.actors[3].type=world.type;
        world.actors[3].mode=world.mode;
        world.actors[3].site=world.site;
        if (c&1) {
            world.actors[3].flags|=0x40;
            world.followers|=8;
        }
        used=0;
        put_state();
        if (!initial_game_view()) return 3;
        put_state();
        unsigned demand=500+rnd(4000);
        world.emperor_demand=(uint16_t)demand;
        world.selected_shipment=(uint16_t)(demand*ratio[c]/128);
        if (!world.selected_shipment) world.selected_shipment=1;
        world.pending_shipment=0xffff;
        world.spice_stockpile=(uint16_t)(world.selected_shipment+rnd(3000));
        world.demand_count=(uint8_t)rnd(16);
        world.shipment_flags=(uint8_t)(rnd(2) ? 8 : 0);
        world.last_room=8;
        put_state();
        put_seeds();
        uint16_t followers=world.followers;
        if (!shipment_commit()) return 4;
        if (!capture_shipment(followers)) return 5;
        static uint8_t out[64000];
        static unsigned colors[256];
        int phase;
        while ((phase=shipment_advance(1,0,0,out,colors,NULL))>0)
            ;
        if (phase<0) return 6;
        memcpy(page,out,sizeof out);
        memcpy(palette,colors,sizeof colors);
        put_state();
        put_seeds();
        putchar((int)c+1);
        fwrite(held,1,used,stdout);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

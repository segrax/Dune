/* Emit native cases for tools/check_commroom.py: 12997 closing a
   transmission in the palace communications room (site 1, room 8).
   Each case (the sender and the type of the newest message, 0 ending
   the trace) enters the room through initial_game_view from a new game
   with the mailbox the case sets, opens the unread messages (1283A)
   and the newest sender (1290B, 128A1, the line), then closes it with
   transmission_disconnect(0). The trace is the two case bytes, the states
   (DS:0000..3CBB, the session and its tail 46D6..487F, the page
   and the DAC) before and after initial_game_view, the state and the random
   states D824..D829 before the close, then the state and random states
   after it. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "console.h"
#include "init.h"
#include "intro.h"
#include "transmission.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* A case is held until its line is up: types without a line for the
   sender leave no transmission to close. */
static uint8_t held[3*(0x3cbc+sizeof(Session)+sizeof(SessionTail)+64000+768)+6];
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

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    play_set_waits(&hooks);
    /* Each sender with each transmission type of the newest message. */
    for (unsigned c=0;c<48;++c) {
        unsigned actor=9+c/16, type=c%16;
        if (!start()) return 2;
        set_start_location((unsigned)world.sites[0].type<<8|8u,1u<<8|128u);
        world.last_site=world.location;
        world.current_view=0xff;
        world.transmission_count=2;
        world.transmissions[0]=0x80|9;
        world.transmissions[1]=1;
        world.transmissions[2]=(uint8_t)actor;
        world.transmissions[3]=(uint8_t)type;
        world.unread_transmissions=1;
        used=0;
        put_state();
        if (!initial_game_view()) return 3;
        put_state();
        if (play_messages(0)!=1) return 4;
        while (transmission_busy()) if (transmission_tick(CONSOLE_FRAME_TICKS,0)<0) return 5;
        if (play_read(0)<0) return 6;
        while (transmission_busy()) if (transmission_tick(CONSOLE_FRAME_TICKS,0)<0) return 7;
        if (!session.interruption) continue;
        put_state();
        put_seeds();
        putchar((int)actor);
        putchar((int)type);
        fwrite(held,1,used,stdout);
        used=0;
        if (transmission_disconnect(0)<0) return 9;
        put_state();
        put_seeds();
        fwrite(held,1,used,stdout);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

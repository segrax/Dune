#include "archive.h"
#include "effects.h"
#include "game.h"
#include "init.h"
#include "messages.h"
#include "dispatch.h"
#include "play.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "transmission.h"
#include <stdio.h>

/* The retired PLAY_ACTOR: 1F7E or a chief's report up, and the inset
   dispatched over a report. */
static int actor_mode(void)
{
    return play_actor_menu() || (dispatch_open() && menu_stack_holds_close(CLOSE_CHIEF));
}

/* The room, with neither a sequence, a phrase nor the actor
   menu up. */
static int room_mode(void)
{
    return !play_in_flight() && !play_sequence() && !play_speaking() && !actor_mode();
}

static unsigned effect_ids[4], effects;
static void record_effect(unsigned id)
{
    if (effects<4) effect_ids[effects]=id;
    ++effects;
}

#define CHECK(test) do { if (!(test)) { fprintf(stderr,"line %d %s\n",__LINE__,#test); return 1; } } while (0)

int main(void)
{
    CHECK(archive_open("data/DUNE.DAT") && game_init(42) &&
          state_init() && text_init());
    time_reset();
    world.stage=20;
    world.current_view=0;
    world.current_type=255;
    time_tick(1000);
    CHECK(world.stage==21 && world.location_message_count==1);
    world.room=8;
    CHECK(play_room() && play_messages(0)==1);
    /* 12851 runs after the signal and the 12814 voice wait. */
    CHECK(world.location_message_count==1 && transmission_voice()==0x2a);
    CHECK(!transmission_tick(180,1));
    unsigned seed=random_masked_state();
    CHECK(!transmission_tick(20,1) && random_masked_state()==seed);
    CHECK(world.location_message_count==1);
    CHECK(transmission_tick(0,0)==1 && menu[0]==131 && menu[1]==163);
    CHECK(!world.location_message_count);
    CHECK(play_read(0)==1 && transmission_voice()==0x25);
    CHECK(!transmission_tick(117,1) && !transmission_effect());
    CHECK(!transmission_tick(0,0) && transmission_effect()==EFFECT_CONNECT);
    CHECK(!transmission_tick(217,0) && transmission_tick(1,0)==1);
    CHECK(play_speaking() && menu[1]==149 && !world.unread_transmissions);
    CHECK(message_count(1)==1);
    /* 12999 blocks: 128B5's effect 0Ah, 12773's effect 9, the room. */
    static const PlayWaits hooks={.effect=record_effect};
    play_set_waits(&hooks);
    CHECK(transmission_disconnect(6)==1 && !transmission_busy());
    play_set_waits(NULL);
    CHECK(effects==2 && effect_ids[0]==EFFECT_CONNECT && effect_ids[1]==EFFECT_DISCONNECT);
    CHECK(room_mode() && !session.interruption && world.event==6);
    /* Four rows plus More. The last page puts More below Cancel. */
    world.transmission_count=6;
    for (int i=0;i<6;++i) world.transmissions[2*i]=(uint8_t)(128+9+i%3);
    CHECK(play_messages(1)==1 && transmission_voice()==0x2b);
    CHECK(transmission_tick(180,0)==1 && menu[0]==131 && menu[3]==131 && menu[4]==160);
    play_more();
    CHECK(menu[0]==130 && menu[1]==129 && menu[2]==163 && menu[3]==160 && !menu[4]);
    play_more();
    CHECK(menu[0]==131 && menu[4]==160);
    CHECK(transmission_cancel()==1 && transmission_voice()==0x29);
    CHECK(!transmission_tick(30,1) && transmission_tick(1,0)==1 && room_mode());
    play_reset();
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

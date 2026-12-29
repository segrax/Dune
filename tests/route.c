#include "story.h"
#include "hud.h"
#include "actors.h"
#include "portrait.h"
#include <stdlib.h>
#include "archive.h"
#include "economy.h"
#include "game.h"
#include "init.h"
#include "play.h"
#include "state.h"
#include "dos_fixture.h"
#include "text.h"
#include "troops.h"
#include <stdio.h>
#include <string.h>

/* 1186E: opening the map from the game view negates a positive FB
   before 15A1A, and 15A9A leaves it. The tests reach the map through
   play_map, so they make that step here. */
static int open_map(int site)
{
    if (!(world.current_view&128)) world.current_view=(uint8_t)-world.current_view;
    return play_map(site);
}

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"%d  %s\n",__LINE__,#expr); return 1; \
} } while (0)

static unsigned word(unsigned p)
{
    return (*state_address(p))+256u*(*state_address(p+1));
}

int main(void)
{
    DialogueLine line;
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42) && state_init() && text_init());
    play_new();
    CHECK(scene_open(PALACE));
    actors_relocate(0x0102,0x0c80);
    story_step(4);
    /* 195E2 is a 1F7E handler: 193DF has set 47BE for the Fremen. */
    CHECK(dialogue_begin(14));
    CHECK(troop_recruit(&line)==1);
    CHECK(troop_order(3,TROOP_PROSPECTING,&line)==1);
    (*state_address(0x1176))=255;
    CHECK(open_map(12)==1 && play_contact(0)==1);
    CHECK((*state_address(0x1954))==3 && session.contact_troop==0x8e0);
    /* 180AC disables continue without one or two stops and selects clear;
       otherwise it selects continue. */
    CHECK(play_dispatch(11)==1 && menu[1]==(92|COMMAND_SELECTED) && menu[0]==(91|COMMAND_DISABLED));
    CHECK(menu[2]==161 && menu[3]==163 && !menu[4]);
    CHECK(test_voice_active());
    CHECK(!troop_route_add(0) && !troop_route_add(71));
    CHECK(play_route(0)==1 && menu[0]==(91|COMMAND_SELECTED) && menu[1]==92 && session.route_count==1);
    CHECK(play_dispatch(18)==1 && play_route(0)==1);
    CHECK(session.route[0]==0x218 && session.route[1]==0x2dc);
    CHECK(!world.prospector_route[0] && !troop_destination(3));
    CHECK(play_route(92)==1 && !session.route[0] && !session.route_count);
    CHECK(play_dispatch(11)==1 && play_route(0)==1);
    CHECK(play_dispatch(18)==1 && play_route(0)==1);
    CHECK(play_route(91)==1 && !troop_destination(3) && menu[2]==161);
    CHECK(play_send_troop()==1 && troop_destination(3)==11);
    CHECK(!(*state_address(0x1954)) && !session.contact_troop);
    CHECK(world.prospector_route[0]==0x218 && world.prospector_route[1]==0x2dc);

    /* Select the marching prospectors and change the first leg. */
    CHECK(play_room()==1 && open_map(11)==1 && play_contact(0)==1);
    CHECK(menu[0]==88 && menu[1]==81);
    unsigned before=world.troops[2].longitude;
    economy_update();
    CHECK(world.troops[2].longitude==before && troop_destination(3)==11);
    CHECK(play_dispatch(18)==1 && session.route_count==2);
    CHECK(play_route(92)==1 && world.prospector_route[0]==0x218);
    CHECK(play_route(0)==1);
    CHECK(play_dispatch(11)==1 && play_route(0)==1);
    CHECK(play_dispatch(12)==1 && play_route(0)==1);
    CHECK(!dispatch_open() && world.troops[2].longitude==before);
    CHECK(troop_destination(3)==18 && world.prospector_route[1]==0x218 && world.prospector_route[2]==0x234);
    for (int i=0;i<150 && world.prospector_route[0];++i) {
        ++(*state_address(2));
        economy_update();
    }
    CHECK(!world.prospector_route[0] && !troop_destination(3) && world.troops[2].location==0x234);
    CHECK((world.sites[10].flags&64) && (world.sites[17].flags&64));
    scene_close();

    /* An equipment run turns into an ordinary march on redirection. */
    CHECK(state_init());
    unsigned t=0x8aa, site=word(t+4);
    (*state_address(t+3))=0x47;
    CHECK(troop_depart((uint16_t)t,0x218));
    CHECK((*state_address(t+3))==0x44 && troop_destination(1)==11);

    /* Departing miners release a suspended workforce at their old site. */
    CHECK(state_init());
    (*state_address(t+3))=16;
    (*state_address(t+18))|=16;
    CHECK(troop_depart((uint16_t)t,0x218));
    CHECK(!((*state_address(t+18))&16) && word(t+10)==world.ticks);

    /* A fighter retreating from a threatened village loses morale.
       The only other group at this site belongs to the enemy. */
    CHECK(state_init());
    unsigned enemy=0x8aa+27;
    CHECK(troop_detach(enemy,word(enemy+4)));
    (*state_address(enemy+16))=128;
    (*state_address(enemy+3))=6;
    (*state_address(enemy+4))=(uint8_t)site;
    (*state_address(enemy+5))=(uint8_t)(site>>8);
    CHECK(troop_attach(enemy,site));
    (*state_address(t+3))=6;
    (*state_address(t+21))=30;
    (*state_address(site+10))|=2;
    CHECK(troop_depart((uint16_t)t,0x218));
    CHECK((*state_address(t+21))==27 && (*state_address(site+8))>=40 && !((*state_address(site+10))&2));
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

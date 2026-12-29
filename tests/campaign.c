#include "actors.h"
#include "archive.h"
#include "combat.h"
#include "events.h"
#include "finale.h"
#include "transition.h"
#include "game.h"
#include "init.h"
#include "play.h"
#include "dispatch.h"
#include "transmission.h"
#include "stars.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each step goes through the same operations the window dispatches.
   Stage numbers are assertions. The test never writes game state. */
#include "actions.h"
#include "picker.h"
#include "flight.h"

/* 1186E: opening the map from the game view negates a positive FB
   before 15A1A, and 15A9A leaves it. The tests reach the map through
   play_map, so they make that step here. */
static int open_map(int site)
{
    if (!(world.current_view&128)) world.current_view=(uint8_t)-world.current_view;
    return play_map(site);
}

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
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%d: %s failed at stage %u, site %u, room %u, flight %d, speaker %d\n", \
            __LINE__, #expr, world.stage, world.site, world.room, world.flight, speaker); return 0; \
} } while (0)

static int visible(unsigned command)
{
    for (int page_number=0;page_number<6;++page_number) {
        for (int i=0;i<5;++i)
            if (menu[i]==command) return 1;
        int more=0;
        while (more<5 && menu[more]!=160) ++more;
        if (more==5) break;
        play_more();
    }
    return 0;
}

/* One press of a panel map arrow, through its 1CCA handler. */
static int scroll_inset(int direction)
{
    int x,y;
    return find_map_arrow(direction,&x,&y) && play_panel_press(x,y)==1 && dispatch_open();
}

static int room(void)
{
    /* A line that started its scene (1A216) holds it until 11707. */
    if (finale_running()) {
        int result=1;
        for (int n=0;result>0 && n<64;++n) {
            if (finale_transition()) finale_tick(DISSOLVE_MS);  /* 1C108 */
            result=finale_next();
        }
        CHECK(result==0);
        finale_close();
        if (world.current_view&128) CHECK(play_restore_troop_contact()==1);
        else {
            play_reset();
            CHECK(play_room()==1);
        }
    }
    /* 18253 leaves a sent troop's chief on the strategy map (1878C). */
    if (actor_mode() || play_map_screen())
        CHECK(play_room()==1);
    CHECK(room_mode() && !session.defeat);
    /* A scene 11771 marked outside a line, or the ending (116FC). */
    if (session.scripted_scene || world.stage==200) {
        play_reset();
        int result=session.scripted_scene ? finale_next() : finale_begin();
        int credits=0;
        for (int n=0;result>0 && n<64;++n) {
            if (finale_credits()) ++credits;
            if (finale_transition()) finale_tick(DISSOLVE_MS);  /* 1C108 */
            result=finale_next();
        }
        CHECK(result==0 && !session.scripted_scene);
        if (world.stage==200) CHECK(credits==16);
        CHECK(play_room()==1);
    }
    return 1;
}

/* The talk command of the last conversation. */
static unsigned last_talk;

/* 194C0 ends a conversation once its lines run out; a DOS player clicks
   the figure again (193AA) to bring 1F7E back before using its rows. */
static int talk_again(int action)
{
    int rows=action==FOLLOW || action==RECRUIT || action==SEARCH ||
             action==REPORT || action==OVERPOWER || action==NEXT || action>=DISPATCH ||
             (action>=ORDERS && action<=INSPECT_MODULES);
    if (!rows || (action>=PHASES && action<DISPATCH) || !room_mode() ||
        play_reporting() || !last_talk) return 1;
    CHECK(visible(last_talk));
    CHECK(play_speak(actor_from_command(last_talk))==1);
    return 1;
}

/* One pass of 1D815 game_event_loop on the room, three IRQ 0 ticks
   (15 ms) after the last: 1D831..1D84B (time_tick, whose 1D84B refreshes
   combat_cycle) and the notification the pass polls. */
static int pass(void)
{
    time_tick(3);
    /* 12BD2 returns with the room redrawn; a local line stays up. */
    if (play_notification() && play_speaking()) CHECK(play_speak(speaker)==1);
    CHECK(room_mode());
    return 1;
}

/* DUNE_IDLE_PASSES inserts idle room passes before the route, as a
   player who waits a moment before the first move. The route must not
   depend on the exact random stream this shifts. */
static int idle_start(void)
{
    const char *count=getenv("DUNE_IDLE_PASSES");
    for (int n=count ? atoi(count) : 0;n>0;--n) CHECK(pass());
    return 1;
}

static int step(int action)
{
    if (action>=POLLS) {
        CHECK(room());
        for (int n=POLLS;n<action;++n) CHECK(pass());
        return 1;
    }
    if (action<FOLLOW || (action!=REPORT && action!=OVERPOWER && action>=READ && action<DISPATCH))
        CHECK(room());
    CHECK(talk_again(action));
    if ((action==ORDERS || action==SEARCH || action>=DISPATCH ||
         (action>=HARVESTER && action<=INSPECT_MODULES)) && !play_reporting()) {
        CHECK(visible(147) && play_troop_command(147)==1);
        CHECK(play_reporting());
    }
    if (action==SEARCH) {
        CHECK(visible(79) && play_troop_command(79)==1);
    }
    if (action>=DISPATCH) {
        unsigned departing=world.troop_id;
        CHECK(departing && departing<=67);
        CHECK(visible(80) && play_troop_command(80)==1 && dispatch_open());
        /* 180DF centres the inset on the detail map. The map arrows bring
           a distant site into it, then 181EC picks it. */
        int x,y;
        CHECK(find_dispatch_site(action-DISPATCH,&x,&y,scroll_inset));
        CHECK(play_dispatch_pick(map_dispatch_click(x,y))==1);
        /* 18256 keeps a prospector's prompt open until 161 sends it. */
        if (dispatch_open()) CHECK(menu[1]==92 && play_send_troop()==1);
        /* depart advances seven steps immediately. A nearby unit may
           already be at the site with the marching flag cleared. Event
           11 lets the chief refuse (182DA); MARCH asks again later. */
        CHECK(site_at(world.troops[departing-1].location)==&world.sites[action-DISPATCH-1] ||
              play_speaking());
    } else if (action>=PHASES) {
        /* The player waits in the room while the loop runs its passes
           until each phase ends (11B23). */
        for (int n=PHASES;n<action;++n) {
            uint16_t phase=world.ticks;
            while (world.ticks==phase) CHECK(pass());
        }
        CHECK(play_room()==1);
    } else if (action>=CONTACT) {
        CHECK(open_map(action-CONTACT)==1 && play_contact(0)==1);
    } else if (action>=FLY) {
        if (action>=EXPLORE) {
            /* Row 152 (1186B) opens the map, whose Take an ornithopter
               (167, 142D9) opens the picker; a press away from every
               site sets that course (1450E). */
            CHECK(visible(152) && call_near(NEAR_ENTER_GAME_VIEW,1)==1 && play_map_screen());
            CHECK(visible(167) && call_near(NEAR_TAKE_ORNITHOPTER,1)==1 && destination_open());
            int explored=0;
            for (int py=45;py<134 && !explored;++py)
                for (int px=81;px<241 && !explored;++px)
                    if (!flight_pick(px,py) && flight_course(px,py)==action-EXPLORE) {
                        CHECK(play_choose_destination(px,py)==1);
                        explored=1;
                    }
            CHECK(explored && heading==action-EXPLORE);
        } else if (action>=RIDE) {
            CHECK(visible(168) && play_worm()==1);
            int x,y;
            CHECK(find_destination(action-RIDE,&x,&y,play_pan));
            CHECK(play_choose_destination(x,y)==1);
        } else {
            CHECK(open_map(action-FLY)==1);
        }
        if (action<RIDE) CHECK(play_fly()==1);
        for (int n=0;play_in_flight() && n<210;++n) {
            CHECK(play_flight_step()>=0);
            /* Continue (ADh or AEh), 1D2E2 into 197CF or 14ABE. */
            if (play_flight_remark())
                CHECK(call_near(NEAR_CLOSE_MENU,1)==1);
        }
        CHECK(!play_in_flight() && !event_clip_running());
        if (action<EXPLORE)
            CHECK(world.site==action-(action>=RIDE ? RIDE : FLY));
    } else if (action>=TALK) {
        unsigned command=120u+action-TALK;
        if (action==CHIEF && !visible(command)) command=143;
        CHECK(visible(command));
        last_talk=command;
        CHECK(play_speak(actor_from_command(command))==1);
    } else if (action<FOLLOW) {
        CHECK(world.mode!=128 || actors_exit(action));
        unsigned pending=world.pending_shipment;
        CHECK(play_move(action)==1);
        if (pending && !world.pending_shipment && world.site==1 && world.room==8) {
            static uint8_t frame[64000];
            unsigned colors[256];
            CHECK(shipment_advance(5000,0,0,frame,colors,NULL)==0);
            CHECK(play_shipment_reaction()==1);
        }
    } else if (action==FOLLOW) {
        CHECK((actor_mode() || play_speaking()) && (visible(145) || visible(146)));
        CHECK(play_follow()==1);
    } else if (action==REPORT) {
        CHECK(visible(77) && play_troop_command(77)==1);
    } else if (action==NEXT) {
        CHECK(play_reporting() && play_contact(world.troop_id)==1);
    } else if (action==INSPECT_MODULES) {
        CHECK(visible(78) && play_troop_command(78)==1);
        CHECK(modules_in_use() && play_equipment(8)==1);
    } else if (action>=HARVESTER && action<=ATOMICS) {
        CHECK(visible(78) && play_troop_command(78)==1);
        unsigned item=action-HARVESTER;
        CHECK(world.troop_id && world.troop_id<=67);
        const Troop *chief=&world.troops[world.troop_id-1];
        unsigned gear=chief->gear;
        CHECK(play_equipment(item)==1 && play_equipment(8)==1);
        CHECK((chief->gear^gear)==(128u>>item));
    } else if (action==SHIP) {
        /* Wait in the communications room until a demand arrives. */
        for (int n=0;n<115 && !(world.shipment_flags&16);++n) CHECK(step(PHASES+1));
        CHECK(world.shipment_flags&16);
        /* Read through any newer warnings to the Emperor's demand. */
        for (int n=0;n<10 && !(world.shipment_flags&32);++n) CHECK(step(READ));
        /* 1218A returns Duncan to his office when Paul comes home.
           Agree the quantity there, then take him to the transmitter. */
        int office=world.actors[3].room==4;
        if (office) CHECK(step(EAST) && step(NORTH));
        CHECK(step(DUNCAN));
        CHECK(world.pending_shipment && world.selected_shipment);
        unsigned expected=world.spice_stockpile-world.selected_shipment;
        unsigned displaced=office && world.companions[1]!=255 ? world.companions[0] : 255;
        if (office) {
            CHECK(step(FOLLOW) && step(SOUTH) && step(WEST));
        } else {
            CHECK(step(EAST) && step(WEST));
        }
        CHECK(world.room==8 && !world.pending_shipment && world.spice_stockpile==expected);
        if (displaced!=255) {
            CHECK(step(EAST) && step(NORTH) && step(TALK+displaced) && step(FOLLOW));
            CHECK(step(SOUTH) && step(WEST));
            CHECK(world.actors[displaced].flags&64);
        }
    } else if (action==READ) {
        CHECK(visible(215) && play_messages(0)==1);
        CHECK(transmission_tick(180,0)==1 && play_read(0)==1);
        CHECK(transmission_tick(335,0)==1 && play_speaking());
    } else if (action==WAIT_OUTSIDE) {
        CHECK(world.mode!=128);
        time_tick(1001);
    } else if (action==EVENING) {
        CHECK(visible(165));
        time_wait_evening();
        CHECK(play_room()==1);
    } else if (action==BATTLE) {
        CHECK(visible(154) && world.battle);
        combat_battle();
        CHECK(play_room()==1);
    } else if (action==WAIT) {
        /* Until evening, or at night until morning: 12EFB shows the row
           (0F48 or 0F67) outdoors only. */
        if (game_phase()<11) CHECK(visible(165) && call_near(NEAR_WAIT_UNTIL_EVENING,1)==1);
        else CHECK(visible(166) && call_near(NEAR_WAIT_UNTIL_MORNING,1)==1);
    } else if (action==OVERPOWER) {
        CHECK(visible(156) && play_troop_command(156)==1);
    } else {
        static const unsigned commands[]={150,147,117,118,95,96,93};
        unsigned command=commands[action-RECRUIT];
        if (action==ORDERS && play_reporting()) command=menu[1]==86 ? 86 : 79;
        if (action==RECRUIT && visible(151))
            command=151;
        CHECK(visible(command) && play_troop_command(command)==1);
    }
    for (int n=0;n<64 && play_speaking();++n) {
        if (play_choice_pending()) {
            /* 1241A Accept: 12496 closes 1FFE, then the reply. */
            CHECK(call_near(NEAR_ACCEPT,1)==DISPATCH_ANSWER+1);
            CHECK(play_answer(1)==1);
            if (action==MERCHANT) {
                /* Read both pages of the sale receipt before leaving. */
                CHECK(world.smuggler_debt && !world.trade_price);
                CHECK(play_speaking() && session.phrase==0x8cd);
                CHECK(play_speak(speaker)==1 && session.phrase==0x8cd);
                /* The merchant offers again; the player leaves by the
                   conversation's last row (148, 1D2E2), as window_campaign does. */
                CHECK(play_speak(speaker)==1 && play_speaking() && visible(148));
                /* 197CF; 1980C's return to the room is the window's
                   change_scene(PALACE), whose redraw is play_room. */
                CHECK(call_near(NEAR_CLOSE_MENU,1)==DISPATCH_CLOSE_CONVERSATION && play_room()==1);
            }
        } else {
            CHECK(play_speak(speaker)==1);
        }
    }
    if (action==READ && transmission_busy()) CHECK(transmission_tick(263,0)==1);
    CHECK(!play_speaking() && !session.defeat);
    return 1;
}

#ifdef DUNE_CAMPAIGN_TRACE
int trace_action(unsigned action);
int trace_start(void);
#endif

static int journey(unsigned expected, const int *steps, size_t count)
{
    for (size_t n=0;n<count;++n) {
        if (!step(steps[n])) {
            fprintf(stderr,"step %zu (%d) on route to stage %u\n",n,steps[n],expected);
            return 0;
        }
#ifdef DUNE_CAMPAIGN_TRACE
        CHECK(trace_action(steps[n]));
#endif
    }
    CHECK(expected==ANY_STAGE || world.stage==expected);
    return 1;
}

#define ROUTE(stage,...) do { static const int actions[]={__VA_ARGS__}; \
    CHECK(journey(stage,actions,sizeof actions/sizeof actions[0])); } while (0)

static int campaign(int sunset_only)
{
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42) && state_init() && text_init());
#ifdef DUNE_CAMPAIGN_TRACE
    CHECK(trace_start());
#endif
    play_new();
    CHECK(scene_open(PALACE));
    /* 10EA6: the mirror's 20C2, its exit menu 20B6 through 10E3E and
       Cancel, and the viewport press 19430 back to the room. */
    CHECK(room() && call_near(NEAR_OPEN_MIRROR,1)==1 && mirror_open());
    CHECK(get_active_menu_table()==MENU_MIRROR && menu[0]==186 && menu[4]==157);
    CHECK(call_near(NEAR_ROW(3),1)==DISPATCH_REDRAW && get_active_menu_table()==MENU_EXIT);
    CHECK(menu[0]==184 && menu[1]==185 && call_near(NEAR_ROW(1),1)==1);
    CHECK(get_active_menu_table()==MENU_MIRROR && menu[3]==187);
    CHECK(call_near(NEAR_ROW(0),1)==DISPATCH_RESTART && call_near(NEAR_ROW(1),1)==DISPATCH_LOAD_MENU);
    CHECK(call_near(NEAR_VIEW_PRESS,1)==DISPATCH_ENTER_LOCATION && play_room()==1);
    CHECK(idle_start());
#include "journey.inc"
    CHECK(room());
    return 1;
}

int main(int argc,char **argv)
{
    int result=campaign(argc==2 && !strcmp(argv[1],"--sunset"));
    scene_close();
    text_close();
    game_shutdown();
    archive_close();
    return result ? 0 : 1;
}

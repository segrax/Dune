#include "archive.h"
#include "actors.h"
#include "effects.h"
#include "harvester.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "game.h"
#include "flight.h"
#include "picker.h"
#include "room.h"
#include "hud.h"
#include "dispatch.h"
#include "map.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "timegame.h"
#include "travel.h"
#include "portrait.h"
#include "speech.h"
#include "mixer.h"
#include <stdlib.h>
#include "play.h"
#include "text.h"
#include <stdio.h>
#include <string.h>
#include "troops.h"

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
static int dump;
static void capture(const char *name)
{
    if (!dump) return;
    char path[120];
    sprintf(path,"build/%s.ppm",name);
    FILE *out=fopen(path,"wb");
    if (!out) return;
    fprintf(out,"P6\n320 200\n255\n");
    for (int i=0;i<64000;++i) {
        unsigned c=palette[page[i]];
        fputc(c>>16,out);
        fputc(c>>8,out);
        fputc(c,out);
    }
    fclose(out);
}

static int advance(void)
{
    for (int i=0; i<20 && play_speaking(); ++i)
        if (play_speak(speaker)!=1) return 0;
    return actor_mode() || room_mode();
}

static uint64_t clock_ms;
static int poll_flight(unsigned elapsed)
{
    clock_ms+=elapsed;
    runtime.ticks=(uint32_t)(clock_ms/5);
    return session.flight_updates ? update_flight_view() : play_flight_tick(elapsed);
}

#define CHECK(x) do { if (!(x)) {printf("Failed line %d %s flight=%d room=%d site=%d phase=%d\n", __LINE__,#x,world.flight,world.room,world.site,world.stage);exit(1);} } while(0)

/* Advance the same clock as the window without sleeping between frames. */
static int timed_flight(int site)
{
    int x,y;
    CHECK(play_destination()==1 && find_destination(site,&x,&y,play_pan));
    CHECK(play_choose_destination(x,y)==1 && play_in_flight() && !session.aircraft_animation);
    uint16_t start=world.longitude;
    Site *origin=site_at(world.last_site);
    CHECK(origin && origin->equipment[1]);
    unsigned stock=origin->equipment[1];
    session.last_flight_step=0x7345;
    static uint8_t before[320*152];
    clock_ms=65536*5-3300; /* Clock wraps as the last pose ends. */
    if (site==13) capture("launch");
    for (unsigned i=1;i<=32;++i) {
        CHECK(!poll_flight(100) && !session.flight_progress);
        CHECK(world.longitude==start && origin->equipment[1]==stock);
        if (site==13 && i==14) capture("unfold");
        if (site==13 && i==25) capture("lift");
    }
    CHECK(!poll_flight(100) && session.flight_progress==1);
    CHECK(origin->equipment[1]+1u==stock && session.last_flight_step==0);
    if (site==13) capture("cruise");
    memcpy(before,page,sizeof before);
    CHECK(!poll_flight(79) && !memcmp(before,page,sizeof before));
    CHECK(!poll_flight(1) && memcmp(before,page,sizeof before));
    CHECK(!poll_flight(3759) && session.flight_progress==1);
    CHECK(!poll_flight(1) && session.flight_progress==2);
    CHECK(origin->equipment[1]+1u==stock);
    if (site==13) capture("cruise2");
    int approach=0;
    for (unsigned ms=7220;ms<180000;ms+=80) {
        int result=poll_flight(80);
        if (result) {
            printf("Flight to %d took %u ms including %d approach frames\n",site,ms,approach);
            return result==1 && world.site==site && approach>=130 && ms>=84000;
        }
        if (!world.flight) {
            ++approach;
            if (approach==1) {
                /* A stalled HNM poll starts one fresh 16-tick interval. */
                CHECK(!poll_flight(403));
                memcpy(before,page,sizeof before);
                CHECK(!poll_flight(74) && !memcmp(before,page,sizeof before));
            }
            CHECK(menu[0]==152 && !play_destination() && !play_flight_command(88));
            CHECK(!play_skip_flight() && play_in_flight());
            if (site==13 && approach%20==0) {
                char file[40];
                sprintf(file,"approach-%d",approach);
                capture(file);
            }
        }
    }
    return 0;
}

/* The 768-tick movement crosses a 90 ms worm frame. Passing longitude
   3002h must leave the throne-room trigger and room history untouched. */
static int timed_ride(void)
{
    int dx=reciprocal[1];
    world.longitude=(uint16_t)(0x3002-2*dx);
    world.mode=world.site=255;
    world.stage=80;
    world.last_room=5;
    world.previous_room=6;
    world.last_site=(uint16_t)site_offset(&world.sites[0]);
    Site *target=&world.sites[12];
    target->longitude=(uint16_t)(0x3002+30*dx);
    target->latitude=-1;
    target->tile=65535;
    target->flags&=127;
    Actor *actor=&world.actors[4];
    actor->room=world.room;
    actor->type=world.type;
    actor->mode=actor->site=255;
    actor->flags|=0x40;
    world.companions[0]=4;
    world.followers=16;
    session_tail.flight_film=1; /* 142AA */
    session.cockpit_picker=0;
    CHECK(travel_ride(13) && play_launch()==1 && flight_frame_ms()==90);
    CHECK(session.flight_progress==1 && world.longitude==0x3002-dx && world.bearing==64);
    clock_ms=0;
    CHECK(!poll_flight(3839) && session.flight_progress==1);
    CHECK(!poll_flight(1) && session.flight_progress==2);
    CHECK(world.longitude==0x3002 && world.stage==80 && world.bearing==64);
    CHECK(actor->room==2 && actor->type==48 && actor->mode==255 && actor->site==255);
    CHECK(world.last_room==5 && world.previous_room==6);
    play_reset();
    return 1;
}

static int fly(int site)
{
    if (!open_map(site) || !play_fly()) return 0;
    CHECK(session.flight_progress==1 && !session.aircraft_animation); /* 150DB skips 14564 */
    for (int i=0; i<201; ++i) {
        int result=play_flight_step();
        if (result) {
            printf("site %d reached after %d steps\n",site,i+1);
            return result==1 && i<199 && world.site==site;
        }
    }
    return 0;
}

/* 1450E's loop on the desert course, through the PlayWaits a window
   gives it: the label is shown for 20 ticks and hidden for 10, nine
   times, then the voice holds it, then 14745 rewinds the panel. */
static unsigned waited, label_errors, spoken;
static int voice_on(void)
{
    return waited<300;
}
static void speak(unsigned id)
{
    spoken=id;
}
static void count_tick(void)
{
    time_interrupt(1,1);
    ++waited;
    int shown=memchr(page+39*320+85,254,152)!=NULL;
    if (waited<=300 && shown!=(waited>270 || (waited-1)%30<20)) ++label_errors;
}
static int takeoff(void)
{
    static const PlayWaits counted={count_tick,speak,voice_on};
    actors_relocate(0x2001,0x180);
    CHECK(play_room() && travel_available());
    CHECK(play_destination()==1 && destination_open() && world.flight==4);
    CHECK(play_pan(0)==1 && play_pan(4)==1 && flight_pick(161,89)==1);
    CHECK(world.panel_frame==10); /* 11877, full panel before 14745 */
    play_set_waits(&counted);
    int status=play_choose_destination(90,120);
    play_set_waits(NULL);
    CHECK(status==1 && spoken==0x2bb && !label_errors);
    CHECK(waited==300+10*8 && !world.panel_frame);
    CHECK(play_destination_voice()==0x2bb && world.exploration && !destination_open());
    play_reset();
    return 1;
}

/* 140D5 checks event 7 before clearing either party slot. Jessica gives
   her departure line while Gurney continues to the new location. */
static int departure(void)
{
    actors_relocate(0x2001,0x180);
    world.ticks=12;
    for (unsigned i=0;i<2;++i) {
        unsigned id=i ? 4 : 1;
        Actor *actor=&world.actors[id];
        actor->room=world.room;
        actor->type=world.type;
        actor->mode=world.mode;
        actor->site=world.site;
        actor->flags|=0x40;
        actor->joined=5;
        world.followers|=(uint16_t)(1u<<id);
        world.companions[i]=(uint8_t)id;
    }
    actors_refresh();
    world.flight_panel_lock=1;
    /* 1474B: 140D5's farewell (13520, 193DF) is up over the launch. */
    int x,y;
    CHECK(play_room() && play_destination()==1 && find_destination(13,&x,&y,play_pan));
    CHECK(play_choose_destination(x,y)==1 && play_in_flight());
    CHECK(play_farewell() && speaker==1 && get_active_menu_table()==MENU_CONVERSATION &&
          session.phrase_shown && !play_flight_remark());
    CHECK(!world.event && !world.flight_panel_lock && session.phrase==(0x800|107));
    CHECK(world.followers==16 && world.companions[0]==4 && world.companions[1]==255);
    CHECK(world.actors[1].site==1 && !(world.actors[1].flags&0x40) &&
          world.actors[1].left==12 && world.actors[4].mode==world.mode);
    CHECK(world.sites[0].equipment[1]==1 && !session.flight_progress);
    /* 14795 runs the launch without reading input; 12EB2 then closes
       1F7E through 197CF and the flight starts. */
    for (int i=0;i<40 && play_farewell();++i) CHECK(poll_flight(100)>=0);
    CHECK(!play_farewell() && speaker<0 && get_active_menu_table()==MENU_ROOM &&
          !session.phrase_shown && session.flight_progress);
    CHECK(play_in_flight() && travel_destination()==13);
    DialogueLine line;
    CHECK(!travel_take_departure(&line));
    CHECK(travel_redirect(13,0) && !travel_take_departure(&line));
    /* An undiscovered site lies directly ahead on a short eastward leg.
       Skip bypasses it. The next displayed step must turn towards it. */
    world.longitude=world.mode=0;
    world.sites[12].longitude=10*reciprocal[0];
    world.sites[12].latitude=0;
    world.sites[12].tile=0x62fc+10;
    world.sites[10]=(Site){.region=1,.longitude=4*reciprocal[0],.tile=0x62fc+4,.flags=128};
    uint8_t saved=map_origin[4];
    map_origin[4]|=64;
    CHECK(!travel_skip_step(&line) && travel_destination()==13 && world.sites[10].flags==128);
    CHECK(travel_step(&line)==2 && world.event==3 && line.actor==4);
    CHECK(travel_destination()==11 && !world.sites[10].flags && world.latitude_fraction==128);
    map_origin[4]=saved;
    play_reset();
    return 1;
}

static int exhaustion(void)
{
    DialogueLine line;
    CHECK(!strcmp(resource_name(34),"SUN.HSQ"));
    CHECK(!strcmp(movie_name(11),"DEAD3.HNM") && movie_ticks(11)==10);
    actors_relocate(world.sites[0].type*256u+1,0x180);
    CHECK(travel_walk(2,&line)==1 && world.mode!=128);
    CHECK(!travel_exhaustion() && !session.journey_count);
    for (unsigned i=1;i<=68;++i) {
        CHECK(travel_walk(2,&line)==1 && world.mode!=128);
        CHECK(session.journey_count==(128+i));
        unsigned ticks=travel_exhaustion();
        CHECK(!travel_exhaustion() && session.journey_count==i);
        if (i==20 || i==36 || i==52 || i==68) {
            CHECK(ticks==256*(i-4)/16 && travel_rescue_due()==(i==68));
        } else CHECK(!ticks);
    }
    CHECK(world.desert_exposure==20);
    uint16_t before=world.ticks;
    CHECK(travel_rescue(&line)==1 && world.ticks==before+5);
    CHECK(!session.journey_count && !world.desert_exposure);
    CHECK(world.mode==128 && world.site==1 && world.room==10);
    CHECK(world.previous_room==1 && world.last_room==10 && world.location==world.last_site);
    CHECK(world.desert_rescue || session.reaction);
    return 0;
}

static void nearby_sites(void)
{
    world.sites[0]=(Site){.region=1,.longitude=256,.type=40};
    world.sites[1]=(Site){.region=1,.longitude=0,.flags=128};
    world.sites[2]=(Site){.region=1,.longitude=65024,.latitude=3};
    world.sites[3]=(Site){.region=255,.name=255};
    world.sites[4]=(Site){.region=1,.longitude=0};
}

/* Emit the inputs and native results for tools/check_travel.py. */
static int dos_cases(void)
{
    for (unsigned i=0;i<256;++i) {
        for (unsigned speaking=0;speaking<2;++speaking) {
            session.journey_count=(uint8_t)i;
            session.reaction=(uint8_t)speaking;
            unsigned delay=travel_exhaustion();
            printf("sun %u %u %u %u %d\n",i,speaking,session.journey_count,
                   delay,delay && travel_rescue_due());
        }
    }
    for (unsigned id=1;id<=70;++id) {
        DialogueLine reaction;
        world.last_site=(uint16_t)site_offset(&world.sites[id-1]);
        if (travel_rescue(&reaction)!=1) return 1;
        printf("rescue %u %u %u %u %u %u\n",id,world.sites[id-1].type,
               world.room,world.type,world.mode,world.site);
    }
    CHECK(state_init());
    play_new();
    world.flight=1;
    world.exploration=1;
    world.travel_destination=(uint16_t)site_offset(&world.sites[0]);
    world.sites[0].tile=65535;
    world.companions[0]=world.companions[1]=255;
    static const int rows[]={-95,-78,-77,-1,0,1,77,78,95};
    for (unsigned i=0;i<sizeof rows/sizeof *rows;++i) {
        int row=rows[i];
        for (unsigned angle=0;angle<256;++angle) {
            uint16_t x=(uint16_t)(65472+angle*257);
            uint8_t fraction=(uint8_t)(angle*13);
            world.longitude=x;
            world.mode=(uint8_t)row;
            world.bearing=(uint8_t)angle;
            world.latitude_fraction=fraction;
            session.flight_progress=session.danger_timer=0;
            if (!travel_launch_step()) return 1;
            printf("move %u %d %u %u %u %u %d %u %u\n",
                   x,row,angle,fraction,reciprocal[abs(row)],world.longitude,
                   (int8_t)world.mode,world.bearing,world.latitude_fraction);
        }
    }
    /* At the same coordinates as the target, 151FB sets carry and
       returns without changing the heading. 15206 still moves. */
    world.exploration=world.manual_heading=0;
    world.sites[0].longitude=0x3002;
    world.sites[0].latitude=-3;
    for (unsigned angle=0;angle<256;++angle) {
        world.longitude=world.sites[0].longitude;
        world.mode=253;
        world.site=255;
        world.bearing=(uint8_t)angle;
        world.latitude_fraction=128;
        session.flight_progress=0;
        if (!travel_launch_step()) return 1;
        printf("coincident %u %d %u %u %u %u %d %u %u\n",
               0x3002,-3,angle,128,reciprocal[3],world.longitude,
               (int8_t)world.mode,world.bearing,world.latitude_fraction);
    }
    nearby_sites();
    for (unsigned i=0;i<256;++i) {
        world.longitude=(uint16_t)(64768+7*i);
        world.mode=(uint8_t)((int)(i%11)-5);
        printf("nearest %u %d %d\n",world.longitude,(int8_t)world.mode,travel_nearest());
    }
    for (unsigned flags=0;flags<4;++flags) {
        for (unsigned slot=0;slot<2;++slot) {
            for (unsigned ticks=5;ticks<9;++ticks) {
                Actor *actor=&world.actors[1];
                actor->flags=(uint8_t)((flags&1)*2+(flags>>1)*64);
                actor->joined=5;
                actor->left=0;
                world.ticks=(uint16_t)ticks;
                world.followers=18;
                world.companions[slot]=1;
                world.companions[slot^1]=4;
                ui.companion_timer[0]=ui.companion_timer[1]=16;
                printf("party %u %u %u ",actor->flags,slot,ticks);
                actors_dismiss_temporary(1);
                printf("%u %u %u %u %u %u %u\n",actor->flags,actor->left,
                       world.followers,world.companions[0],world.companions[1],
                       ui.companion_timer[0],ui.companion_timer[1]);
            }
        }
    }
    return 0;
}

/* Exercise the real site table against mixed work orders, including
   unassigned gear, non-miners and more workers than machines. */
static int exterior_cases(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    uint32_t bytes=(uint32_t)world_map_size;
    fwrite(&bytes,4,1,stdout);
    fwrite(world_map,1,bytes,stdout);
    fwrite(latitude,1,sizeof latitude,stdout);
    for (int id=0;id<70;++id) {
        Site *site=&world.sites[id];
        site->first_troop=1;
        for (int j=0;j<7;++j) site->equipment[j]=(uint8_t)((id+j)%5);
    }
    fwrite(world.sites,sizeof(Site),70,stdout);
    for (unsigned job=0;job<4;++job) {
        for (unsigned i=0;i<4;++i) {
            Troop *t=&world.troops[i];
            t->next=(uint8_t)((i+2)%5);
            t->gear=(uint8_t)(i==3 ? 64 : 128|(64>>i));
            t->task=(uint8_t)(i<job ? 0 : (i==1 ? 128 : 1));
        }
        fwrite(world.troops,sizeof(Troop),4,stdout);
        for (int id=0;id<70;++id) {
            Site *site=&world.sites[id];
            world.last_site=(uint16_t)site_offset(site);
            world.mode=(uint8_t)site->latitude;
            for (int dx=-4;dx<=5;++dx) {
                world.longitude=(uint16_t)(site->longitude+dx);
                for (world.site=0;world.site<6;++world.site) {
                    memset(session.available_equipment,255,7);
                    session_tail.flight_film=2;
                    runtime.films=(FlightFilms){(uint16_t)world.site,0xffff};
                    travel_harvesters();
                    putchar(session.working_harvesters);
                    putchar(session.total_harvesters);
                    putchar(world.harvester_visible);
                    putchar(effect_exterior());
                    fwrite(session.available_equipment,1,7,stdout);
                    fwrite(&ui.landmark,1,sizeof ui.landmark,stdout);
                    fwrite(&runtime.films,sizeof runtime.films,1,stdout);
                }
            }
        }
    }
    return ferror(stdout)!=0;
}

int main(int argc, char **argv)
{
    dump=argc>1 && !strcmp(argv[1],"--dump");
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init() && text_init());
    play_new();
    if (argc>1 && !strcmp(argv[1],"--dos")) return dos_cases();
    if (argc>1 && !strcmp(argv[1],"--exterior")) return exterior_cases();
    CHECK(!exhaustion());
    CHECK(state_init());
    play_new();
    CHECK(departure());
    CHECK(state_init());
    play_new();
    CHECK(takeoff());
    CHECK(state_init());
    play_new();
    CHECK(timed_ride());
    CHECK(state_init());
    play_new();
    CHECK(travel_bearing(0,0,0,-1)==0 && travel_bearing(100,0,101,0)==64);
    CHECK(travel_bearing(0,0,0,1)==128 && travel_bearing(0,0,65535,0)==192);
    CHECK(scene_open(PALACE) && menu[2]==120);
    capture("palace");
    /* 118EE on the panel's centre, then 2012's Cancel (D2E2 -> 119FC). */
    CHECK(call_near(NEAR_OPEN_PLAN,1)==DISPATCH_REDRAW && room_mode() &&
          play_input_record()==INPUT_PLAN && get_active_menu_table()==MENU_GEAR && menu[0]==161);
    capture("plan");
    CHECK(call_near(NEAR_CLOSE_MENU,1) && play_input_record()==INPUT_IDLE &&
          get_active_menu_table()==MENU_ROOM);
    CHECK(play_room());
    play_options();
    capture("mixer");
    CHECK(play_room());
    CHECK(play_speak(0)==1 && play_speaking());
    capture("leto");
    CHECK(play_speak(0)==1 && play_speak(0)==1 && play_speak(0)==1);
    /* 194C0: Leto's lines are spent, so close_menu runs 197CF, which
       clears 1C06 and 479E and goes back to the room. */
    CHECK(room_mode() && !session.phrase_shown && !ui.viewport.flags);
    CHECK(play_exits()==7 && !play_move(3) && room_mode());
    CHECK(play_move(2)==1 && world.room==4 && room_mode() && speaker==-1);
    CHECK(play_speak(1)==1 && play_speaking());
    capture("jessica");
    CHECK(play_room());
    CHECK(play_move(2)==1 && world.room==7);
    CHECK(play_move(2)==1 && world.room==2);
    CHECK(play_move(2)==1 && world.room==1 && travel_available());
    /* 19285 picks the aircraft only in the rectangle at 472D,
       X in [ax+1,ax+78] and Y in [ay,ay+59]. */
    CHECK(session.aircraft_x==214 && session.aircraft_y==81);
    CHECK(play_aircraft(215,81) && play_aircraft(292,140));
    CHECK(!play_aircraft(214,81) && !play_aircraft(215,80) &&
          !play_aircraft(293,140) && !play_aircraft(292,141));
    CHECK(!play_aircraft(-1,80) && !play_aircraft(215,152) && !play_aircraft(0,0));
    /* The wing drawn right of the cockpit is not part of it. */
    int wing=0;
    for (int y=64;y<113;++y) for (int x=293;x<320;++x)
        if (play_aircraft(x,y)) ++wing;
    CHECK(!wing);
    CHECK(play_destination()==1 && destination_open() && world.flight==4);
    CHECK(menu[0]==163 && !menu[1] && !menu[2] && !menu[3] && !menu[4]);
    CHECK(!play_destination_tick(119) && !memchr(page+39*320+85,97,152));
    CHECK(play_destination_tick(1) && memchr(page+39*320+85,97,152));
    CHECK(play_destination_tick(5880));
    capture("destination");
    CHECK(memchr(page+39*320+85,97,152) && palette[97]==0xd76d61);
    CHECK(palette[12]==0xe30000 && palette[11]==0xb20000);
    CHECK(!memchr(page+45*320,254,88*320));
    uint8_t original[320*10];
    memcpy(original,page+79*320,sizeof original);
    CHECK(play_destination_tick(1500) && memcmp(original,page+79*320,sizeof original));
    CHECK(play_destination_tick(1500) && !memcmp(original,page+79*320,sizeof original));
    CHECK(!play_choose_destination(161,89) && !play_choose_destination(16,16));
    CHECK(flight_pick(161,89)==1 && !play_fly());
    CHECK(world.flight==4 && travel_available());
    play_destination_hover(161,89);
    CHECK(memchr(page+39*320+85,254,152));
    capture("destination-site");
    play_destination_hover(90,120);
    capture("destination-desert");
    play_destination_hover(-1,-1);
    CHECK(!memchr(page+39*320+85,97,152));
    CHECK(play_destination_tick(120) && memchr(page+39*320+85,97,152));
    CHECK(play_pan(0)==1 && flight_pick(161,101)==1);
    CHECK(play_pan(4)==1 && flight_pick(161,89)==1 && world.flight==4);
    CHECK(play_room() && travel_available());
    CHECK(play_destination()==1 && !play_aircraft(215,81) && play_room());
    capture("exterior");
    CHECK(play_move(2)==1 && world.mode!=128 && world.site==1);
    CHECK(!play_aircraft(215,81) && room_pick(215,81)==-1);
    capture("walk");
    CHECK(play_move(0)==1 && world.mode==128 && world.site==1 && travel_available());
    allocate_digital_buffer();
    CHECK(mixer_has_voice() && !test_voice_active());
    CHECK(narrator_voice(0x2d1) && is_voice_active());
    CHECK(speech_state.recording_size==0x1a+6+43090+1 && speech_state.voc);
    CHECK(speech_state.block[0].offset==0x1a && speech_state.block[1].state==1);
    stop_digital_output();
    CHECK(timed_flight(13));
    CHECK(play_aircraft(162,65));
    capture("sietch");
    CHECK(play_move(0)==1 && world.room==2);
    CHECK(!play_aircraft(162,65));
    capture("gurneyroom");
    unsigned seen=0;
    for (int y=0;y<152;++y) for (int x=0;x<320;++x) {
        int actor=room_pick(x,y);
        if (actor>=0 && actor<16) seen|=1u<<actor;
    }
    CHECK((seen&0x4010)==0x4010);
    static unsigned cursor[64000];
    hud_cursor(cursor,0,0,0);
    CHECK(!cursor[0] && cursor[321]==0xffffff);
    for (unsigned id=0;id<6;++id) hud_cursor(cursor,319,199,id);
    CHECK(menu[2]==124 && menu[3]==134);
    CHECK(play_speak(4)==1 && world.stage==1 && advance() && room_mode());
    /* 193AA: clicking Gurney again brings his rows back. */
    CHECK(play_speak(4)==1);
    capture("gurney");
    /* 1982B inserts the icon when the conversation closes. */
    CHECK(play_follow()==1 && world.companions[0]==255);
    CHECK(advance() && play_room() && world.companions[0]==4);
    CHECK(play_speak(14)==1 && advance() && room_mode() && play_speak(14)==1);
    capture("recruit");
    static uint8_t recruit[320*135];
    memcpy(recruit,page,sizeof recruit);
    CHECK(play_troop_command(150)==1 && speaker==15 && advance() && actor_mode());
    capture("chief");
    /* The chief shares the troop's portrait; only its mouth (rows 70-73),
       which was moving on the troop's line, differs. */
    CHECK(!memcmp(recruit,page,320*70) && !memcmp(recruit+320*74,page+320*74,320*61));
    CHECK(menu[1]==147 && menu[2]==149 && menu[3]==148 && !menu[4]);
    CHECK(play_troop_command(147)==1 && play_reporting() && ui.selected_troop==1);
    CHECK(menu[1]==86 && menu[4]==82);
    CHECK(play_troop_command(86)==1 && orders_menu_open());
    /* 18CCD. Replies stay in the chief panel. Both the first frame and
       a later mouth update must leave the map to its right intact. */
    static uint8_t report_map[320*152];
    memcpy(report_map,page,sizeof report_map);
    CHECK(play_troop_command(117)==1 && play_speaking() && play_reporting());
    for (int frame=0;frame<2;++frame) {
        if (frame) {
            time_callbacks_tick(32); /* 160 ms of CE7A */
            map_chief_step(page,palette);
        }
        for (int y=0;y<152;++y)
            CHECK(!memcmp(report_map+320*y+234,page+320*y+234,86));
    }
    CHECK(advance());
    CHECK(world.troops[0].task==TROOP_MINING);
    CHECK(play_room() && play_move(2)==1 && world.room==1);
    CHECK(timed_flight(1));
    capture("companions");
    CHECK(world.actors[4].room==1 && world.actors[4].site==1);
    CHECK(world.sites[0].equipment[1]==1 && world.sites[12].equipment[1]==0);
    const char *path="build/route-test.tmp";
    FILE *file=fopen(path,"wbx");
    CHECK(file);
    fclose(file);
    CHECK(state_save(path));
    CHECK(state_init() && state_load(path));
    CHECK(!remove(path));
    CHECK(play_room() && world.site==1 && world.room==1 && world.stage==1);
    CHECK(world.companions[0]==4 && world.troops[0].task==TROOP_MINING && (*state_address(0xab88))==0xa0);
    CHECK(open_map(13) && world.current_view==255 && play_contact(0)==0);
    CHECK(play_overlay(0) && play_overlay(1) && play_overlay(0));
    /* Before telepathy, Paul cannot select a distant marker. Once it
       unlocks, the same marker opens a report with no order commands. */
    unsigned saved_range=world.telepathy_range;
    world.telepathy_range=2;
    CHECK(!map_troop_in_range(1));
    int marker_x=-1,marker_y=-1;
    for (int y=4;y<148 && marker_x<0;++y) for (int x=4;x<316;++x)
        if (map_troop_at(x,y)==1) { marker_x=x; marker_y=y; break; }
    CHECK(marker_x>=0);
    world.telepathy_range=0;
    CHECK(!play_marker(marker_x,marker_y));
    world.telepathy_range=2;
    CHECK(play_marker(marker_x,marker_y)==1 && play_reporting() && world.out_of_range==255);
    CHECK(menu[0]==81 && menu[1]==82 && !menu[2] && !menu[3] && !menu[4]);
    /* A distant ring holds sprite 133 for two callbacks. Its next
       sprite changes without damaging the chief or the command panel. */
    static uint8_t first_report[320*200];
    memcpy(first_report,page,sizeof first_report);
    for (int pass=0;pass<3;++pass) {
        time_callbacks_tick(15); /* 1D9D2 calls 16B34 behind the report */
        CHECK(map_report_tick(page,75));
    }
    CHECK(memcmp(first_report,page,320*152) && !memcmp(first_report+320*152,page+320*152,320*48));
    int panel_y=page[5*320+5]==245 ? 5 : 80;
    for (int y=panel_y;y<panel_y+67;++y)
        CHECK(!memcmp(first_report+320*y+5,page+320*y+5,227));
    CHECK(play_room() && !world.out_of_range);
    world.telepathy_range=(uint16_t)saved_range;
    CHECK(play_room() && !(world.current_view&128) && fly(13) && !(world.current_view&128));
    CHECK(open_map(13) && play_contact(0)==1 && speaker==15 && actor_mode());
    CHECK(!play_exits() && !play_move(0) && actor_mode() && speaker==15);
    capture("report");
    CHECK(play_reporting() && menu[0]==77 && menu[1]==79 && menu[4]==83);
    CHECK(menu[2]==(78|0x4000) && menu[3]==(80|0x4000));
    CHECK(play_report_animating() && !play_equipment_tick(480) && !play_report_animating());
    CHECK(play_troop_command(77)==1 && actor_mode());
    CHECK((*state_address(0x11ed))==world.sites[12].region && (*state_address(0x11ef))==world.sites[12].name+12);
    capture("details");
    CHECK(advance() && menu[0]==77);
    CHECK(play_troop_command(78)==1 && session.inventory_open);
    CHECK(menu[0]==161 && !menu[1] && !menu[2] && !menu[3] && !menu[4]);
    CHECK(play_equipment(8)==1 && !session.inventory_open && actor_mode());
    CHECK(play_room() && world.site==13);
    /* Idle map and results screens share the ordinary phase clock. */
    CHECK(open_map(1) && play_overlay(0));
    unsigned clock=game_time();
    CHECK(play_strategy_tick(session.phase_remaining)>=0 && game_time()==clock);
    CHECK(play_strategy_tick(1)==1 && game_time()==clock+1);
    CHECK(play_map_screen() && selected_site==1 && world.site==13);
    CHECK(open_globe_screen(0)==1 && world.current_view==255);
    CHECK(play_strategy_tick(session.phase_remaining+1)==1 && (globe_open() && !globe_results_shown()));
    CHECK(select_globe_results(1)==1);
    CHECK(play_strategy_tick(session.phase_remaining+1)==1 && globe_results_shown());
    CHECK(game_time()==clock+3 && play_room() && !(world.current_view&128));
    nearby_sites();
    world.mode=0;
    world.longitude=65535;
    CHECK(travel_nearest()==1);
    world.mode=3;
    world.longitude=65024;
    CHECK(travel_nearest()==3);
    play_reset();
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

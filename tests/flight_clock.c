#include "actors.h"
#include "archive.h"
#include "flight.h"
#include "game.h"
#include "init.h"
#include "play.h"
#include "picker.h"
#include "state.h"
#include "text.h"
#include "travel.h"
#include <stdio.h>
#include <string.h>

static uint64_t clock_ms;
static int poll_flight(unsigned elapsed)
{
    clock_ms+=elapsed;
    runtime.ticks=(uint32_t)(clock_ms/5);
    return session.flight_updates ? update_flight_view() : play_flight_tick(elapsed);
}

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"Flight clock line %d: %s, progress %u, terrain %u\n", \
            __LINE__,#expr,session.flight_progress,travel_ahead().terrain); \
    return 0; \
} } while (0)

/* At 14F24 the movie advances before the movement timer is tested.
   Flying from Arrakeen to Carthag-Tuek, the third forecast is high
   terrain. The fifth is low. MNT1 ends between steps three and four,
   so the next 190 images must come from MNT2. */
static int cruise(unsigned interval,unsigned steps,int hide_map)
{
    play_reset();
    CHECK(state_init());
    play_new();
    actors_relocate(0x2001,0x0180);
    int x,y;
    CHECK(play_room() && play_destination()==1 && find_destination(13,&x,&y,play_pan));
    CHECK(play_choose_destination(x,y)==1 && !session.flight_progress);
    clock_ms=65536*5-33*LAUNCH_FRAME_MS;
    CHECK(!poll_flight(33*LAUNCH_FRAME_MS) && session.flight_progress==1);
    CHECK(runtime.films.current==2 && runtime.films.next==2);
    if (hide_map) CHECK(flight_toggle(page,palette));
    unsigned remaining=steps*FLIGHT_STEP_MS;
    while (remaining) {
        unsigned ms=remaining<interval ? remaining : interval;
        CHECK(!poll_flight(ms));
        remaining-=ms;
        if (remaining==(steps-3)*FLIGHT_STEP_MS) {
            CHECK(travel_ahead().terrain>=8);
            CHECK(runtime.films.current==2 && runtime.films.next==3);
        }
        if (remaining==(steps-5)*FLIGHT_STEP_MS)
            CHECK(runtime.films.current==3 && runtime.films.next==5);
    }
    CHECK(world.flight==5 && play_in_flight() && session.flight_progress==steps+1);
    CHECK(travel_ahead().terrain<8);
    if (steps==8) CHECK(runtime.films.current==5 && runtime.films.next==2);
    if (hide_map) CHECK(flight_toggle(page,palette));
    CHECK(!(session.flight_map&128));
    return 1;
}

static int compare(unsigned steps,int hide_map)
{
    static uint8_t expected[320*200];
    unsigned colors[256]={0};
    CHECK(cruise(FLIGHT_FRAME_MS,steps,hide_map));
    /* MNT1 runs 180 frames. MNT2 runs another 190. At its end the
       seventh forecast has returned to low terrain, selecting MNT4.
       Decode sequentially without the renderer's frame directory. */
    Movie reference={0};
    CHECK(movie_open(&reference,steps==5 ? "MNT2.HNM" : "MNT4.HNM",colors));
    unsigned index=steps*FLIGHT_STEP_MS/FLIGHT_FRAME_MS-(steps==5 ? 180 : 370);
    for (unsigned i=0;i<=index;++i)
        CHECK(movie_next(&reference,expected,colors)==1);
    movie_close(&reference);
    for (int i=64*320;i<136*320;++i)
        CHECK(expected[i]==199 || expected[i]==page[i]);
    memcpy(expected,page,sizeof expected);
    memcpy(colors,palette,sizeof colors);
    uint16_t x=world.longitude, fraction=world.latitude_fraction;
    uint8_t y=world.mode;
    CHECK(cruise(20,steps,hide_map));
    CHECK(world.longitude==x && world.mode==y && world.latitude_fraction==fraction);
    CHECK(!memcmp(colors,palette,sizeof colors));
    CHECK(!memcmp(expected+64*320,page+64*320,72*320));
    for (int row=4;row<60;++row)
        CHECK(!memcmp(expected+row*320+204,page+row*320+204,112));
    CHECK(!memcmp(expected,page,sizeof expected));
    return 1;
}

static int resume_between_frames(void)
{
    static uint8_t first[72*320];
    CHECK(cruise(FLIGHT_FRAME_MS,5,0));
    CHECK(!poll_flight(61));
    CHECK(play_destination() && play_continue_flight()==1);
    CHECK(runtime.films.current==2 && runtime.films.next==2);
    memcpy(first,page+64*320,sizeof first);
    /* 61 ms is one millisecond into an IRQ period. The next sixteen
       ticks therefore elapse after 79 ms. */
    CHECK(!poll_flight(FLIGHT_FRAME_MS-2));
    CHECK(!memcmp(first,page+64*320,sizeof first));
    CHECK(!poll_flight(1));
    CHECK(memcmp(first,page+64*320,sizeof first));
    CHECK(!poll_flight(FLIGHT_STEP_MS-61-FLIGHT_FRAME_MS));
    CHECK(session.flight_progress==6);
    CHECK(!poll_flight(1) && session.flight_progress==7);
    return 1;
}

static int exploration_command(unsigned command)
{
    static uint8_t expected[320*200];
    unsigned colors[256]={0};
    CHECK(cruise(FLIGHT_FRAME_MS,5,0));
    CHECK(!poll_flight(61));
    CHECK(flight_toggle(page,palette) && (session.flight_map&128));
    CHECK(travel_redirect(0,world.bearing));
    world.stage=50;
    CHECK((command==172 ? play_back_to_start() : play_towards_nearest())==1);
    CHECK(runtime.films.current==3 && runtime.films.next==(command==172 ? 3 : 5));
    CHECK(!world.exploration && (session.flight_map&128));
    CHECK(command==172 ? world.travel_destination==world.last_site :
          travel_destination()==travel_nearest());
    Movie reference={0};
    CHECK(movie_open(&reference,"MNT2.HNM",colors));
    unsigned index=command==172 ? 0 : 60;
    for (unsigned i=0;i<=index;++i)
        CHECK(movie_next(&reference,expected,colors)==1);
    for (int i=64*320;i<136*320;++i)
        CHECK(expected[i]==199 || expected[i]==page[i]);
    movie_close(&reference);
    memcpy(expected,page,sizeof expected);
    CHECK(!poll_flight(command==172 ? 78 : 18));
    CHECK(!memcmp(expected,page,sizeof expected));
    CHECK(!poll_flight(1));
    CHECK(memcmp(expected+64*320,page+64*320,72*320));
    return 1;
}

/* A stalled event loop must not fast-forward over sightings or skip
   straight into another movie. The first step uses a zero timestamp. */
static int late_poll(void)
{
    play_reset();
    CHECK(state_init());
    play_new();
    actors_relocate(0x2001,0x0180);
    int x,y;
    CHECK(play_room() && play_destination()==1 && find_destination(13,&x,&y,play_pan));
    CHECK(play_choose_destination(x,y)==1 && !session.flight_progress);
    clock_ms=64000*5-33*LAUNCH_FRAME_MS;
    CHECK(!poll_flight(33*LAUNCH_FRAME_MS) && session.flight_progress==1);
    CHECK(!poll_flight(5) && session.flight_progress==2 && session.last_flight_step==64001);
    CHECK(!poll_flight(5*FLIGHT_STEP_MS) && session.flight_progress==3);
    CHECK(session.last_flight_step==(uint16_t)(clock_ms/5));
    Movie film={0};
    static uint8_t expected[320*200];
    unsigned colors[256]={0};
    CHECK(movie_open(&film,"MNT1.HNM",colors));
    CHECK(movie_next(&film,expected,colors)==1 && movie_next(&film,expected,colors)==1);
    movie_close(&film);
    for (int i=64*320;i<136*320;++i)
        CHECK(expected[i]==199 || expected[i]==page[i]);
    CHECK(!poll_flight(FLIGHT_STEP_MS-1) && session.flight_progress==3);
    CHECK(!poll_flight(1) && session.flight_progress==4);
    return 1;
}

static void trace_clocks(void)
{
    const unsigned delays[]={0,1,15,16,17,18,19,255,256,767,768,769,4608,65535};
    for (unsigned period=16; period<=18; period+=2) {
        uint16_t film=65530, movement=0, now=film;
        for (unsigned i=0; i<2048; ++i) {
            now=(uint16_t)(now+delays[i%14]);
            int frame=flight_clock_due(now,&film,period);
            int step=flight_clock_due(now,&movement,768);
            printf("%u %u %d %u %d %u\n",period,now,frame,film,step,movement);
        }
    }
}

static int launch_stock(void)
{
    CHECK(state_init());
    play_new();
    actors_relocate(0x2001,0x0180);
    CHECK(travel_begin(13));
    for (unsigned i=0;i<2;++i) {
        world.flight=i ? 10 : 5;
        for (unsigned n=1;n<=255;++n) {
            session.flight_progress=0;
            session.last_flight_step=0x7345;
            world.longitude=world.sites[0].longitude;
            world.mode=(uint8_t)world.sites[0].latitude;
            world.sites[0].equipment[1]=(uint8_t)n;
            CHECK(travel_launch_step());
            printf("%u %u %u %u %u\n",world.flight,n,world.sites[0].equipment[1],
                   session.last_flight_step,session.flight_progress);
        }
    }
    return 1;
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--clock")) {
        trace_clocks();
        return 0;
    }
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !text_init()) return 1;
    if (argc==2 && !strcmp(argv[1],"--launch")) {
        int result=launch_stock();
        play_reset();
        text_close();
        game_shutdown();
        archive_close();
        return !result;
    }
    int ok=late_poll() && compare(5,0) && compare(8,0) && compare(8,1) && resume_between_frames() &&
           exploration_command(172) && exploration_command(170);
    play_reset();
    text_close();
    game_shutdown();
    archive_close();
    return !ok;
}

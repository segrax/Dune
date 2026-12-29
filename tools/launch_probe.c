/* Emit the native 14795 launch timeline for tools/check_travel.py.

   The probe includes play.c to wrap the panel and aircraft pose draws
   with a tick log. It reaches a real departure through the picker, then
   calls play_launch with DS:4732, the panel pose E8h and 46EBh crafted
   as check_travel.py sets them for DOS, and drives play_flight_tick one
   IRQ tick (5 ms) at a time. Each line is an event and its tick
   relative to the call: "panel T POSE", "pose T POSE", "release T
   POSE", then "end 4731 4732 4727". The last case, "land", runs
   flight_approach at a village (current_type 33, 15E4F AX 8) one tick
   at a time until it returns 0: "pose T POSE" for each land_aircraft
   draw, "release T POSE" at 1483C, then "end T 4731". The probe also
   includes flight.c to log its room_land_aircraft draws. */
#define hud_panel_pose probe_hud_panel_pose
#define location_launch probe_location_launch
#include "../src/play.c"
#undef hud_panel_pose
#undef location_launch
int probe_room_land_aircraft(uint8_t *screen,unsigned *palette,int type,int parked,unsigned frame);
#define room_land_aircraft probe_room_land_aircraft
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4459) /* flight.c's palette parameters */
#endif
#include "../src/flight.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#undef room_land_aircraft
#include "archive.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include "../tests/picker.h"
#include <stdio.h>

int hud_panel_pose(uint8_t *screen,unsigned frame,int compact);
int location_launch(uint8_t *screen,unsigned *palette,unsigned frame);

static uint32_t origin;

int probe_hud_panel_pose(uint8_t *screen,unsigned frame,int compact)
{
    printf("panel %u %u\n",(unsigned)(runtime.ticks-origin),frame);
    return hud_panel_pose(screen,frame,compact);
}

int probe_location_launch(uint8_t *screen,unsigned *colors,unsigned frame)
{
    printf("pose %u %u\n",(unsigned)(runtime.ticks-origin),frame);
    return location_launch(screen,colors,frame);
}

int probe_room_land_aircraft(uint8_t *screen,unsigned *colors,int type,int parked,unsigned frame)
{
    printf("pose %u %u\n",(unsigned)(runtime.ticks-origin),frame);
    return room_land_aircraft(screen,colors,type,parked,frame);
}

static void tick(void)
{
    time_interrupt(1,1);
}

static void release(void)
{
    printf("release %u %u\n",(unsigned)(runtime.ticks-origin),session.aircraft_pose);
}

static const PlayWaits probe_waits={tick,NULL,NULL,NULL,NULL,release,release};

int main(void)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    play_new();
    actors_relocate(0x2001,0x180);
    int x,y;
    if (!play_room() || !play_destination() || !find_destination(13,&x,&y,play_pan) ||
        play_choose_destination(x,y)!=1 || !play_in_flight())
        return 1;
    /* 46EBh, 4732h and E8h as check_travel.py's DOS cases. */
    static const struct { int map; unsigned request, panel; } cases[]={
        {1,0x80,0},{0,1,0},{0,0,0},{0,0x7f,0},{0,0x80,3}};
    play_set_waits(&probe_waits);
    for (unsigned i=0;i<sizeof cases/sizeof *cases;++i) {
        uint8_t view=world.current_view;
        if (cases[i].map) world.current_view=255;
        session.aircraft_animation=(uint8_t)cases[i].request;
        world.panel_frame=(uint8_t)cases[i].panel;
        session.flight_updates=0;
        printf("case %u\n",i);
        origin=runtime.ticks;
        if (play_launch()!=1) return 1;
        for (unsigned n=0;n<800 && lifting;++n) {
            ++runtime.ticks;
            if (play_flight_tick(5)<0) return 1;
        }
        printf("end %u %u %u %u\n",(unsigned)(runtime.ticks-origin),session.aircraft_pose,
               session.aircraft_animation,session.flight_updates);
        world.current_view=view;
    }
    /* 148E9: 4731 FFh, 1F, then 147FB CL=FFh and 1490C. */
    int village=1;
    while (village<70 && world.sites[village-1].type!=33) ++village;
    world.site=(uint8_t)village;
    world.current_type=33;
    session.available_equipment[1]=0;
    session.sky_delay=0;
    printf("land\n");
    origin=runtime.ticks;
    int result;
    while ((result=flight_approach(page,palette,(unsigned)(runtime.ticks-origin)*5))>0)
        ++runtime.ticks;
    if (result<0) return 1;
    printf("end %u %u\n",(unsigned)(runtime.ticks-origin),session.aircraft_pose);
    play_set_waits(NULL);
    return ferror(stdout)!=0;
}

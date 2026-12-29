/* Emit native cases for tools/check_flightdraw.py: the 1445D aircraft
   marker and its 144AB blink callback over the departure panel, and the
   14821 launch and landing frames drawn by 13AA9 and 13A73, and the
   14285 worm preparation with the 14AEB/14D6C worm frames. The probe
   includes play.c for its static prepare_worm_transport. */
#include "../src/play.c"
#include "flight.h"
#include "hud.h"
#include "hnm.h"
#include "dispatch.h"
#include "travel.h"
#include "game.h"
#include "actors.h"
#include "archive.h"
#include "init.h"
#include "play.h"
#include "room.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static int resource(const char *name)
{
    size_t n;
    uint8_t *data=archive_load(name,&n);
    if (!data || n>65535) return 0;
    putchar((int)n&255);
    putchar((int)(n>>8));
    fwrite(data,1,n,stdout);
    free(data);
    return 1;
}

/* Three 300-tick periods of 144AB after each panel. */
static void blinks(void)
{
    fwrite(page,1,320*152,stdout);
    for (int i=0;i<3;++i) {
        putchar(flight_blink(page,1500));
        fwrite(page,1,320*152,stdout);
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init())
        return 1;
    play_new();
    if (!scene_open(PALACE)) return 1;
    actors_relocate(0x2001,0x180);
    session.cockpit_picker=1;
    session_tail.flight_film=2;
    static const char *names[]={"DNVGA.HSQ","MAP.HSQ","SKY.HSQ","SKYDN.HSQ",
                                "PERS.HSQ","ORNYPAN.HSQ","ICONES.HSQ","ORNYTK.HSQ"};
    for (unsigned i=0;i<sizeof names/sizeof *names;++i)
        if (!resource(names[i])) return 1;
    fwrite(latitude,1,sizeof latitude,stdout);
    fwrite(reciprocal,1,sizeof reciprocal,stdout);
    fwrite(world.sites,sizeof(Site),70,stdout);
    putchar((int)game_sky());
    putchar(world.telepathy_range&255);
    putchar(world.telepathy_range>>8);
    if (!flight_panel(page,palette,FLIGHT_SELECT)) return 1;
    blinks();
    for (int direction=0;direction<4;++direction) {
        if (!flight_pan(page,palette,4)) return 1;
        for (int n=0;n<5;++n) {
            if (!flight_pan(page,palette,direction)) return 1;
            blinks();
        }
    }
    /* 14821 with CL positive (launch) and negative (landing). */
    static const int types[]={1,32};
    static const int counts[]={0,1,2,4};
    for (int t=0;t<2;++t) for (int sign=0;sign<2;++sign)
        for (int c=0;c<4;++c) for (unsigned frame=0;frame<=32;++frame) {
            for (int i=0;i<64000;++i) page[i]=(uint8_t)(i*7>>3);
            int parked=counts[c] ? counts[c]-1 : 0;
            int ok=sign ? room_land_aircraft(page,palette,types[t],parked,frame)
                        : room_launch_aircraft(page,palette,types[t],parked,frame);
            if (!ok) return 1;
            fwrite(page,1,sizeof page,stdout);
        }
    /* 142D4 prepare_worm_transport, then 500 successive 14AEB frames. */
    if (!resource("VER.BIN") || !resource("VER.HSQ") || !prepare_worm_transport()) return 1;
    putchar(session_tail.flight_film);
    putchar(session.cockpit_picker);
    putchar(world.flight);
    for (unsigned frame=0;frame<500;++frame) {
        for (int i=0;i<64000;++i) page[i]=(uint8_t)(i*7>>3);
        if (!flight_worm_frame(page,palette,frame)) return 1;
        fwrite(page,1,320*152,stdout);
    }
    return ferror(stdout)!=0;
}

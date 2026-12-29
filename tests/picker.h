#ifndef DUNE_TEST_PICKER_H
#define DUNE_TEST_PICKER_H

#include "flight.h"
#include "hud.h"
#include "map.h"
#include "state.h"
#include <stdlib.h>

/* Find a selectable cell through the same controls as the player.
   Pan toward the site only when it is outside the current window. */
static int find_destination(int id,int *x,int *y,int (*pan)(int))
{
    const Site *goal=&world.sites[id-1];
    const Site *origin=world.mode==128 ? &world.sites[world.site-1] : NULL;
    int longitude=origin ? origin->longitude : world.longitude;
    int focus_y=origin ? origin->latitude : (int8_t)world.mode;
    for (int attempt=0;attempt<18;++attempt) {
        for (*y=45;*y<134;++*y)
            for (*x=81;*x<241;++*x)
                if (flight_pick(*x,*y)==id) return 1;
        if (focus_y>42) focus_y=42;
        if (focus_y< -42) focus_y=-42;
        int dx=(int16_t)(goal->longitude-longitude);
        int dy=goal->latitude-focus_y;
        if (dy>=44 && focus_y<42) {
            if (!pan(2)) return 0;
            focus_y+=12;
        } else if (dy<=-44 && focus_y> -42) {
            if (!pan(0)) return 0;
            focus_y-=12;
        } else {
            if (!pan(dx<0 ? 3 : 1)) return 0;
            longitude+=dx<0 ? -4098 : 4098;
        }
    }
    return 0;
}

/* The map arrows 18829, 18824, 1882E and 1881F step map_scroll_steps
   0 to 3: the detail centre 197C (ui.globe_longitude and latitude),
   or the inset centre while the inset is open. */
static const uint16_t map_arrow_handlers[4]={0x8829,0x8824,0x882e,0x881f};

static int find_map_arrow(int direction,int *x,int *y)
{
    for (*y=152;*y<200;++*y)
        for (*x=0;*x<320;++*x)
            if (hud_control_handler(*x,*y)==map_arrow_handlers[direction]) return 1;
    return 0;
}

/* The arrow that moves the centre along the chosen axis toward dx or dy. */
static int map_arrow_toward(int vertical,int dx,int dy)
{
    for (int d=0;d<4;++d) {
        int lon=map_scroll_steps[d].longitude, lat=map_scroll_steps[d].latitude;
        if (vertical ? !lon && (lat>0)==(dy>0) : !lat && (lon>0)==(dx>0)) return d;
    }
    return -1;
}

/* Scroll the detail map until the site is as close to its centre as the
   arrows allow (15A9A draws at 197C, which a selection does not move),
   then check that its marker is drawn. */
static int find_map_site(int id,int (*scroll)(int))
{
    const Site *goal=&world.sites[id-1];
    for (int attempt=0;attempt<64;++attempt) {
        int dx=(int16_t)(goal->longitude-ui.globe_longitude);
        int dy=goal->latitude-ui.globe_latitude;
        /* 1B6DE clamps the detail latitude to 75 either way. */
        int vertical=(dy>6 && ui.globe_latitude<75) || (dy< -6 && ui.globe_latitude> -75);
        if (!vertical && abs(dx)<=abs(map_scroll_steps[1].longitude)/2) break;
        int direction=map_arrow_toward(vertical,dx,dy);
        if (direction<0 || !scroll(direction)) return 0;
    }
    for (int y=4;y<148;++y)
        for (int x=4;x<316;++x)
            if (map_pick(x,y)==id) return 1;
    return 0;
}

/* In the dispatch prompt the arrows move only the inset centre, which
   180DF copied from the detail centre 197C (1541F). Scroll toward the goal
   until a click on the inset (181EC) picks it. */
static int find_dispatch_site(int id,int *x,int *y,int (*scroll)(int))
{
    const Site *goal=&world.sites[id-1];
    int longitude=ui.globe_longitude;
    int focus_y=ui.globe_latitude;
    for (int attempt=0;attempt<32;++attempt) {
        for (*y=0;*y<152;++*y)
            for (*x=0;*x<320;++*x)
                if (map_dispatch_click(*x,*y)==id) return 1;
        /* 1542F clamps the inset latitude to 42 either way. */
        if (focus_y>42) focus_y=42;
        if (focus_y< -42) focus_y=-42;
        int dx=(int16_t)(goal->longitude-longitude);
        int dy=goal->latitude-focus_y;
        int vertical=(dy>=12 && focus_y<42) || (dy<=-12 && focus_y> -42);
        int direction=map_arrow_toward(vertical,dx,dy);
        if (direction<0 || !scroll(direction)) return 0;
        longitude+=map_scroll_steps[direction].longitude;
        focus_y+=map_scroll_steps[direction].latitude;
    }
    return 0;
}

#endif

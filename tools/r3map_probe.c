/* Emit native cases for tools/check_r3map.py. Each case is the op, the
   state before (DS:0000..3CBB, DS:46D6..4725 from the session, the page
   and the DAC), after enter_dune_map, ready for the op and after it. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,0x50,stdout);
    fwrite(page,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
}

/* A new game in the first palace room, with the player at site S.
   play_new keeps the world, so each case starts from the first one's. */
static int start(unsigned site)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=(uint16_t)(0x100+28*(site-1));
    return 1;
}

static unsigned opening_frames;

static void put_opening(void)
{
    if (opening_frames++<7) fwrite(page,1,320*152,stdout);
}

static const unsigned sites[]={1,2,5,9,12,20,26,33,41,48,55,63,70};

/* The op after enter_dune_map: 1 none, 2 15B05, 3 18850, 4 15B1E,
   5 153F1, 6 15ADF, 7 11C18, 8 1B8C6, 9 15FB0 then 15F79 (a site's
   popup, closed through 15F91), 10 1B8C6 then 1B96B (with the seven 1B8F3 slide frames), 11 the
   prospector inset (18082) then 18256 adding a stop. Ops 9 to 11 put
   the state between the two calls as well; op 11 ends with the site
   and the result of add_route_stop. From 20 on each routine of a
   sequence gets the state before it and after it (check_r3map.py
   STEPS), and the byte of test_dispatch_overview for 182A0. */
static int run(int op,unsigned site)
{
    switch (op) {
    case 9:
        if (show_site_menu((int)site)<0) return 0;
        put_state();
        return close_site_popup_or_menu()>=0;
    case 10: {
        if (open_globe_screen(1)<0) return 0;
        put_state();
        /* The seven 1B8F3 opening steps, view 1470 as 1B905 presents it;
           the eighth present is 1B972's redraw (1B999). */
        opening_frames=0;
        globe_set_present(put_opening);
        int ok=select_globe_results(1)>=0;
        globe_set_present(NULL);
        return ok && opening_frames==8;
    }
    case 12: {
        /* 1BC64 from points over the 1BC4E rectangle, a corner off the
           disc, and a point outside the rectangle. */
        if (open_globe_screen(1)<0) return 0;
        put_state();
        int x=site%4==3 ? 40 : site%3==0 ? 0x61 : 0x60+(int)(site*37%0x80);
        int y=site%3==0 ? 0x1a : 0x19+(int)(site*23%0x6d);
        putchar(x); putchar(0); putchar(y); putchar(0);
        return play_globe_map(x,y)>=0;
    }
    case 11: {
        speaker=15;
        /* The prospectors (troop 3, record 8E0) as the chief in slot 0:
           1542F sets 46EB to 40h, so 168EB reads the slot. */
        session.chief_slot=0;
        session.chiefs[0]=0x8e0;
        world.troops[2].id=3;
        session.display_flags=0x80;
        ui.selected_troop=3;
        if (!play_dispatch((int)site)) return 0;
        session.route_count=(uint8_t)(site%4);
        for (unsigned i=0;i<3;++i)
            session.route[i]=(uint16_t)(i<session.route_count ? 0xe4+28*(1+(site*7+i*13)%70) : 0);
        unsigned stop=(unsigned)map_next((int)site,1);
        unsigned record=0xe4+28u*stop;
        put_state();
        putchar(record&255);
        putchar(record>>8);
        /* 4738 and the chiefs 4758..4769, past 46D6..4725. */
        putchar(session.route_count);
        fwrite((const uint8_t *)&session+0x4758-0x46d6,1,18,stdout);
        int result=add_route_stop(record);
        if (result<0) return 0;
        put_state();
        putchar(result);
        /* The E3A0 wait stepped the markers; the next case starts
           without them, as after the other ops. */
        session.marker_phase=0;
        return 1;
    }
    case 20: {
        /* 15406 opens the inset in the legend 4722 (153F1 or 15970 set
           it, 15400 the zoom source 4720), 182A0 tests it, 1542F redraws
           it at a moved centre and 158FA closes it. */
        int mode=1+(int)(site&1);
        session.overview_flag=mode==2 ? 0xff : 0;
        session.overview_zoom_from=0x1e6e;
        put_state();
        overlay=mode;
        dismiss_map_instructions(page);
        close_site_popup_or_menu();
        dismiss_troop_summary(page);
        if (!open_region_overview(page,palette,mode)) return 0;
        put_state();
        putchar(test_dispatch_overview());
        ui.overview_longitude=(uint16_t)(ui.overview_longitude+0x0b00*site);
        ui.overview_latitude=(int16_t)((int)(site*13%121)-60);
        put_state();
        if (!redraw_region_overview(page,palette)) return 0;
        put_state();
        put_state();
        overlay=0;
        if (!close_region_overview(page)) return 0;
        put_state();
        putchar(test_dispatch_overview());
        return 1;
    }
    case 21: /* 15BEB, 15BB0 and 15BEB again */
        put_state();
        dismiss_map_instructions(page);
        put_state();
        put_state();
        map_instructions(page);
        put_state();
        put_state();
        dismiss_map_instructions(page);
        put_state();
        return 1;
    case 22: /* 15A9A from the map */
        put_state();
        if (!play_map(0)) return 0;
        put_state();
        return 1;
    case 23: /* 153F1 opens the inset, then 15A9A redraws the map under it */
        put_state();
        if (play_overlay(0)<0) return 0;
        put_state();
        put_state();
        if (!play_map(0)) return 0;
        put_state();
        return 1;
    case 24: /* 15ADF leaves the map; 15A56 sets it up again */
        put_state();
        leave_strategy_map();
        put_state();
        put_state();
        if (!play_map(0)) return 0;
        put_state();
        return 1;
    case 25: /* the dispatch inset of op 11: 182A0, 1542F at a moved centre, 182A0 */
        speaker=15;
        session.chief_slot=0;
        session.chiefs[0]=0x8e0;
        world.troops[2].id=3;
        session.display_flags=0x80;
        ui.selected_troop=3;
        if (!play_dispatch((int)site)) return 0;
        session.route_count=(uint8_t)(site%4);
        for (unsigned i=0;i<3;++i)
            session.route[i]=(uint16_t)(i<session.route_count ? 0xe4+28*(1+(site*5+i*11)%70) : 0);
        put_state();
        putchar(session.route_count);
        fwrite((const uint8_t *)&session+0x4758-0x46d6,1,18,stdout);
        putchar(test_dispatch_overview());
        ui.overview_longitude=(uint16_t)(ui.overview_longitude-0x0900*site);
        ui.overview_latitude=(int16_t)((int)(site*29%101)-50);
        put_state();
        if (!redraw_region_overview(page,palette)) return 0;
        put_state();
        putchar(test_dispatch_overview());
        return 1;
    case 2: return recenter_active_map(1)>=0;
    case 3: return reset_and_redraw_panned_map()>=0;
    case 4: return find_prospector_troop(1)>=0;
    case 5: return play_overlay(0)>=0;
    case 6: leave_strategy_map(); return 1;
    case 7: return refresh_map_or_globe_after_phase()>=0;
    case 8: return open_globe_screen(1)>=0;
    }
    return 1;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    static const int ops[]={1,2,3,4,5,6,7,8,9,10,11,12,20,21,22,23,24,25};
    for (size_t k=0;k<sizeof ops/sizeof ops[0];++k)
        for (size_t i=0;i<sizeof sites/sizeof sites[0];i+=ops[k]==1 || ops[k]>=11 ? 1 : 3) {
            static const uint8_t views[]={0,1,0x7f,0x80};
            int op=ops[k];
            if (!start(sites[i])) return 2;
            world.current_view=(uint8_t)-world.current_view; /* 1186E */
            /* The ops from 20 on run where play_on_map holds. */
            if (i%5==3 && op<20) world.current_view=views[i%4];
            if (i%3==2) session.local_orders=1;
            world.troops_recruited=(uint8_t)(i*7);
            if (i%4==1) { /* in flight: DS:4 and the latitude in DS:6 */
                world.longitude=(uint16_t)(40+i*19);
                world.mode=(uint8_t)(i*9-60);
            }
            unsigned site=sites[i];
            if (op==20) /* charted, partly prospected sites for both legends */
                for (int j=0;j<(int)(sizeof world.sites/sizeof world.sites[0]) && world.sites[j].region!=255;++j) {
                    Site *p=&world.sites[j];
                    if ((j+i)%3) p->flags&=(uint8_t)~0x80;
                    if ((j+i)%2) { p->flags|=0x40; p->spice=(uint8_t)(j*37+i); }
                }
            if (op==20) /* troops bound for the first twelve sites: the occupation bands */
                for (int j=0;j<67;++j)
                    if ((j+(int)i)%2==0) {
                        world.troops[j].task=(uint8_t)(0x41|(j%3)<<2);
                        world.troops[j].location=(uint16_t)(0x100+28*((j/2+(int)i)%12));
                    }
            if (op==9 || op==11 || op==25) { /* at a shown site: 15B5D centres on its marker */
                site=(unsigned)map_next(0,1);
                for (size_t j=0;j<i/3;++j) site=(unsigned)map_next((int)site,1);
                world.location=(uint16_t)(0x100+28*(site-1));
                world.mode=128;
            }
            putchar(op);
            put_state();
            if (!enter_dune_map(0)) return 3;
            put_state();
            if (op==2 || op==3) {
                ui.globe_longitude=(uint16_t)(ui.globe_longitude+37*i);
                ui.globe_latitude=(int16_t)(ui.globe_latitude-4*(int)i);
            }
            put_state();
            if (!run(op,site)) return 4;
            if (op!=11 && op<20) put_state();
        }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

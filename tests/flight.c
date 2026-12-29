#include "snapshot.h"
#include "flight.h"
#include "game.h"
#include "hud.h"
#include "hnm.h"
#include "actors.h"
#include "archive.h"
#include "dispatch.h"
#include "init.h"
#include "play.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "travel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t first[64000];

static int cockpit_colours(void)
{
    return !palette[0] && palette[4]==0x820000 && palette[6]==0x610000 &&
           palette[10]==0xc30000 && palette[11]==0xb20000 && palette[12]==0xe30000 && !palette[16] &&
           palette[20]==0xd38e00 && palette[25]==0x7d3018 &&
           palette[31]==0x180c00 && palette[226]==0x450000 &&
           palette[234]==0xcb6920 && palette[254]!=0;
}

/* Exploration initially points to the home site. Compare against
   consecutive source frames, excluding the sky, inset and HUD. */
static int forward_departure(void)
{
    Movie source={0};
    unsigned pal[256]={0};
    if (!travel_explore(64) || travel_destination()!=13 ||
        !movie_open(&source,"MNT1.HNM",pal)) return 0;
    int ok=1;
    for (unsigned frame=0;frame<60 && ok;++frame) {
        if (frame==48) {
            DialogueLine line;
            if (travel_step(&line)!=0) ok=0;
        }
        if (movie_next(&source,first,pal)!=1 ||
            !flight_draw(page,palette,frame*FLIGHT_FRAME_MS)) ok=0;
        for (int i=320*64;i<320*136 && ok;++i)
            if (first[i]!=199 && first[i]!=page[i]) ok=0;
    }
    movie_close(&source);
    return ok;
}

static int landing(int site)
{
    flight_close();
    actors_relocate(0x2001,0x0180);
    world.sites[0].equipment[1]=1;
    world.sites[site-1].flags&=127;
    if (!travel_begin(site) || !flight_draw(page,palette,0)) return 0;
    const Site *target=&world.sites[site-1];
    ++world.sites[site-1].equipment[1];
    world.flight=0;
    actors_relocate(1+256*target->type,128+256*site);
    if (site==3) {
        /* The fort movie starts without looping back through MNT1. */
        Movie source={0};
        unsigned pal[256]={0};
        if (flight_landing_animation() || !movie_open(&source,"FORT.HNM",pal)) return 0;
        int ok=1;
        for (unsigned i=0;i<39 && ok;++i) {
            /* 1C916 leaves after the last frame. */
            if (movie_next(&source,first,pal)!=1 ||
                flight_approach(page,palette,5000+i*FLIGHT_FRAME_MS)!=(i<38)) ok=0;
            for (int p=0;p<320*152 && ok;++p)
                if (first[p]!=199 && first[p]!=page[p]) ok=0;
        }
        movie_close(&source);
        return ok;
    }
    if (!flight_landing_animation() || flight_approach(page,palette,5000)!=1) return 0;
    memcpy(first,page,sizeof page);
    for (unsigned i=1;i<32;++i)
        if (flight_approach(page,palette,5000+i*LAUNCH_FRAME_MS)!=1) return 0;
    return memcmp(page,first,320*152) && !memcmp(page+320*152,first+320*152,320*48) &&
           !flight_approach(page,palette,5000+32*LAUNCH_FRAME_MS);
}

static int trace_assets(const char **resources,unsigned count)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    for (unsigned i=0;i<count;++i) {
        size_t n;
        uint8_t *data=archive_load(resources[i],&n);
        if (!data || n>65535) return 1;
        putchar((int)n&255);
        putchar((int)(n>>8));
        fwrite(data,1,n,stdout);
        free(data);
    }
    return ferror(stdout)!=0;
}

/* Supply unpacked CD data and the first destination panel to the
   independent 16-bit driver comparison in tools/check_cockpit.py. */
static int trace_panel(void)
{
    const char *resources[]={"DNVGA.HSQ","MAP.HSQ","SKY.HSQ","SKYDN.HSQ",
                             "PERS.HSQ","ORNYPAN.HSQ","ICONES.HSQ"};
    if (trace_assets(resources,sizeof resources/sizeof *resources)) return 1;
    fwrite(latitude,1,sizeof latitude,stdout);
    fwrite(reciprocal,1,sizeof reciprocal,stdout);
    fwrite(world.sites,sizeof(Site),70,stdout);
    putchar((int)game_sky());
    putchar(world.telepathy_range&255);
    putchar(world.telepathy_range>>8);
    fwrite(&world.location,2,1,stdout);
    if (!flight_panel(page,palette,FLIGHT_SELECT)) return 1;
    fwrite(page,1,320*152,stdout);
    if (!hud_draw(page,palette,0,0) || !hud_destination(page,palette)) return 1;
    fwrite(page,1,sizeof page,stdout);
    for (int i=0;i<256;++i) {
        putchar((palette[i]>>18)&63);
        putchar((palette[i]>>10)&63);
        putchar((palette[i]>>2)&63);
    }
    for (int y=45;y<134;++y)
        for (int x=81;x<241;++x) putchar(flight_pick(x,y));
    for (int direction=0;direction<4;++direction) {
        if (!flight_pan(page,palette,4)) return 1;
        for (int n=0;n<5;++n) {
            if (!flight_pan(page,palette,direction)) return 1;
            fwrite(page,1,320*152,stdout);
        }
    }
    /* The alternate panel overlays the player's current desert. */
    world.flight=8;
    session.cockpit_picker=0; /* 142B0 */
    for (int i=0;i<320*152;++i) page[i]=(uint8_t)i;
    if (!flight_panel(page,palette,FLIGHT_SELECT)) return 1;
    fwrite(page,1,320*152,stdout);
    return ferror(stdout)!=0;
}

/* 12EFB, 1D397 and 1D50F. Draw the actual flight page, then expose
   indices through the host hover compositor using an identity palette. */
static void write_label(int top)
{
    for (int y=top;y<top+7;++y) fwrite(page+320*y+85,1,152,stdout);
}

/* 14415 and 143E3 for tools/check_cockpit.py: the parked cockpit and
   the worm picker on foot, with the view before, the picker, the page
   after the close, DS:0000 before it and 46EB, 473E, 6, 11C5, 11C9,
   11CA and 4728. */
static void write_close_state(void)
{
    const uint8_t state[]={session.display_flags,session.cockpit_picker,world.mode,
        (uint8_t)world.travel_destination,(uint8_t)(world.travel_destination>>8),
        world.flight,world.flight_panel_lock,session.flight_map};
    fwrite(state,1,sizeof state,stdout);
}

static int trace_close(void)
{
    if (trace_assets(NULL,0)) return 1;
    for (int worm=0;worm<2;++worm) {
        play_reset();
        if (!state_init()) return 1;
        play_new();
        if (!scene_open(PALACE)) return 1;
        actors_relocate(0x2001,0x180);
        if (!play_room()) return 1;
        if (worm && play_move(2)!=1) return 1;
        fwrite(page,1,sizeof page,stdout);
        world.stage=79;
        if ((worm ? play_worm() : play_destination())!=1) return 1;
        fwrite(page,1,sizeof page,stdout);
        fwrite(&world,1,sizeof world,stdout);
        write_close_state();
        if (close_destination_picker()!=1) return 1;
        fwrite(page,1,sizeof page,stdout);
        for (int i=0;i<256;++i) {
            putchar((palette[i]>>18)&63);
            putchar((palette[i]>>10)&63);
            putchar((palette[i]>>2)&63);
        }
        write_close_state();
    }
    return ferror(stdout)!=0;
}

static int trace_labels(void)
{
    static const int points[][2]={{161,89},{90,120},{159,125},{95,89},{0,0}};
    for (int lang=0;lang<7;++lang) for (int worm=0;worm<2;++worm) {
        play_reset();
        if (!state_init()) return 1;
        play_new();
        if (!text_language(lang) || !scene_open(PALACE)) return 1;
        actors_relocate(0x2001,0x180);
        if (!play_room()) return 1;
        if (worm) {
            if (play_move(2)!=1) return 1;
            world.stage=79;
            if (play_worm()!=1) return 1;
        } else if (play_destination()!=1) return 1;
        int top=worm ? 34 : 38;
        write_label(top);
        for (int i=0;i<36;++i) {
            play_destination_tick(120);
            write_label(top);
        }
        for (unsigned i=0;i<sizeof points/sizeof *points;++i) {
            int x=points[i][0], y=points[i][1];
            int id=flight_pick(x,y), angle=flight_heading(x,y);
            unsigned di=id ? site_offset(&world.sites[id-1]) : angle<0 ? 0 :
                angle<256 && ((angle+3)&31)<6 ? 0xfff0+(((angle+3)&255)/32) : 0xffff;
            putchar(di&255);
            putchar(di>>8);
            play_destination_hover(x,y);
            write_label(top);
        }
        play_destination_tick(120);
        write_label(top);
    }
    return ferror(stdout)!=0;
}

static int trace_commands(void)
{
    const char *resources[]={"DNCHAR.BIN","DNCHAR2.BIN","COMMAND1.HSQ","COMMAND2.HSQ",
        "COMMAND3.HSQ","COMMAND4.HSQ","COMMAND5.HSQ","COMMAND6.HSQ","COMMAND7.HSQ"};
    static const struct { uint8_t flight,stage,exploration,disabled; } cases[]={
        {1,2,0,0}, {1,80,0,64}, {1,49,255,0}, {1,50,255,0},
        {10,80,0,0}, {10,80,255,0}, {10,80,0,64}, {1,49,255,64}
    };
    static const int cursor[][2]={
        {0,0},{92,160},{227,167},{228,167},{160,168},{160,176},{160,184},{160,192}
    };
    if (trace_assets(resources,sizeof resources/sizeof *resources) || !travel_begin(13)) return 1;
    static unsigned pixels[64000];
    for (unsigned lang=0;lang<7;++lang) {
        if (!text_language(lang)) return 1;
        for (unsigned i=0;i<sizeof cases/sizeof *cases;++i) {
            flight_close();
            world.flight=cases[i].flight;
            session_tail.flight_film=cases[i].flight==10 ? 1 : 2; /* 142AA, 142FF */
            world.stage=cases[i].stage;
            world.exploration=cases[i].exploration;
            ui.skip_destination.text=(uint16_t)((ui.skip_destination.text&0xff)|cases[i].disabled<<8);
            install_flight_commands();
            if (!flight_draw(page,palette,0)) return 1;
            fwrite(&cases[i],1,sizeof cases[i],stdout);
            fwrite(&world.ticks,2,1,stdout);
            fwrite(world.companions,1,2,stdout);
            putchar(world.panel_frame);
            fwrite(&world.location,2,1,stdout);
            fwrite(&world,1,2,stdout);
            fwrite(page+320*152,1,320*48,stdout);
            for (int row=0;row<5;++row) {
                putchar(menu[row]&255);
                putchar(menu[row]>>8);
            }
            fwrite(&session.place,2,1,stdout);
            fwrite(&world.place_name_id,2,1,stdout);
            fwrite(&world.place_suffix_id,2,1,stdout);
            for (unsigned n=0;n<256;++n) palette[n]=n;
            for (unsigned p=0;p<sizeof cursor/sizeof *cursor;++p) {
                for (int at=160*320;at<64000;++at) pixels[at]=page[at];
                highlight_command(pixels,cursor[p][0],cursor[p][1],0);
                for (int row=0;row<5;++row)
                    for (int y=160+row*8;y<167+row*8;++y)
                        for (int x=93;x<227;++x) putchar(pixels[320*y+x]);
            }
        }
    }
    flight_close();
    return trace_labels();
}

/* 14285 and 14D6C. The terrain and sprite sequence loop separately.
   Isolate each sprite layer for comparison against the 16-bit driver. */
static int ride(int trace)
{
    flight_close();
    world.flight=0;
    world.stage=80;
    world.last_site=(uint16_t)site_offset(&world.sites[0]);
    world.longitude=world.mode=0;
    world.sites[12].flags&=127;
    session_tail.flight_film=1; /* 142AA */
    session.cockpit_picker=0;
    if (!travel_ride(13) || flight_frame_ms()!=90 || !flight_draw(page,palette,0) ||
        !flight_toggle(page,palette)) return 0;
    memcpy(first,page,sizeof first);
    if (!flight_draw(page,palette,89) || memcmp(page,first,sizeof first) ||
        !flight_draw(page,palette,90) || !memcmp(page,first,320*136)) return 0;

    Movie source={0};
    unsigned pal[256]={0};
    if (!movie_open(&source,"DFL2.HNM",pal)) return 0;
    int ok=1;
    for (unsigned i=0;i<3 && ok;++i) {
        if (movie_next(&source,first,pal)!=1 || !flight_worm_frame(first,pal,i) ||
            !flight_draw(page,palette,90*i)) ok=0;
        for (int p=0;p<320*136 && ok;++p)
            if (first[p]!=199 && first[p]!=page[p]) ok=0;
    }
    movie_close(&source);
    if (!ok) return 0;
    if (trace) {
        const char *assets[]={"DNVGA.HSQ","VER.BIN","VER.HSQ"};
        if (trace_assets(assets,3) || world_map_size>65535) return 0;
        /* Include the site markers applied to MAP.HSQ during start-up. */
        uint16_t bytes=(uint16_t)world_map_size;
        fwrite(&bytes,2,1,stdout);
        fwrite(world_map,1,bytes,stdout);
        /* 14EC6 sees raw terrain flags as well as averaged tiles. */
        const uint16_t bases[]={0,1,2,5,0xffff};
        for (unsigned b=0;b<sizeof bases/sizeof bases[0];++b)
            for (uint16_t current=0;current<=9;++current)
                for (unsigned tile=0;tile<256;++tile) {
                    session_tail.flight_film=bases[b];
                    runtime.films=(FlightFilms){current,0xaaaa};
                    flight_next_clip(tile);
                    fwrite(&session_tail.flight_film,2,1,stdout);
                    fwrite(&runtime.films,sizeof runtime.films,1,stdout);
                }
    }
    for (unsigned frame=0;frame<=238;++frame) {
        memset(page,0,sizeof page);
        if (!flight_worm_frame(page,palette,frame)) return 0;
        if (!frame) memcpy(first,page,sizeof first);
        if (frame==238 && memcmp(first,page,sizeof first)) return 0;
        if (trace) fwrite(page,1,320*152,stdout);
    }
    return 1;
}

/* Approach each site from four directions. Emit the state on both
   sides of a timed step, including the heading after the forecast. */
static int landmarks(int trace)
{
    world.companions[0]=world.companions[1]=255;
    world.followers=0;
    world.sites[12].tile=65535;
    if (trace) {
        fwrite(latitude,1,sizeof latitude,stdout);
        fwrite(reciprocal,1,sizeof reciprocal,stdout);
        fwrite(world.sites,sizeof(Site),70,stdout);
    }
    session_tail.flight_film=2;
    runtime.films=(FlightFilms){2,2};
    unsigned sightings=0;
    for (int route=0;route<3;++route) {
        world.exploration=world.manual_heading=(route<2);
        for (int i=0;i<70;++i) {
            const Site *site=&world.sites[i];
            if (!site->region || site->region==255 || abs(site->latitude)>86) continue;
            for (unsigned angle=0;angle<256;angle+=64) {
                int x=site->longitude,y=site->latitude;
                if (angle&64) x+=(angle==64 ? -10:10)*reciprocal[abs(y)];
                else y+=angle ? -10:10;
                world.stage=(uint8_t)(route ? 100 : 0);
                world.longitude=(uint16_t)x;
                world.mode=(uint8_t)y;
                world.bearing=(uint8_t)angle;
                world.latitude_fraction=128;
                for (int n=0;n<8;++n) {
                    DialogueLine line;
                    TravelAhead old=travel_ahead();
                    session.flight_progress=0;
                    if (trace) {
                        fwrite(&world.longitude,2,1,stdout);
                        putchar(world.mode);
                        putchar(world.bearing);
                        putchar(world.latitude_fraction);
                        putchar(world.stage);
                        putchar(world.manual_heading);
                    }
                    if (travel_step(&line)) return 0;
                    TravelAhead ahead=travel_ahead();
                    if (old.cooldown && (old.cooldown!=ahead.cooldown+1 ||
                        old.sprite!=ahead.sprite || old.offset!=ahead.offset)) return 0;
                    if (ahead.cooldown==6) ++sightings;
                    if (trace) {
                        fwrite(&world.longitude,2,1,stdout);
                        putchar(world.mode);
                        putchar(world.site);
                        putchar(world.bearing);
                        putchar(world.latitude_fraction);
                        fwrite(&ahead.offset,2,1,stdout);
                        fwrite(&ahead.sprite,2,1,stdout);
                        putchar(ahead.cooldown);
                        putchar(ahead.terrain);
                        fwrite(&runtime.films,sizeof runtime.films,1,stdout);
                    }
                }
            }
        }
    }
    return sightings>0 && !ferror(stdout);
}

/* 14598 reads pixel deltas for the hover label, while 14944 converts
   the selected cell to world coordinates to set the real course. */
static int trace_courses(void)
{
    world.flight=1;
    world.last_site=(uint16_t)site_offset(&world.sites[0]);
    world.longitude=65472;
    world.mode=38;
    world.site=0;
    for (int direction=0;direction<4;++direction) {
        if (!flight_panel(page,palette,FLIGHT_SELECT)) return 1;
        for (int step=0;step<=5;++step) {
            if (step && !flight_pan(page,palette,direction)) return 1;
            for (int y=45;y<134;y+=11) for (int x=81;x<241;x+=9) {
                int angle=flight_heading(x,y);
                int course=flight_course(x,y);
                if (course<0 || !travel_redirect(0,course)) return 1;
                int octant=angle<256 && ((angle+3)&31)<6 ? ((angle+3)&255)/32 : -1;
                printf("%d %d %d %d %d %u %u %u %u\n",direction,step,x,y,octant,
                    world.bearing,world.manual_heading,world.exploration,world.latitude_fraction);
            }
        }
    }
    return ferror(stdout)!=0;
}

/* A long eastward route exercises multiple inset scrolls and more
   than one revolution of the 276-position history at CS:E40C. */
static int trace_inset(void)
{
    const char *assets[]={"ICONES.HSQ"};
    if (trace_assets(assets,1) || !travel_begin(13)) return 1;
    fwrite(&world.telepathy_range,2,1,stdout);
    /* Also cross both polar limits, revisit the map while a scroll
       is pending and vary the lock on the active marker. */
    const int lengths[]={340,193,193,256,192};
    for (unsigned path=0;path<sizeof lengths/sizeof *lengths;++path) {
        flight_close();
        for (int step=1;step<=lengths[path];++step) {
            int lat=-1, x=65472+step*reciprocal[1];
            int toggle=step==106 || step==148;
            if (path==1 || path==2) {
                lat=path==1 ? step-97 : 97-step;
                x=world.sites[0].longitude;
                toggle=step==36 || step==40;
            } else if (path==3) {
                x=world.sites[12].longitude+step*1024;
                lat=world.sites[12].latitude;
                toggle=step==9 || step==50;
            } else if (path==4) {
                lat=step<=96 ? 59 : -59;
                x=step*4098;
                toggle=step%16==0;
            }
            world.longitude=(uint16_t)x;
            world.mode=(uint8_t)lat;
            world.site=lat<0 ? 255 : 0;
            world.flight_panel_lock=(uint8_t)(path==2 && !toggle && (step&1));
            session.flight_progress=(uint16_t)step;
            if (!flight_draw(page,palette,0)) return 1;
            if (toggle && !flight_toggle(page,palette)) return 1;
            putchar(step==1);
            fwrite(&world.longitude,2,1,stdout);
            putchar(world.mode);
            putchar(world.flight_panel_lock);
            putchar(toggle);
            putchar(session.flight_map);
            if (session.flight_map&128) continue;
            for (int y=0;y<64;++y) fwrite(page+y*320+200,1,120,stdout);
        }
    }
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init())
        return 1;
    /* 102B4 enables the in-game sky ramp and parks Paul's aircraft. */
    play_new();
    /* The palace view seeds the session DAC and installs PERS. */
    if (!scene_open(PALACE)) return 1;
    actors_relocate(0x2001,0x180);
    /* 142F5..142FF prepare the ornithopter picker and film. */
    session.cockpit_picker=1;
    session_tail.flight_film=2;
    if (argc==2 && !strcmp(argv[1],"--dos")) return trace_panel();
    if (argc==2 && !strcmp(argv[1],"--commands")) return trace_commands();
    if (argc==2 && !strcmp(argv[1],"--close")) return trace_close();
    if (argc==2 && !strcmp(argv[1],"--ride")) return !(ride(1) && landmarks(1));
    if (argc==2 && !strcmp(argv[1],"--courses")) return trace_courses();
    if (argc==2 && !strcmp(argv[1],"--inset")) return trace_inset();
    actors_relocate(0x0201,0x0d80);
    if (!flight_panel(page,palette,0) || flight_pick(161,89)!=13 || !cockpit_colours()) return 1;
    actors_relocate(0x2001,0x0180);
    if (!flight_panel(first,palette,0) || !cockpit_colours() || flight_pick(161,89)!=1 ||
        flight_pick(15,15)!=0 || flight_heading(159,60)!=0 ||
        flight_heading(220,89)!=64 || flight_heading(159,89)!=0 ||
        flight_heading(290,89)!=-1 || !flight_panel(page,palette,64) ||
        !memcmp(first,page,320*152) || flight_toggle(page,palette)) return 1;
    unsigned sky=palette[157];
    install_flight_commands(); /* 12EB2, for the page's rows */
    if (!travel_begin(13) || !flight_draw(page,palette,0) ||
        !cockpit_colours() || palette[157]!=sky || !sky) return 1;
    memcpy(first,page,sizeof first);
    refresh_command_menu(); /* 1D397 draws the same rows on the page */
    if (memcmp(page,first,sizeof page)) return 1;

    snapshot_take();
    if (!flight_toggle(page,palette) || !(session.flight_map&128) ||
        !memcmp(page+200,first+200,120) || memcmp(page+320*64,first+320*64,320*136) ||
        !flight_toggle(page,palette) || memcmp(page,first,sizeof page) ||
        snapshot_changed()) return 1;
    if (!flight_cabin(page,palette) || !memcmp(page,first,320*152) ||
        !flight_warning(page,palette) || !memchr(page+320*78,12,27*320) ||
        snapshot_changed()) return 1;
    int moved = 0, arrived = 0;
    for (unsigned i=1; i<=200; ++i) {
        DialogueLine line;
        int result = travel_step(&line);
        if (result < 0) return 1;
        if (result) {
            arrived = world.site == 13;
            break;
        }
        if (!flight_draw(page,palette,i*FLIGHT_STEP_MS) || !cockpit_colours()) return 1;
        if (i==1 && !flight_toggle(page,palette)) return 1;
        if (i==3 && !flight_toggle(page,palette)) return 1;
        if (memcmp(first+320*64,page+320*64,320*64)) moved = 1;
    }
    flight_close();
    if (!forward_departure()) return 1;
    if (!landing(3) || !landing(10) || !landing(2)) return 1;
    if (!ride(0) || !landmarks(0)) return 1;
    flight_close();
    flight_close();
    text_close();
    game_shutdown();
    archive_close();
    printf("Flight terrain moved %d, arrived %d\n",moved,arrived);
    return !(moved && arrived);
}

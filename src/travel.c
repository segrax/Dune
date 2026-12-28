#include "story.h"
#include "economy.h"
#include "harvester.h"
#include "travel.h"
#include "play.h"
#include "variant.h"
#include "danger.h"
#include "dispatch.h"
#include "state.h"
#include "actors.h"
#include "init.h"
#include "archive.h"
#include "room.h"
#include "sprite.h"
#include "timegame.h"
#include "location.h"
#include "portrait.h"
#include "text.h"
#include "mixer.h"
#include "flight.h"
#include <stdlib.h>
#include <string.h>

/* 17F27. Subtract equipment currently assigned to the local troops. */
int travel_available(void)
{
    if (world.mode!=128 || world.room!=1 || !world.site || world.site>70) return 0;
    const Site *site = &world.sites[world.site-1];
    uint8_t available[7];
    economy_equipment(site,available);
    return available[1];
}

/* 15133. One revolution is 256 units, starting at north and increasing
   clockwise. Interpolate linearly inside each 45 degree sector. */
int travel_bearing(int x, int y, int tx, int ty)
{
    int dx = (int16_t)(tx-x), dy = ty-y;
    if (dy < -128 || dy >= 128) {
        dy >>= 1;
        dx >>= 1;
    }
    return travel_vector_bearing(dx,dy*256);
}

/* 1514E. The cockpit passes pixel deltas here directly. Scaling them
   into world coordinates first would wrap offsets past 127 pixels. */
int travel_vector_bearing(int dx,int dy)
{
    if (!dx && !dy) return -1;
    if (abs(dx)>=abs(dy))
        return (uint8_t)((dx<0 ? 192 : 64) + 32*dy/dx);
    return (uint8_t)((dy<0 ? 0 : 128) - 32*dx/dy);
}

int travel_destination(void)
{
    const Site *site=site_at(world.travel_destination);
    if (!site || site==&world.retired_troop_site) return 0;
    return (int)(site-world.sites)+1;
}

/* 1474B precedes both forms of transport. The native host consumes the
   line once, before presenting the launch, while the party is in transit. */
static DialogueLine departure;
static unsigned skipped_steps;
static TravelAhead ahead;

TravelAhead travel_ahead(void)
{
    return ahead;
}

int travel_take_departure(DialogueLine *line)
{
    if (!line || !departure.phrase || !world.flight || session.flight_progress) return 0;
    *line=departure;
    departure.phrase=0;
    return 1;
}

/* 14B53 stores signed latitude in the entire mode/site pair. A longitude
   is not a room entry, even when it has the throne room value 3002h. */
static void flight_position(int x,int y)
{
    actors_relocate_followers((uint16_t)x,(uint16_t)y);
    world.longitude=(uint16_t)x;
    world.mode=(uint8_t)y;
    world.site=(uint8_t)((uint16_t)y>>8);
}

/* 14703, shared by the two picker styles and the site popup.
   A reroute performs the preparation through 14730 only. */
static int start_world_travel(unsigned transport,const Site *target,int bearing,int explore)
{
    /* 14944. A course has no site marker and starts relative to
       the last location. Set 11CB before the transport changes. */
    world.exploration=explore ? 255 : 0;
    world.travel_destination=(uint16_t)site_offset(target);
    world.manual_heading=(uint8_t)explore;
    world.bearing=(uint8_t)bearing;
    world.latitude_fraction=128;
    int picker=world.flight==4 || world.flight==8 || destination_open();
    update_outdoor_sky();                              /* 14706 */
    world.flight=(uint8_t)(transport | (transport>>2)); /* 14709 */
    if (!prepare_transport_view()) return 0;            /* 14715..14727 */
    harvester_close();                                 /* 1472A */
    skipped_steps=0;
    if (transport&3) return 1;                         /* 14730 */
    session.flight_progress=0;
    danger_reset();
    ahead=(TravelAhead){0};
    /* Port: data-only departures have no displayed panel. */
    if (picker && (world.flight&3)==1 && world.panel_frame && rewind_panel_animation()<0)
        return 0;                                      /* 14745 */
    if ((world.flight&3)==1) world.panel_frame=0;
    if (actors_depart(&departure)<0) return 0;         /* 1474B */
    return 1;
}

static int takeoff(Site *start,const Site *target,int bearing,int explore)
{
    if (!start_world_travel(4,target,bearing,explore)) return 0;
    world.last_site=(uint16_t)site_offset(start);
    world.location=0;
    world.current_type=255;
    flight_position(start->longitude,start->latitude);
    return 1;
}

int travel_explore(int bearing)
{
    if (!travel_available() || (unsigned)bearing>255) return 0;
    Site *start=&world.sites[world.site-1];
    if (abs(start->latitude)>96) return 0;
    return takeoff(start,start,bearing,1);
}

/* 150C4 and 15344. Include discovered forts, and keep the first site
   at a given distance. An FFFF region/name pair terminates the table. */
int travel_nearest(void)
{
    return travel_nearest_to(world.longitude,(int8_t)world.mode);
}

int travel_nearest_to(int longitude,int row)
{
    int best=0, distance=65535;
    for (int i=0;i<70;++i) {
        const Site *site=&world.sites[i];
        if (site->region==255 && site->name==255) break;
        if (site->flags&128) continue;
        int dx=abs((int16_t)(site->longitude-longitude))>>8;
        int dy=abs(site->latitude-row);
        int range=dx>dy ? dx : dy;
        if (range<distance) {
            distance=range;
            best=i+1;
        }
    }
    return best;
}

/* 14965 head_for_site. 15124 takes the bearing from 1407E's position
   to DI, 1496A stores DI in 11C5 and CL (0) in 11C8, 14972 clears 11C7
   and 15119 adds the bearing and sets 11CC to 80h. 15133's carry is
   ignored; AL is then zero. Port: an invalid DI keeps bearing zero. */
void head_for_site(uint16_t offset)
{
    const Site *target=site_at(offset);
    int x,y,bearing=0;
    if (target && get_world_position(&x,&y))            /* 15124 1407E */
        bearing=travel_bearing(x,y,target->longitude,target->latitude); /* 15133 */
    if (bearing<0) bearing=0;
    world.travel_destination=offset;                     /* 1496A */
    world.manual_heading=0;                              /* 1496E */
    world.bearing=0;                                     /* 14972 */
    world.bearing+=(uint8_t)bearing;                     /* 15119 */
    world.latitude_fraction=128;                         /* 1511D */
    skipped_steps=0; /* Port: the skip cap restarts with the course. */
}

int travel_redirect(int site,int bearing)
{
    if (!(world.flight&3) || (unsigned)site>70) return 0;
    if (site) {
        const Site *target=&world.sites[site-1];
        if ((target->flags&128) || !target->region || target->region==255 ||
            abs(target->latitude)>96) return 0;
        int x,y;
        if (!get_world_position(&x,&y)) return 0;       /* 15125 */
        bearing=travel_bearing(x,y,target->longitude,target->latitude);
        if (bearing<0) bearing=0; /* 14965 ignores carry, AL is zero. */
    }
    if ((unsigned)bearing>255) return 0;
    const Site *target=site ? &world.sites[site-1] : site_at(world.last_site);
    if (!target || target==&world.retired_troop_site) return 0;
    if (destination_open()) return start_world_travel(world.flight,target,bearing,!site);
    /* 150AB and 150C4 enter 14965 directly, bypassing 14703. */
    world.travel_destination=(uint16_t)site_offset(target);
    world.manual_heading=!site;
    world.exploration=site ? 0 : 255;
    world.bearing=(uint8_t)bearing;
    world.latitude_fraction=128;
    clear_flight_panel_lock();
    skipped_steps=0;
    return 1;
}

int travel_begin(int id)
{
    if (!travel_available() || id<1 || id>70 || id==world.site) return 0;
    Site *start=&world.sites[world.site-1];
    const Site *target=&world.sites[id-1];
    if (target->flags&128 || !target->region || target->region==255)
        return 0;
    int x = start->longitude, y = start->latitude;
    int bearing = travel_bearing(x,y,target->longitude,target->latitude);
    if (bearing<0 || abs(y)>96 || abs(target->latitude)>96) return 0;
    return takeoff(start,target,bearing,0);
}

/* 142D1 and 14703. The worm has its own transport bits and leaves
   the stock of ornithopters at both ends unchanged. */
int travel_ride(int id)
{
    return id>0 && travel_ride_course(id,0);
}

/* 1407E. Only BL selects a location pointer. The high byte of BX
   is unrelated to latitude in free travel. */
int get_world_position(int *x,int *y)
{
    if (world.mode!=128) {
        *x=world.longitude;
        *y=(int8_t)world.mode;
    } else {
        const Site *here=site_at(world.location);
        if (!here || here==&world.retired_troop_site) return 0;
        *x=here->longitude;
        *y=here->latitude;
    }
    return 1;
}

int travel_ride_course(int id,int course)
{
    if ((unsigned)id>70 || world.stage<79 || (world.flight && world.flight!=8)) return 0;
    if (world.mode==128 && !(world.battle && world.room==1)) return 0;
    const Site *target=id ? &world.sites[id-1] : site_at(world.mode==128 ? world.location : world.last_site);
    if (!target || target==&world.retired_troop_site ||
        (target->flags&128) || !target->region || target->region==255) return 0;
    int x,y;
    if (!get_world_position(&x,&y)) return 0;
    if (world.mode==128) world.last_site=world.location;
    int bearing=id ? travel_bearing(x,y,target->longitude,target->latitude) : course;
    if ((unsigned)bearing>255 || abs(y)>96 || abs(target->latitude)>96) return 0;
    if (!start_world_travel(8,target,bearing,!id)) return 0;
    if (!(session.display_flags&0x80) && world.stage<80) story_step(80); /* 1479A, 147A8 */
    world.location=0;
    world.current_type=255;
    flight_position(x,y);
    return 1;
}

/* 1409A. Map offsets are relative to the beginning of MAP.HSQ. */
static Site *site_on_tile(int cell)
{
    if ((size_t)cell>=world_map_size || !(world_map[cell]&64)) return NULL;
    for (int i=0;i<70;++i) {
        Site *site=&world.sites[i];
        if (site->region==255 && site->name==255) break;
        if (site->tile==cell) return site;
    }
    return NULL;
}

/* 1B53B, 1B56C. A rectangle is centred on a longitude, not a column.
   Carry the rounded column to the next row when it equals the row width. */
static Site *sample_site(int x,int row,int col,int half_width)
{
    if (abs(row)>98) return NULL;
    int width=latitude[abs(row)][1]*2;
    if (!width) return NULL;
    int base=0x62fc+(row<0 ? -latitude[-row][0] : latitude[row][0]);
    int first=((x*width+32768)>>16)-half_width;
    if (first<0) first+=width;
    return site_on_tile(base+(col ? (first+col)%width : first));
}

/* 140F9 and 1B56C. Companions search a nine by nine rectangle in
   world map cells. Longitude wraps independently on each latitude. */
static int scan_sites(int x, int y)
{
    if (!(world.flight&3) || !world.followers || !world_map) return 0;
    int found=0;
    int top=y<-94 ? -98 : y-4;
    for (int row=top;row<=top+8 && row<=98;++row) {
        for (int col=0;col<9;++col) {
            Site *site=sample_site(x,row,col,4);
            if (!site || !(site->flags&128) || world.stage<site->discovery) continue;
            int bearing=travel_bearing(x,y,site->longitude,site->latitude);
            unsigned rel=(uint8_t)(bearing-world.bearing+96);
            if (bearing<0 || rel>=192) continue;
            world.travel_direction=rel>=96;
            world.occupation_age_text_id=(uint16_t)(world.travel_direction ? 208 : 206);
            int kind=site->type;
            world.job_text_id=(uint16_t)(72+(kind>=32)+(kind>=33)+(kind>=40)-2*(kind>=48));
            story_reveal((unsigned)(site-world.sites)+1);
            /* 1416B applies the new destination before scanning the
               next cell. A second sighting can therefore replace it. */
            found=1;
            world.event=3;
            world.travel_destination=(uint16_t)site_offset(site);
            world.bearing=(uint8_t)bearing;
            world.manual_heading=world.exploration=0;
            world.latitude_fraction=128;
            hide_cursor();
            rebuild_flight_commands();   /* 1416E..14177 */
        }
    }
    return found;
}

/* 15E4F classify_location with AX initially zero. */
static unsigned classify_location(int type)
{
    if (type<32) return 0;
    if (type<33) return 1;
    if (type<40) return 2;
    if (type<48) return 3;
    return 4;
}

/* 141E1. Scan a strip across the predicted path, measuring bearings
   from Paul's actual position. This does not reveal a hidden site.
   14EBD discards carry before choosing the terrain clip. */
static void scan_forward_site(int x,int y,int course)
{
    if (ahead.cooldown) {
        --ahead.cooldown;
        return;
    }
    int vertical=(course+32)&64;
    int top=y-(vertical ? 4 : 0);
    if (top< -98) top=-98;
    for (int i=0;i<8;++i) {
        const Site *site=vertical ? sample_site(x,top+i,0,0) : sample_site(x,top,i,4);
        if (!site || ((site->flags&128) && world.stage<site->discovery)) continue;
        int bearing=travel_bearing(world.longitude,(int8_t)world.mode,
                                   site->longitude,site->latitude);
        int delta=(int8_t)(bearing-course);
        if (bearing<0 || delta< -32 || delta>=32) continue;
        int type=site->type;
        ahead.offset=(int16_t)(delta*32);
        ahead.sprite=landmark_sprites[classify_location(type)];
        ahead.cooldown=6;
        break;
    }
}

/* 15198 and 15206. Longitude advances in units set by the latitude
   reciprocal. Latitude has eight fractional bits in DS:11CC. */
void travel_vector(int bearing, int *x, int *y)
{
    int sector = ((bearing+32)&255)/64;
    int offset = (int8_t)(bearing-64*sector);
    switch (sector) {
    case 0: *x=offset; *y=-32; break;
    case 1: *x=32; *y=offset; break;
    case 2: *x=-offset; *y=32; break;
    default: *x=-32; *y=-offset; break;
    }
}

/* 151CB. Course corrections in the seven-step prediction always take
   the bearing from Paul's actual position (151FB calls 1407E). */
static void update_heading(const Site *target,int latitude_now)
{
    if (!world.exploration && !world.manual_heading) {
        int bearing=travel_bearing(world.longitude,(int8_t)world.mode,
                                   target->longitude,target->latitude);
        if (bearing>=0) world.bearing=(uint8_t)bearing;
    } else if (abs(latitude_now)>77 && ((int8_t)(world.bearing-64)<0)==(latitude_now<0)) {
        world.bearing=(world.bearing&128)|64;
    }
}

/* 15206. 14E8E restores the latitude fraction after looking ahead,
   but retains changes to the course, including the polar correction. */
static void move_along_heading(const Site *target,int *x,int *y,unsigned *fraction)
{
    update_heading(target,*y);
    int dx,dy;
    int scale=reciprocal[abs(*y)];
    travel_vector(world.bearing,&dx,&dy);
    dx=dx*scale/32;
    dy=dy*scale/32;
    int f=abs(dy)+(int)*fraction;
    if (f>=512) {
        dx=dx*256/f;
        f=256;
    }
    *fraction=(uint8_t)f;
    *y+=(dy<0 ? -1 : 1)*(f>>8);
    *x=(uint16_t)(*x+dx);
    if (*y< -96 || *y>=96) {
        world.bearing^=128;
        *x^=0x8000;
    }
}

/* 14B3B. Both the takeoff and timed movement run this routine. */
static void advance_position(const Site *target)
{
    int x=world.longitude,y=(int8_t)world.mode;
    unsigned fraction=world.latitude_fraction;
    time_travel_step();
    move_along_heading(target,&x,&y,&fraction);
    world.latitude_fraction=(uint16_t)fraction;
    flight_position(x,y);
    /* 14760..14789. The launch still owns its aircraft during the
       companion's farewell and all 33 exterior poses. Both displayed
       and skipped flights leave the origin on the first world step. */
    if (session.flight_progress==1) {
        session.last_flight_step=0;
        if ((world.flight&3)==1) {
            Site *origin=site_at(world.last_site);
            if (origin && origin!=&world.retired_troop_site && origin->equipment[1])
                --origin->equipment[1];
        }
    }
}

/* 14760. The launch advances once without probing for an arrival,
   a sighting or danger, even when the destination is one tile away. */
int travel_launch_step(void)
{
    int id=travel_destination();
    if (!id || !(world.flight&3) || session.flight_progress ||
        abs((int8_t)world.mode)>96) return 0;
    advance_position(&world.sites[id-1]);
    return 1;
}

/* 1B58B. Round the product to a column before adding the row offset. */
static int flight_cell(int x, int y)
{
    int row=abs(y);
    int base=0x62fc+(y<0 ? -latitude[row][0] : latitude[row][0]);
    return base+((x*2*latitude[row][1]+32768)>>16);
}

/* 14E8E. Sample steps six and seven. Averaging the full bytes before
   masking matches the ADD AL,BL and SHR AL,1 in the original. */
static unsigned sample_terrain(void)
{
    int id=travel_destination();
    if (!world_map || !id) return 0;
    const Site *target=&world.sites[id-1];
    int x=world.longitude, y=(int8_t)world.mode;
    unsigned fraction=world.latitude_fraction, sum=0;
    for (int step=1;step<=7;++step) {
        if (abs(y)>98) return 0;
        move_along_heading(target,&x,&y,&fraction);
        if (step>=6) {
            if (abs(y)>98) return 0;
            int cell=flight_cell(x,y);
            if ((size_t)cell>=world_map_size) return 0;
            sum+=world_map[cell];
        }
    }
    scan_forward_site(x,y,world.bearing);
    unsigned terrain=(uint8_t)sum>>1;
    flight_next_clip(terrain); /* 14EC4 falls through to 14EC6 */
    return terrain&15;
}

/* 14F2E and 14FFB share the motion and arrival test. Only a displayed
   step runs the companion search at 135FC. */
static int advance(DialogueLine *reaction,int skip)
{
    int id=travel_destination();
    if (!id || !reaction) return -1;
    memset(reaction,0,sizeof *reaction);
    const Site *destination=&world.sites[id-1];
    if (abs((int8_t)world.mode)>96) return -1;
    if (skip) world.manual_heading=0;
    advance_position(destination);
    int x=world.longitude,y=(int8_t)world.mode;
    int row=abs(y);
    if (row>98) return -1;
    if (!skip) {
        if (!draw_last_flight_marker()) return -1; /* 14F3D */
        record_flight_position();                 /* 14F43 */
    }
    world.event=session.reaction=0;
    int cell=flight_cell(x,y);
    if (!skip) skipped_steps=0;
    if (cell!=destination->tile) {
        /* 1500C..15036. A warning interrupts Skip. Undo that sample
           before resuming the normal companion and danger checks. */
        if (skip) {
            int danger=danger_step(NULL);
            if (danger==3) return 3;
            if (!danger && ++skipped_steps<200) return 0;
            skipped_steps=0;
            if (!danger) goto arrive;
            session.danger_timer+=32;
        }
        int result=0;
        if (begin_reactions()) {                    /* 14F52, 12E52 */
            int found=world.companions[0]!=255 && scan_sites(x,y);
            result=danger_step(reaction);
            if (!result && found) {
                int spoken=flight_message(3,reaction);
                if (spoken<0) return -1;
                if (spoken) result=2;
            }
        }
        runtime.message_time=(uint16_t)runtime.ticks;
        if (result) return result;
        ahead.terrain=(uint8_t)sample_terrain();
        return 0;
    }
arrive:
    skipped_steps=0;
    if (!skip) { /* 1503A and 1502F jump directly to 14FC3 */
        ui.viewport.flags=0;                         /* 14FB0 */
        session.aircraft_animation=world.flight&1;  /* 14FBB */
        if (!session.aircraft_animation) close_flight_film(); /* 14FC0 */
    }
    world.actor_slot_rotation=(uint8_t)random_word(); /* 14FC3 */
    session.flight_updates=0;                       /* 14FCB */
    uint8_t transport=world.flight;                  /* 14FCE */
    world.flight=0;
    if ((transport&3)==1) ++world.sites[id-1].equipment[1]; /* 14FDC */
    clear_flight_panel_lock();                     /* 14FDF */
    hide_cursor();                                 /* 14FE2 */
    session.room_flags=0;                          /* 12DC7 */
    world.travel_destination=0;
    actors_enter_site(id);
    actors_relocate(world.current_type*256u+1,id*256u+128);
    actors_arrive(reaction);
    return 1;
}

int travel_step(DialogueLine *reaction)
{
    return advance(reaction,0);
}

int travel_skip_step(DialogueLine *reaction)
{
    return advance(reaction,1);
}

/* 13FD2, 1B5CF. Walking uses signed 8.8 latitude stored with the
   fractional byte in BH, unlike the signed latitude in site records. */
int travel_walk(int direction, DialogueLine *reaction)
{
    if ((unsigned)direction>=4 || !reaction) return -1;
    memset(reaction,0,sizeof *reaction);
    session.interruption=world.discovery=0;
    unsigned vector = direction+1;
    int x=world.longitude, y=(int8_t)world.mode, fraction=world.site;
    if (world.mode==128) {
        int exit_code=actors_exit((unsigned)direction);
        if (exit_code>=0) return 0;
        const Site *site=site_at(world.location);
        if (!site || site==&world.retired_troop_site) return -1;
        world.last_site=(uint16_t)site_offset(site);
        vector=(unsigned)-exit_code;
        x=site->longitude;
        y=site->latitude;
        fraction=0;
        world.desert_rescue=0;
    } else {
        if ((session.journey_count&127)<127) ++session.journey_count;
        session.journey_count|=128;
        if (world.desert_exposure<20) ++world.desert_exposure;
    }
    WalkingStep step=walking_steps[vector-1];
    int dy=step.dy;
    x=(uint16_t)(x+step.dx);
    if (!(y<=-97 && fraction+dy<0) && !(y>=97 && fraction+dy>=256)) {
        fraction+=dy;
        if (fraction<0) --y;
        if (fraction>255) ++y;
        fraction=(uint8_t)fraction;
    }
    if (!fraction) {
        for (int id=1;id<=70;++id) {
            Site *site=&world.sites[id-1];
            if (site->longitude!=x || site->latitude!=y) continue;
            actors_enter_site(id);
            actors_relocate(site->type*256u+1,id*256u+128);
            return actors_arrive(reaction);
        }
    }
    actors_relocate(x,(uint8_t)y+256*fraction);
    return actors_enter(reaction);
}

/* 12E5B, 13723. The sign bit marks a new step. A companion speaking
   on arrival takes precedence over the sun, leaving that step pending. */
unsigned travel_exhaustion(void)
{
    if (session.reaction || !(session.journey_count&128)) return 0;
    session.journey_count&=127;
    unsigned count=session.journey_count;
    if (count<20 || (count-20)%16) return 0;
    return (1+(count-20)/16)*256;
}

/* 13750. Tested only at the end of a sun hold. */
int travel_rescue_due(void)
{
    return session.journey_count>=55;
}

/* 1375A. After DEAD3, return via the entrance before moving Paul and
   his party to the recovery room. Only the final room runs reactions. */
int travel_rescue(DialogueLine *reaction)
{
    Site *site=site_at(world.last_site);
    if (!reaction || !site || site==&world.retired_troop_site) return -1;
    unsigned id=(unsigned)(site-world.sites)+1;
    time_advance(5);
    actors_enter_site(id);
    unsigned position=id*256+128;
    actors_relocate(site->type*256u+1,position);
    unsigned room=site->type<32 ? 2 : site->type==32 ? 10 : 1;
    actors_relocate(site->type*256u+room,position);
    ++world.desert_rescue;
    return actors_enter(reaction);
}

/* 14E12, 14DED and 14D06. Outside a site the high byte of the
   walking position is a fraction of a latitude step. A stationary
   machine remains visible beyond the range of the working machines. */
void travel_harvesters(void)
{
    world.harvester_visible=0;
    session.working_harvesters=session.total_harvesters=0;
    int x=world.longitude, row=(int8_t)world.mode;
    if (world.mode==128) {                  /* 1407E */
        const Site *here=site_at(world.location);
        if (!here) return;
        x=here->longitude;
        row=here->latitude;
    }
    if (abs(row)>97 || !world_map) return;
    int cell=flight_cell(x,row);
    if ((size_t)cell>=world_map_size) return;
    flight_next_clip(world_map[cell]);      /* 14E1F, before the site bit test */
    ui.landmark.sprite=0;                   /* 14E22 */
    const Site *site=site_on_tile(cell);
    if (!site || world.mode==128) return;
    uint16_t center=(uint16_t)(site->longitude-world.longitude+4);
    if (center>=8) return;                   /* 14E44 */
    ui.landmark.center=(int16_t)center;
    ui.landmark.right=(int16_t)(center+1);
    ui.landmark.left=(int16_t)(center-1);
    uint8_t sprite=landmark_sprites[classify_location(site->type)];
    if (sprite>=19) {                        /* 14E60..14E6C */
        sprite=(uint8_t)(sprite+((site->type-40)&0xfb));
        if (sprite>=23) sprite=23;
    }
    ui.landmark.sprite=sprite;
    session.working_harvesters=(uint8_t)economy_equipment(site,session.available_equipment);
    session.total_harvesters=site->equipment[0];
    const Site *origin=site_at(world.last_site);
    if (origin && origin!=&world.retired_troop_site && session.total_harvesters &&
        world.longitude==origin->longitude && row==origin->latitude &&
        world.site<=session.total_harvesters) world.harvester_visible=1;
}

/* 1380C. Walking due south first shows the receding site. Away from
   the approach path select one of the terrain or vegetation sheets. */
int travel_background(uint8_t *screen,unsigned *pal)
{
    harvester_close();
    const Site *site=site_at(world.last_site);
    int y=(int8_t)world.mode;
    if (!site || site==&world.retired_troop_site || abs(y)>97) return 0;
    int type=site->type;
    unsigned kind=classify_location(type);
    int sheet;
    if (world.longitude==site->longitude && world.site<exterior_count[kind]) {
        sheet=exteriors[kind]+world.site;
        if (sheet==127) sheet+=site->region/2-5;
    } else {
        int cell=flight_cell(world.longitude,y);
        int green=site->flags&1;
        for (int i=cell-1;i<cell+3;++i)
            if (i>=0 && (size_t)i<world_map_size && (world_map[i]&48)==16) green=1;
        unsigned value=(uint16_t)(((world.mode*256+world.site)^world.longitude)+1);
        sheet=green ? 136+value%10 : 66+value%19;
    }
    const char *name=resource_name(sheet);
    if (!name) return 0;
    size_t size;
    unsigned char *data=archive_load(name,&size);
    int ok=room_sky(pal,(int)game_sky(),1) && sprite_draw(data,size,0,screen,pal,0,0);
    free(data);
    if (!ok) return 0;
    travel_harvesters();
    return !world.harvester_visible ||
           harvester_start(screen,pal,world.site,world.site<=session.working_harvesters);
}

#include "flight.h"
#include "play.h"
#include "music.h"
#include "finale.h"
#include "panel.h"
#include "pointer.h"
#include "archive.h"
#include "danger.h"
#include "dispatch.h"
#include "hnm.h"
#include "hud.h"
#include "init.h"
#include "location.h"
#include "map.h"
#include "room.h"
#include "sprite.h"
#include "state.h"
#include "tables.h"
#include "text.h"
#include "timegame.h"
#include "travel.h"

#include <stdlib.h>
#include <string.h>

enum { MAP_X = 204, MAP_Y = 4, MAP_W = 112, MAP_H = 56, TRAIL = 276 };
typedef struct { int x, y; } Position;
enum { DFL2=1, MNT1, MNT2, MNT3, MNT4, SIET, PALACE_VIEW, FORT_VIEW=9 };
/* The stream of DC00, its back page DBD6 and the frame counts of the
   port clock. Port: film_colours receives the empty HNM palettes. */
static Movie film;
static uint8_t back[320*200];
static unsigned film_colours[256], film_start, shown, restart;
static enum { CRUISE, JOINING, DRAINING } approach;
static unsigned landing_film;
static int trail_step;
static int clip = -1, route, trail_count, trail_next, last_step, centre_set;
static Position track[TRAIL], centre;

static uint8_t *icons;
static size_t icon_size;
static uint8_t sky[320*200];
static unsigned colours[256];
static unsigned last_elapsed;
extern unsigned char page[320*200]; /* game.h, whose sky and palette this file shadows */
static unsigned landing_start,landing_next;
static int landing;
static Position markers[71], player_at, panel_centre;
static uint8_t marker_patch[10][22];
static unsigned marker_time;
static struct {
    uint8_t *script, *sheet;
    size_t length, sheet_size;
    size_t first, end;
    unsigned frames;
} worm;

static int word(const uint8_t *p)
{
    return p[0] | (p[1] << 8);
}

/* 149EA clear_flight_trail. 4728 is cleared and all 276 trail
   positions are marked unused. */
void clear_flight_trail(void)
{
    session.flight_map=0;
    trail_step=0;
    trail_count=trail_next=0;
}

/* 1CA01 at 15001 and 14FC0. Keep the inset, the trail and the
   preloaded terrain resources when only playback stops. */
void close_flight_film(void)
{
    movie_close(&film);
    clip=-1;
    approach=CRUISE;
}

/* Port: reset the view without evicting the 1CE53 films on the first frame. */
static void reset_flight_view(void)
{
    if (route) session.flight_map=0;
    close_flight_film();
    free(icons);
    icons = NULL;
    free(worm.script);
    free(worm.sheet);
    memset(&worm,0,sizeof worm);
    film_start = shown = restart = 0;
    trail_step=0;
    route = trail_count = trail_next = centre_set = 0;
    landing=0;
    last_step = -1;
    memset(markers,0,sizeof markers);
    player_at=(Position){0,0};
}

static int load_art(const unsigned *palette)
{
    size_t size;
    uint8_t *data = archive_load("SKY.HSQ", &size);
    if (!data) return 0;
    memset(sky, 128, sizeof sky);
    int ok = 1;
    for (int row = 0; ok && row < 4; ++row)
        for (int x = 0; ok && x < 320; x += 40)
            ok = sprite_draw(data, size, 4+row, sky, colours, x, 30*row);
    free(data);
    if (!ok) return 0;
    /* 143D6 selects ORNYPAN before departure. The HNM files leave
       its terrain and distant-site ramps in place throughout flight. */
    /* ICONES has no palette. It uses the PERS registers 1..15 and
       224..239 that the rooms left in the session DAC. The clipped
       sprite driver (DNVGA 1272/135E) adds each sprite's own base. */
    memcpy(colours,palette,sizeof colours);
    data = archive_load("ORNYPAN.HSQ", &size);
    ok = data && sprite_draw(data,size,0,sky,colours,320,0);
    free(data);
    if (!ok) return 0;
    colours[0]=0; /* 1C1BF skips a single entry at register zero. */
    icons = archive_load("ICONES.HSQ",&icon_size);
    return icons != NULL;
}

void flight_close(void)
{
    reset_flight_view();
    movie_release_resident();
}

/* 1CE53. */
void flight_preload(void)
{
    movie_preload_resident();
}

/* 1CAD4 and 14F27. Each clock samples the low word of the IRQ counter.
   On a late poll DOS records the current tick and advances only once. */
int flight_clock_due(uint16_t now, uint16_t *last, unsigned ticks)
{
    if ((uint16_t)(now - *last) < ticks) return 0;
    *last = now;
    return 1;
}

unsigned flight_frame_ms(void)
{
    unsigned ticks=(world.flight&3)==2 ? movie_ticks(DFL2) : 0;
    return ticks ? 5*ticks : FLIGHT_FRAME_MS;
}

/* 14285. VER.BIN starts with the clipping rectangle, then the
   sequence directory and the part offsets relative to byte ten. */
int prepare_worm(void)
{
    if (worm.end) return 1;
    if (!worm.script) worm.script=archive_load("VER.BIN",&worm.length);
    if (!worm.sheet) worm.sheet=archive_load("VER.HSQ",&worm.sheet_size);
    if (!worm.script || !worm.sheet || worm.length<12) return 0;
    size_t table=8+word(worm.script+8);
    if (table+2>worm.length) return 0;
    worm.first=table+word(worm.script+table);
    if (worm.first>=worm.length) return 0;
    size_t pos=worm.first;
    unsigned frames=0;
    while (pos<worm.length && worm.script[pos]!=255) {
        do {
            unsigned part=worm.script[pos++];
            if (!part) break;
            if (part==1) ++pos;
        } while (pos<worm.length);
        ++frames;
    }
    if (pos>=worm.length || !frames) return 0;
    worm.frames=frames;
    worm.end=pos;
    return 1;
}

/* 14D6C, 14DA0. Repeated view redraws must reuse the same frame.
   The first sequence loops independently of DFL2's terrain directory. */
int flight_worm_frame(uint8_t *screen,unsigned *palette,unsigned frame)
{
    if (!screen || !palette || !prepare_worm()) return 0;
    const uint8_t *script=worm.script;
    size_t pos=worm.first;
    frame%=worm.frames;
    while (pos<worm.end) {
        unsigned part=script[pos++];
        if (!part) {
            if (!frame) return 1;
            --frame;
            continue;
        }
        if (part==1) {
            if (pos>=worm.end) return 0;
            part=256+script[pos++];
        }
        if (frame) continue;
        size_t slot=10+2*(part-2);
        if (slot+2>worm.length) return 0;
        size_t at=10+word(script+slot);
        while (at<worm.length && script[at]) {
            if (at+3>worm.length) return 0;
            int x=word(script)+script[at+1],y=word(script+2)+script[at+2];
            if (!sprite_draw(worm.sheet,worm.sheet_size,script[at]-1,screen,palette,x,y))
                return 0;
            at+=3;
        }
        if (at>=worm.length) return 0;
    }
    return 0;
}

/* 1CA1B. Open descriptor id, decode its first frame into DBD6 and
   give the ring its fifty polls. 1C93F sets DC02 to the same film. */
static int open_film(unsigned id,unsigned frame)
{
    if (!movie_open_id(&film,id,film_colours) ||
        movie_next(&film,back,film_colours)!=1) return 0;
    clip=(int)id;
    film_start=frame;
    shown=0;
    return 1;
}

/* 148A2..148C6, after each 1CA60 of the approach. The base film
   descends to MNT1, whose block DBEA then queues the destination. */
static void approach_poll(void)
{
    if (approach!=JOINING) return;
    flight_next_clip(0);                                /* 148A8 */
    if (runtime.films.current!=MNT1) return;            /* 148AC */
    unsigned join=landing_film==SIET ? 60 : 22;         /* 148B4 */
    if (movie_queued(&film)!=join) return;              /* 148C0 */
    movie_schedule_transition(&film,join,landing_film); /* 148C6 */
    approach=DRAINING;
}

/* 1CA60 while the clock is not due. Port: the loops of 1D851 and
   148A3 poll faster than the disk, so the ring fills between frames. */
static int fill_film(void)
{
    int result;
    while ((result=movie_poll(&film))>0) approach_poll();
    if (result<0) return 0;
    approach_poll();
    return 1;
}

/* 1CA60 with the clock due: 1CC96 decodes the next block into DBD6
   and 1CC4E releases it. Returns 0 once 1CC85 reports the end. */
static int step_film(void)
{
    int result=movie_next(&film,back,film_colours);
    if (result<0) return -1;
    if (result) ++shown;
    approach_poll();
    if (!fill_film()) return -1;
    return result && !movie_finished(&film);
}

/* 137FF opens 487E, 150A5 reopens DC00. */
static int reopen_film(unsigned frame)
{
    unsigned id=clip<0 ? session_tail.flight_film : runtime.films.current;
    restart=!open_film(id,frame);
    return !restart;
}

/* 1CA60. The port clock gives the frame due; the stream only ever
   moves forward. Port: a clock that runs back (a new view at zero),
   a view without a film or a failed 1CA1B reopens it here. */
static int advance_film(unsigned frame)
{
    if ((clip<0 || restart || frame<film_start+shown) && !reopen_film(frame)) return -1;
    if (!fill_film()) return -1;
    while (film_start+shown<frame) {
        int result=step_film();
        if (result<=0) return result;
    }
    return 1;
}

/* 14AFD. Copy the 152 rows of DBD6 to the front page DBD8. Port:
   colour 199 shows the sky that DOS keeps in those registers. */
static void present_film(uint8_t *screen)
{
    for (int i=0;i<320*152;++i)
        screen[i]=back[i]==199 ? sky[i] : back[i];
}

/* 14EC6. The transport sets the base film at 142AA or 142FF.
   MNT2 climbs from low to high terrain, MNT4 descends. */
void flight_next_clip(unsigned terrain)
{
    uint16_t next=session_tail.flight_film;
    if (next>=MNT1) {
        uint16_t current=runtime.films.current;
        if ((terrain&15)>=8) {
            next=current<=MNT1 || current==MNT4 ? MNT2 : MNT3;
        } else if (current>MNT1) {
            next=MNT4;
            if (current>MNT3)
                session_tail.flight_film=next=MNT1; /* 14EE9 */
        }
    }
    runtime.films.next=next;
}

static Position project_at(Position point,Position focus,int x,int y)
{
    int dx = (int16_t)(point.x - focus.x);
    int product = dx * latitude[abs(point.y)][1] * 2;
    Position at = {x + (product >= 0 ? product/65536 : -((-product + 65535)/65536)),
                   y + point.y - focus.y};
    return at;
}

static Position project(Position point)
{
    return project_at(point,centre,260,31);
}

/* 162D6. Projection can fail even after recentering at a polar limit. */
static int on_inset(Position p)
{
    return p.x>=MAP_X && p.x<MAP_X+MAP_W && p.y>=MAP_Y && p.y<MAP_Y+MAP_H;
}

static int mark(uint8_t *screen, unsigned *palette, Position p, int icon, int w, int h)
{
    if (!on_inset(p)) return 1;
    return sprite_draw(icons,icon_size,icon,screen,palette,p.x-w/2,p.y-h/2);
}

/* 14988 and 149A0. The map is a scratch surface. Rebuild it only
   when the view changes, with the destination above all other sites. */
static int redraw_inset(unsigned *palette,Position player)
{
    /* 149D9. A negative display mode delegates to the active map. */
    if (session.display_flags&128) {
        if (session.map_redraw==0x5a9a) return play_map(0);
        if (session.map_redraw==0x4377) return play_pan(4)>0;
        /* 49A0 selects the inset even from the indirect branch. */
    }
    centre = player;
    if (centre.y < -59) centre.y = -59;
    if (centre.y > 59) centre.y = 59;
    centre_set = 1;
    for (int row = 0; row < MAP_H; ++row) {
        int y = centre.y + row - 27;
        uint8_t *dst = select_scratch_buffer() + (MAP_Y + row)*320 + MAP_X;
        map_terrain_row(dst,centre.x,y,MAP_W);
    }
    for (int id = 1; id <= 70; ++id) {
        const Site *site=&world.sites[id-1];
        Position point = {site->longitude,site->latitude};
        if (!site->region || site->region==255 || (site->flags&128) || abs(point.y)>98) continue;
        int type = (site->type>=32)+(site->type>=33)+(site->type>=40)+(site->type>=48);
        static const int w[] = {8,13,7,10,12}, h[] = {5,13,5,10,12};
        Position at = project(point);
        int sprite=!type && !map_contact(id) ? 63 : 58+type;
        if (!mark(select_scratch_buffer(),palette,at,sprite,w[type],h[type])) return 0;
    }
    const Site *target=&world.sites[route-1];
    Position destination={target->longitude,target->latitude};
    if (abs(destination.y)<=98 && !mark(select_scratch_buffer(),palette,project(destination),46,3,3)) return 0;
    /* 14A5A. Clip the origin of each three-pixel trail sprite. */
    for (int i=0;i<trail_count;++i) {
        Position p=project(track[(trail_next+TRAIL-trail_count+i)%TRAIL]);
        if (p.x<=204 || p.x>=315 || p.y<=4 || p.y>=59) continue;
        if (!mark(select_scratch_buffer(),palette,p,47,3,3)) return 0;
    }
    return 1;
}

/* 14A1A. Hidden maps still accumulate positions at 14A00. */
int draw_last_flight_marker(void)
{
    if ((session.flight_map&128) || !trail_count || !centre_set) return 1;
    Position last=track[(trail_next+TRAIL-1)%TRAIL];
    return mark(select_scratch_buffer(),colours,project(last),47,3,3);
}

/* 14A00. The 14F3D..14F43 pair precedes even an arrival or a
   companion reaction which prevents the 14F5C inset update. */
void record_flight_position(void)
{
    trail_step=session.flight_progress;
    track[trail_next]=(Position){world.longitude,(int8_t)world.mode};
    trail_next=(trail_next+1)%TRAIL;
    if (trail_count<TRAIL) ++trail_count;
}

/* 14F5C. Project the current position and defer scrolling one step. */
static int navigation(uint8_t *screen, unsigned *palette, Position player, int step)
{
    int moved=step!=last_step && last_step>=0 && step>1;
    /* Port: frame-driven travel can advance without travel_step. Run
       14F3D..14F43 here only for steps not yet recorded by the simulation. */
    if (moved && trail_step!=step) {
        if (!draw_last_flight_marker()) return 0;
        record_flight_position();
    }
    last_step=step;
    if (session.flight_map&128) return 1;
    if (!centre_set || (moved && session.flight_map)) {
        /* 14AAD recentres on reopening, but only a movement update
           at 14F65 consumes the pending scroll bit. */
        if (moved) session.flight_map=0;
        if (!redraw_inset(palette,player)) return 0;
        if ((session.display_flags&128) && session.map_redraw!=0x49a0) return 1;
    }
    if (moved) {
        Position p=project(player);
        /* 14F76. A point outside the viewport skips even the margin
           test. Only a visible point in the outer band requests a pan. */
        if (on_inset(p)) {
            if (p.x<214 || p.x>=306 || p.y<10 || p.y>=54) session.flight_map=1;
            else if (!world.flight_panel_lock && !mark(select_scratch_buffer(),palette,p,48,3,3)) return 0;
        }
    }
    static const PanelBounds rect={MAP_X,MAP_Y,MAP_X+MAP_W,MAP_Y+MAP_H}; /* 1492 */
    if (!copy_scratch_rectangle_to_back(screen,select_scratch_buffer(),&rect)) return 0; /* 14B35 */
    for (int i = 0; i < 4; ++i) {
        uint8_t c = (uint8_t)(246 + i*2);
        memset(screen + 320*i + 200+i,c,120-2*i);
        memset(screen + 320*(63-i) + 200+i,c,120-2*i);
        for (int y=i; y<64-i; ++y)
            screen[y*320+200+i] = screen[y*320+319-i] = c;
    }
    return 1;
}

int flight_skip_enabled(void)
{
    /* 12FD7 copies the same command flags for both modes of travel. */
    return !danger_skip_locked();
}

/* 12FD7, the flight branch of 12EFB build_location_commands: Skip 21FC
   (whose high byte 141CC locks), or while exploring (11CB) Back to
   starting point 2200 and from stage 32h Towards nearest place 2204,
   then Change destination 21F8 and a zero text word. */
MenuEntry *append_flight_commands(MenuEntry *di)
{
    const MenuEntry *si=&ui.skip_destination;
    if (world.exploration) {
        si=&ui.back_to_start;
        if (world.stage>=0x32) {
            *di++=*si;
            si=&ui.nearest_place;
        }
    }
    *di++=*si;
    *di++=ui.change_destination;
    di->text=0;
    return di;
}

/* 12EB2 prepare_location_panel while flying: 12ED0 builds the commands,
   12ED8 skips the characters and 12EF2 installs 1F0E (1D397 draws it). */
void install_flight_commands(void)
{
    if (session.scripted_scene) {
        set_scripted_scene_menu();                        /* 12EBF */
        return;
    }
    dialogue_place(world.location);                       /* 12EC9 12ECD */
    ui.room_menu_header.page=0;
    append_flight_commands(ui.active_menu);
    int hidden=(uint16_t)runtime.pointer_y>=0x74;         /* 12EDD */
    if (hidden) hide_cursor();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
    if (hidden) show_cursor();                            /* 12EE5 */
}

/* 1416E..14177, after a sighting's 1416B apply_flight_destination: 14171
   build_location_commands rebuilds 1F0E from its first page (exploring ends, so Skip
   returns), 14174 configure_room_arrows installs the flight panel at 1B8E
   (the next hud_draw paints it) and 14177 refresh_command_menu draws the
   top menu's rows. */
void rebuild_flight_commands(void)
{
    ui.room_menu_header.page=0;                /* 12EFD */
    append_flight_commands(ui.active_menu);
    /* 12FFB..1301D: the blank panel 1D1E, or 1D72 while exploring. */
    ui.active_panel=!world.battle && !world.flight_panel_lock && world.exploration ?
                    steering_panel : empty_panel;
    refresh_command_menu();                    /* 14177 */
}

/* The text words of 12FD7's entries. */
const unsigned *flight_commands(void)
{
    static unsigned list[5];
    MenuEntry entries[4];
    append_flight_commands(entries);
    memset(list,0,sizeof list);
    for (int i=0;entries[i].text;++i) list[i]=entries[i].text;
    return list;
}

/* 150A5 and 13802 call 1CA1B at once, so a DC02 that 14EC6 sets
   afterwards survives until 1CB61. */
void flight_restart_film(unsigned elapsed_ms)
{
    reopen_film(elapsed_ms/flight_frame_ms());
}

/* 14ABE and 137F4. Reopen the initial terrain film and recenter
   the map without losing the world clock, trail or worm pose. */
void flight_resume(void)
{
    clip=-1;
    center_map_on_player();    /* 1498E 15B5D */
    session.map_redraw=0x49a0; /* 1499A */
    centre_set=0;
    session.flight_map=0;
    /* 14AC4 runs after the complete view transfer in continue_flight. */
}

/* The view rect of a flight frame: 14F24 update_hnm and the map inset
   (14F3D draw_last_flight_marker, 14F65 redraw_flight_map_or_callback,
   14F9E) draw into the view and 1DBE3/present_view_rect show it. The
   panel, 1D72's items and 1F0E's rows below stay as 1D72B and 1D397
   drew them. */
static int view_frame(uint8_t *screen, unsigned *palette, unsigned elapsed_ms)
{
    int id = travel_destination(), step = session.flight_progress;
    Position player = {world.longitude,(int8_t)world.mode};
    if (!id || !screen || !palette || !world_map || abs(player.y)>96) return 0;
    if (!route || step < last_step) {
        reset_flight_view();
        if (!load_art(palette)) return 0;
        session.map_redraw=0x49a0;
        session.flight_map=0;
    }
    if (route!=id || (step==1 && last_step==0)) centre_set=0;
    route=id;
    last_elapsed=elapsed_ms;
    memcpy(palette,colours,sizeof colours);
    if (!room_sky(palette,(int)game_sky(),1)) return 0;
    int riding=(world.flight&3)==2;
    unsigned frame=elapsed_ms/flight_frame_ms();
    if (advance_film(frame)<=0) return 0;
    present_film(screen);
    if (riding && !flight_worm_frame(screen,palette,frame)) return 0;
    return navigation(screen,palette,player,step);
}

/* Port compositing: a film frame here covers all 152 view rows, while
   DOS's panel trim (sprite 15 at 126,148, the centrepiece at 150,137
   and the 1AE4 items) reaches up into rows 137-151 and stays on top of
   the frame. Repaint only that trim, from a scratch page, and keep the
   panel and 1F0E's rows below 152 as they were drawn (the decoded frame
   also spills a few rows past 152). */
int flight_view(uint8_t *screen, unsigned *palette, unsigned elapsed_ms)
{
    static uint8_t scratch[320*200], panel[320*48];
    memcpy(panel,screen+320*152,sizeof panel);
    if (!view_frame(screen,palette,elapsed_ms)) return 0;
    memcpy(scratch,screen,sizeof scratch);
    if (!hud_draw(scratch,palette,0,0)) return 0;
    memcpy(screen+320*137,scratch+320*137,320*15);
    memcpy(screen+320*152,panel,sizeof panel);
    return 1;
}

/* A whole flight screen: the view, then the panel with 1D72 (1D72B,
   12FFB configure_room_arrows) and the top table's rows as 1D397
   refresh_command_menu draws them (1F0E once 12EF2 installs it, or a
   remark's 1F92/1F9E). */
int flight_draw(uint8_t *screen, unsigned *palette, unsigned elapsed_ms)
{
    if (!view_frame(screen,palette,elapsed_ms) || !hud_draw(screen,palette,0,0)) return 0;
    if (screen==page) refresh_command_menu();
    return 1;
}

/* 14AC4 clear_flight_panel_lock. */
void clear_flight_panel_lock(void)
{
    world.flight_panel_lock=0;
}

/* 14ACA suspend_flight_view: 14F13 then skips the flight updates and
   12FFB shows the blank panel 1D1E instead of 1D72. */
void suspend_flight_view(void)
{
    world.flight_panel_lock=1;
}

/* 15119 turn_ornithopter: AL onto the bearing 11C7, and 11CC restarts. */
static void turn_ornithopter(int8_t al)
{
    world.bearing=(uint8_t)(world.bearing+al);
    world.latitude_fraction=0x80;
}

/* 14AD0 (AH FCh) and 14AD7 (AH 4), the side items of 1D72. 14AE9
   noop_before_flight_turn returns at once; 14ADC shifts the buttons and
   turns only while the left one is down, setting 11C8 at 14AE0 first.
   DOS has no pass of 1D815 during the launch (14754
   start_transport_departure plays the 33 poses in its own
   call_with_minimum_delay loop), so no press reaches 1D72 before the
   first world step. */
int turn_flight_item(int8_t ah,uint8_t buttons)
{
    if ((world.flight&3)==1 && !session.flight_progress) return 0; /* Port: the launch */
    if (!(buttons&1)) return 0;          /* 14ADC shr al,1 */
    world.manual_heading=1;              /* 14AE0 */
    turn_ornithopter(ah);                /* 14AE7 */
    return 1;
}

/* 148E5, 15E4F. Villages and the enemy palace show the aircraft
   descending from the right. Ordinary forts have their own HNM. */
int flight_landing_animation(void)
{
    return (world.current_type>=33 && world.current_type<40) || world.current_type>=48;
}

static int land_aircraft(uint8_t *screen,unsigned *palette,unsigned age)
{
    /* 148E9..148FA. FFh suppresses parked aircraft at 13A32.
       Save the exterior once, before pose 31, for 14822 to restore. */
    static uint8_t backdrop[320*200];
    if (!age) {
        session.aircraft_pose=0xff;
        session.aircraft_x=0; /* 137B8 */
        if (!location_draw(backdrop,palette,world.site,1,ROOM_BACKDROP)) return -1;
    }
    unsigned pose=age/LAUNCH_FRAME_MS;
    if (pose) poll_pending_music(); /* 14816, CL=-1 */
    if (pose>=32) {
        session.aircraft_pose=0; /* 1490C */
        return 0;
    }
    session.aircraft_pose=(uint8_t)(31-pose); /* 148FD, 14907 */
    if (session.aircraft_pose==13) play_release_loop(); /* 1483C */
    /* 14874 enters the parked loop at 13A73, consuming its first
       iteration before drawing. 14FDC already returned this craft. */
    int parked=session.available_equipment[1];
    if (parked) --parked;
    uint8_t view[320*200];
    memcpy(view,backdrop,sizeof view);
    if (!room_land_aircraft(view,palette,world.current_type,parked,session.aircraft_pose)) return -1;
    memcpy(screen,view,320*152);
    if (session.sky_delay) step_sky_transition(); /* 14885 after 1487B */
    return 1;
}

/* 1488A. After reaching the destination, leave the map hidden and
   let the terrain loop descend to MNT1, whose block 60 (22 for the
   palace) queues the destination film. 148D1 follows its last frame. */
int flight_approach(uint8_t *screen,unsigned *palette,unsigned elapsed_ms)
{
    if (!route || clip<0) return 0;
    if (world.current_type>32) {
        if (!landing) {
            landing=1;
            landing_start=elapsed_ms;
            landing_next=0;
        }
        unsigned age=elapsed_ms-landing_start;
        if (flight_landing_animation()) {
            /* 147FB with CL=-1. Process each crossed pose exactly once,
               including both sound and sky callbacks on late paints. */
            while (landing_next<=age/LAUNCH_FRAME_MS) {
                int drawn=land_aircraft(screen,palette,landing_next*LAUNCH_FRAME_MS);
                if (drawn<=0) return drawn;
                ++landing_next;
            }
            return 1;
        }
        /* 148DD 1C8FB plays movie 9 at once, without the MNT1 join,
           until 1C916 1CC85 reports its end. */
        unsigned index=age/FLIGHT_FRAME_MS;
        if (landing==1) {
            landing=2;
            if (!open_film(FORT_VIEW,0)) return -1;       /* 1C8FF */
        }
        int result=1;
        while (result>0 && shown<index) result=step_film(); /* 1C90B */
        if (result<0) return -1;
        present_film(screen);                             /* 1C910 */
        if (!movie_finished(&film)) return 1;
        close_flight_film();                              /* 1C91E */
        --session.room_state;                             /* 148E3 */
        return 0;
    }
    if (approach==CRUISE) {
        session.flight_map=0x80;                          /* 1489D */
        landing_film=world.current_type==32 ? PALACE_VIEW : SIET;
        approach=JOINING;
    }
    unsigned frame=elapsed_ms/FLIGHT_FRAME_MS;
    int result=advance_film(frame);
    if (result<0) return -1;
    present_film(screen);
    if (result>0 || approach!=DRAINING || !movie_finished(&film)) {
        last_elapsed=elapsed_ms;
        return 1;
    }
    approach=CRUISE;
    --session.room_state; /* 148D1. The aircraft poses bypass this. */
    return 0;
}

/* 19436 and 14AAD. Reopening the small map recentres it on the player.
   The trail keeps accumulating world positions while it is hidden. */
int flight_toggle(uint8_t *screen,unsigned *palette)
{
    if (!screen || !palette || !route || !(world.flight&3) || world.flight_panel_lock) return 0;
    session.flight_map^=128;
    if (!(session.flight_map&128)) centre_set=0;
    return flight_view(screen,palette,last_elapsed);
}

/* 136AE draws the cabin behind a travelling speaker: 1C2F2 sheet 34h,
   sprite 0 at 0,0 over the composed view, the map inset included. */
int flight_cabin(uint8_t *screen,unsigned *palette)
{
    if (!screen || !palette) return 0;
    size_t length;
    uint8_t *cabin=archive_load("ORNYCAB.HSQ",&length);
    if (!cabin) return 0;
    int ok=sprite_draw(cabin,length,0,screen,palette,0,0);
    palette[0]=0;
    free(cabin);
    return ok;
}

static int on_panel(int x,int y)
{
    return x>=81 && x<241 && y>=45 && y<134;
}

/* 1E0DB, 1E11C. The eight bearings are available only while
   the player marker at 1446B is within the displayed map. */
int flight_pointer_targets(PointerSearch *s)
{
    for (int i=1;i<=70;++i)
        if (markers[i].x) pointer_point(s,markers[i].x,markers[i].y);
    return on_panel(player_at.x,player_at.y);
}

int flight_pick(int x,int y)
{
    int best=0, distance=9;
    if (!on_panel(x,y)) return 0;
    for (int i=1;i<=70;++i) {
        int d=abs(markers[i].x-x)+abs(markers[i].y-y);
        if (d<distance) {
            distance=d;
            best=i;
        }
    }
    return best;
}

int flight_heading(int x,int y)
{
    if (!on_panel(x,y)) return -1;
    if (!on_panel(player_at.x,player_at.y)) return 256; /* DESERT only */
    int dx=x-(player_at.x-2), dy=y-player_at.y;
    if (!dx && !dy) return 0; /* 145B7 ignores the carry from 1514E. */
    return travel_vector_bearing(dx,dy);
}

/* Port: the cockpit clips the latitude returned by 1407E. */
static int panel_position(Position *at)
{
    return get_world_position(&at->x,&at->y) && abs(at->y)<=96;
}

/* 14944 converts the chosen cell back to world coordinates. Panning
   and the varying widths of latitude rows both affect the course. */
int flight_course(int x,int y)
{
    Position here;
    if (!on_panel(x,y) || !panel_position(&here)) return -1;
    int row=panel_centre.y+y-89;
    if (abs(row)>98) return -1; /* Port: reject invalid picker coordinates. */
    int width=2*latitude[abs(row)][1];
    if (!width) return -1;
    int column=(panel_centre.x*width>>16)+x-161;
    column=(column%width+width)%width;
    int bearing=travel_bearing(here.x,here.y,(column<<16)/width,row);
    return bearing<0 ? 0 : bearing; /* 1495A takes AL even on carry. */
}

/* 144AB alternates the icon with the underlying map every 300 ticks. */
int flight_blink(uint8_t *screen,unsigned elapsed)
{
    if (!on_panel(player_at.x,player_at.y)) return 0;
    marker_time+=elapsed;
    int swap=(marker_time/1500)&1;
    marker_time%=1500;
    if (!swap) return 0;
    for (int j=0;j<10;++j) for (int i=0;i<22;++i) {
        int x=player_at.x-13+i, y=player_at.y-10+j;
        if (!on_panel(x,y)) continue;
        uint8_t saved=screen[y*320+x];
        screen[y*320+x]=marker_patch[j][i];
        marker_patch[j][i]=saved;
    }
    return 1;
}

/* 143D6, 1434F and 1445D. The departure panel shows a wider map than
   the in-flight window, with its own origin and 22x10 aircraft marker. */
static int draw_panel(const uint8_t *panel,size_t length,uint8_t *screen,
                      unsigned *palette,int bearing)
{
    /* 143A2 tests 473E. The worm picker (0) keeps the desert visible
       around DS:149C. Only the aircraft picker draws the cockpit. */
    if (!session.cockpit_picker) {
        if (!prepare_worm() || !sprite_draw(panel,length,0,screen,palette,320,0)) return 0;
        for (int i=1;i<=4;++i) {
            uint8_t ink=(uint8_t)(254-2*i);
            int x=81-i,y=45-i,w=160+2*i,h=89+2*i;
            memset(screen+y*320+x,ink,w);
            memset(screen+(y+h-1)*320+x,ink,w);
            for (int row=y+1;row<y+h-1;++row) {
                screen[320*row+x]=ink;
                screen[320*row+x+w-1]=ink;
            }
        }
        for (int y=33;y<41;++y) memset(screen+y*320+77,245,168);
    } else {
        /* 143CC. Outside a battle 138B4 draws the room sky strips. */
        if (!world.battle && !location_sky(screen,palette,1)) return 0;
        memcpy(palette,colours,sizeof colours);
        if (!room_sky(palette,(int)game_sky(),1)) return 0;
        for (int i=0;i<2;++i) {
            const SpritePlacement *p=&cockpit_panels[i];
            if (!sprite_draw(panel,length,p->sprite,screen,palette,p->x,p->y)) return 0;
        }
    }
    if (bearing==-1) {
        char warning[256];
        if (!sprite_draw(panel,length,2,screen,palette,79,45) ||
            !text_read(0,191,0,warning,sizeof warning)) return 0;
        int y=78;
        for (char *line=warning;line;) {
            char *next=strchr(line,'\n');
            if (next) *next++=0;
            text_draw(screen,102,y,12,line);
            y+=10;
            line=next;
        }
        return 1;
    }
    Position player, focus=panel_centre;
    if (!panel_position(&player)) return 0;
    if (focus.y>42) focus.y=42;
    if (focus.y< -42) focus.y=-42;
    panel_centre=focus;
    uint8_t map[320*152];
    for (int row=0;row<89;++row) {
        int y=focus.y+row-44;
        uint8_t *out=map+(45+row)*320+81;
        map_terrain_row(out,focus.x,y,160);
    }
    memset(markers,0,sizeof markers);
    for (int i=1;i<=70;++i) {
        const Site *site=&world.sites[i-1];
        Position point={site->longitude,site->latitude};
        if (!site->region || site->region==255 || (site->flags&128) || abs(point.y)>96) continue;
        Position at=project_at(point,focus,161,89);
        if (!on_panel(at.x,at.y)) continue;
        markers[i]=at;
        int type=(site->type>=32)+(site->type>=33)+(site->type>=40)+(site->type>=48);
        static const int w[]={8,13,7,10,12}, h[]={5,13,5,10,12};
        int sprite=!type && !map_contact(i) ? 63 : 58+type;
        if (!sprite_draw(icons,icon_size,sprite,map,palette,
                         at.x-w[type]/2,at.y-h[type]/2)) return 0;
    }
    /* 15B93 installs DS:149C as a half-open clip rectangle. */
    static const PanelBounds cockpit_clip={81,45,241,134};
    if (!present_clip_rectangle(screen,map,&cockpit_clip)) return 0; /* 14399 */
    player_at=project_at(player,focus,161,89);
    if (bearing!=FLIGHT_SELECT) {
        int dx,dy;
        travel_vector(bearing,&dx,&dy);
        for (int i=9;i<=80;i+=3) {
            int x=player_at.x+i*dx/32, y=player_at.y+i*dy/32;
            if (!on_panel(x,y)) break;
            screen[y*320+x]=254;
        }
    }
    /* 14358/14386 draw list 14C0 only when 473E is set. */
    if (session.cockpit_picker && !sprite_draw(panel,length,2,screen,palette,79,45)) return 0;
    marker_time=0;
    if (on_panel(player_at.x,player_at.y)) {
        int x=player_at.x-13, y=player_at.y-10;
        for (int j=0;j<10;++j) memcpy(marker_patch[j],screen+(y+j)*320+x,22);
        if (!sprite_draw(icons,icon_size,76,screen,palette,x,y)) return 0;
        for (int j=0;j<10;++j) for (int i=0;i<22;++i)
            if (!on_panel(x+i,y+j)) screen[(y+j)*320+x+i]=marker_patch[j][i];
    }
    if (bearing==FLIGHT_SELECT) return 1;
    char label[80],direction[80];
    if (text_read(0,164,0,label,sizeof label) &&
        text_read(0,218+((bearing+16)&255)/32,0,direction,sizeof direction)) {
        int width=text_width(label);
        if (width+6+text_width(direction)<152) {
            text_draw(screen,85,38,254,label);
            text_draw(screen,91+width,38,254,direction);
        } else text_draw(screen,85,38,254,direction);
    }
    return 1;
}

static int redraw_panel(uint8_t *screen,unsigned *palette,int bearing)
{
    if (!screen || !palette || !map_origin) return 0;
    if (!icons && !load_art(palette)) return 0;
    size_t length;
    uint8_t *panel=archive_load("ORNYPAN.HSQ",&length);
    if (!panel) return 0;
    int ok=draw_panel(panel,length,screen,palette,bearing==FLIGHT_SELECT ? bearing : (uint8_t)bearing);
    palette[0]=0;
    free(panel);
    return ok;
}

int flight_panel(uint8_t *screen,unsigned *palette,int bearing)
{
    center_map_on_player();    /* 15B5D */
    if (!panel_position(&panel_centre)) return 0;
    session.map_redraw=0x4377; /* 14346 */
    return redraw_panel(screen,palette,bearing);
}

/* 15D50, 15D7E. The picker and flight use different centres and
   clips. Redraw the existing map without recentering on the player. */
int flight_map_visible(int longitude,int latitude0)
{
    if (abs(latitude0)>98) return 0;
    Position point={longitude,latitude0};
    if (session.map_redraw==0x4377) {
        Position at=project_at(point,panel_centre,161,89);
        return on_panel(at.x,at.y);
    }
    return centre_set && on_inset(project(point));
}

int flight_redraw_map(uint8_t *screen,unsigned *palette)
{
    if (session.map_redraw==0x4377) return redraw_panel(screen,palette,FLIGHT_SELECT);
    if (!centre_set || !route || !icons) return 0;
    return redraw_inset(palette,centre);
}

/* 15B05 recentres on Paul. The four arrows move the map using the
   longitude and latitude increments stored at 145E. */
int flight_pan(uint8_t *screen,unsigned *palette,int direction)
{
    static const Position delta[]={{0,-12},{4098,0},{0,12},{-4098,0}};
    if (direction==4) return flight_panel(screen,palette,FLIGHT_SELECT);
    if ((unsigned)direction>=4) return 0;
    panel_centre.x=(uint16_t)(panel_centre.x+delta[direction].x);
    panel_centre.y+=delta[direction].y;
    return redraw_panel(screen,palette,FLIGHT_SELECT);
}

/* Port: enhancement, flight.h. Nothing here but flight_wide_recentre
   writes game state. */
void flight_wide_centre(uint16_t *lon,int *lat)
{
    *lon=(uint16_t)panel_centre.x;
    *lat=panel_centre.y;
}

/* Port: enhancement. 1445D's aircraft is on the page unless 144AB has
   swapped the map back in: drawing it again changes nothing. */
static int aircraft_shown(void)
{
    static uint8_t probe[320*200];
    unsigned own[256]={0};
    if (!on_panel(player_at.x,player_at.y)) return 1;
    int x=player_at.x-13, y=player_at.y-10;
    for (int j=0;j<10;++j) memcpy(probe+(y+j)*320+x,page+(y+j)*320+x,22);
    if (!sprite_draw(icons,icon_size,76,probe,own,x,y)) return 1;
    for (int j=0;j<10;++j) for (int i=0;i<22;++i)
        if (on_panel(x+i,y+j) && probe[(y+j)*320+x+i]!=page[(y+j)*320+x+i]) return 0;
    return 1;
}

/* Port: enhancement. draw_panel's sites and aircraft, unclipped. */
void flight_wide_marks(MapWideVisit *visit,void *context)
{
    if (!visit || !icons || session.map_redraw!=0x4377) return;
    for (int i=1;i<=70;++i) {
        const Site *site=&world.sites[i-1];
        Position point={site->longitude,site->latitude};
        if (!site->region || site->region==255 || (site->flags&128) || abs(point.y)>96) continue;
        Position at=project_at(point,panel_centre,161,89);
        int type=(site->type>=32)+(site->type>=33)+(site->type>=40)+(site->type>=48);
        static const int w[]={8,13,7,10,12}, h[]={5,13,5,10,12};
        int sprite=!type && !map_contact(i) ? 63 : 58+type;
        MapWideMark m={1,MAP_WIDE_CORNER,MAP_WIDE_SITE,(uint16_t)sprite,
                       at.x-w[type]/2,at.y-h[type]/2};
        visit(context,&m);
    }
    if (!aircraft_shown()) return;
    MapWideMark m={1,MAP_WIDE_CORNER,MAP_WIDE_PLAYER,76,player_at.x-13,player_at.y-10};
    visit(context,&m);
}

/* Port: enhancement. flight_pan's redraw with the centre at LON,LAT. */
int flight_wide_recentre(uint8_t *screen,unsigned *palette,uint16_t lon,int lat)
{
    panel_centre.x=lon;
    panel_centre.y=lat;
    return redraw_panel(screen,palette,FLIGHT_SELECT);
}

/* 13644. A warning with no companion uses the blank navigation panel. */
int flight_warning(uint8_t *screen,unsigned *palette)
{
    if (!screen || !palette || !route || !icons) return 0;
    size_t length;
    uint8_t *panel=archive_load("ORNYPAN.HSQ",&length);
    if (!panel) return 0;
    int ok=draw_panel(panel,length,screen,palette,-1);
    palette[0]=0;
    free(panel);
    return ok;
}

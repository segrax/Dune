/* Port: enhancement, enhance.h. The strategy map's zoom, on the window
   only. The frame of the map (the border ring, the HUD's centrepiece at
   150,137 and the panel below) keeps its 1x place and size; the map
   inside the ring, 312x144 from 4,4, shows a part of the planet SCALE
   times finer, from the whole planet to 4x.

   The zoomed map is drawn whole each paint, never pasted from the
   page: zoomed in, map.c's backdrop (terrain, vegetation, sites and
   the player as the page has them); below 1x, where the viewport's
   edge would show, map_wide's terrain and the same sprites by DOS's
   rules over the whole map; then the
   troops of the page's moving sprite list and the troops that list
   would hold were the page the whole planet (map_wide_marks), their
   sequences stepped with the list's, the window repainted at each step
   (map_wide_marker_clock) as the page is for the entries it moves. The
   panels over the map (the inset, a popup, the instructions) and the
   transitions keep their 1x size and place, a popup moved beside its
   site and kept inside the ring.

   A mouse message over the zoomed map is moved to the 1x point that
   shows the same map pixel, so every DOS routine reads the coordinates
   it would at 1x; over the frame and the panels the point is the 1x
   picture's. Where the 1x page has a panel or the centrepiece over that
   map pixel the pointer stops beside it and a press is ignored. Beyond
   the detail viewport (below 1x) the game sees the nearest map point
   inside it, and a left click centres the detail map on the spot
   (play_map_recentre, the scroll's redraw) with the spot still under
   the pointer.

   The wheel zooms around the pointer. A middle-button drag pans the
   zoomed view. A right-button drag over the map (past THRESHOLD
   picture pixels) pans too: zoomed in it moves the view, at 1x and
   below it moves the detail centre so the grabbed spot stays under the
   pointer, redrawing at most every AIM_MS and on the release. A right
   press that does not drag reaches the game on its release, as DOS's.
   The cursor-block arrows (not the keypad) do the same while held:
   zoomed in they pan the view, at 1x and below they move the detail
   centre. Off the strategy screen (a troop's conversation, a room) and
   over the globe the picture is 1x; the zoom and the view come back
   with the map.

   A troop's report (and the equipment panel beside it) keeps its 1x
   size and place over the zoomed map, as the other panels do, and its
   opening is the 1x picture's. A click on the map reaches the game at
   the 1x point, so a marker opens its report and an empty spot ends it
   as in DOS; at 1x and below a pan of the detail centre ends it, as
   DOS's arrows do (play_map_recentre).

   The dispatch inset (4710, the route map of a send: the prospector's,
   a chief's) zooms with a zoom and a view of its own over the strategy
   map, which stays as zoomed as it was behind it with the report and
   the inset's 1x panel (its frame and legend) over it. Its body is the
   160x89 at the corner's 5,7 about its centre 1980/1982, a quarter of
   the detail map's scale as the picker's, drawn from MAP2's regions
   (map_wide_regions) with its sites, the detail map's outline, the
   chief's target and the route (map_wide_inset_marks). The wheel,
   the drags and the arrows work over the body as over the picker's map,
   moving the inset's centre through 1542F (play_inset_recentre), so the
   report and the march prompt stay. Zoomed, the site a left click would
   pick is ringed (ring_pick). Beyond the body every click is the 1x
   picture's, as DOS's: outside the inset it cancels the send.

   The destination picker (the ornithopter's or the worm's, flight.c's
   draw_panel) zooms the same way, with a zoom and a view of its own:
   its map is the 160x89 at 81,45 (DS:149C) about the centre
   panel_centre at 161,89, one pixel a sample and a latitude row, a
   quarter of the detail map's scale, so map_wide's terrain serves it at
   4x. The marks are draw_panel's sites and 1445D's blinking aircraft
   (flight_wide_marks); the cockpit's ORNYPAN sprite 2 over the map
   keeps its 1x place, the aircraft above it; the sprites keep their
   1x size zoomed in. Panning and the clicks
   beyond the map move panel_centre (within draw_panel's +-42) through
   flight_pan's redraw (play_destination_recentre).

   A group of troops is picked on the strategy map at any zoom: a left
   press on the map, not on a troop's marker, is held back as the right
   press is; dragged past THRESHOLD it draws a box, and on the release
   the player's troops whose markers (map_wide_marks, the 1x page's
   entries alone at 1x) lie inside it are the group, ringed while it
   lasts. A press that does not drag reaches the game on its release.
   With a group, a left press on a site (map_wide_site_at, the nearest
   sietch or palace about the pointer) sends each of its troops there
   through the game's own send (play_group_move), one by one; the title
   tells how many marched and how many stayed. Esc, a right click that
   does not drag, leaving the map or F2 clears the group. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map_zoom_win.h"
#include "input_win.h"
#include "enhance.h"
#include "archive.h"
#include "flight.h"
#include "hud.h"
#include "map.h"
#include "map_wide.h"
#include "play.h"
#include "sprite.h"
#include "world.h"

enum {
    MAP_ROWS=152, SCALE=4, WIDE=320*SCALE, HIGH=200*SCALE, MAP_HIGH=MAP_ROWS*SCALE,
    HEAD_L=150, HEAD_T=137, HEAD_R=170, HEAD_B=148, /* the centrepiece over the strategy map */
    THRESHOLD=3, AIM_MS=30
};

/* The map inside its frame: L,T, W by H on the page. Page point OX,OY
   is map_wide's picture pixel 160,76 and a page pixel K of its pixels;
   the centre's latitude stays within LIMIT; the arrows pan SPEED
   picture pixels a second. */
enum { STRATEGY, PICKER, INSET, MAPS };
typedef struct { int l, t, w, h, ox, oy, k, limit, speed; } Map;
static Map maps[MAPS]={
    {4,4,312,144,160,76,1,75,160},  /* the detail viewport inside the ring */
    {81,45,160,89,161,89,4,42,80},  /* the picker's DS:149C */
    {80,22,160,89,160,66,4,42,80}   /* the dispatch inset's body, moved with 4710 (inset_geometry) */
};
static int which=STRATEGY;
static const Map *g=&maps[STRATEGY];
#define CL (g->l*SCALE)
#define CT (g->t*SCALE)
#define CR ((g->l+g->w)*SCALE)
#define CB ((g->t+g->h)*SCALE)

/* steps[0] is replaced by the zoom that shows the whole planet. */
static const double steps[]={0.2,0.25,0.35,0.5,0.75,1,1.5,2,3,4};
enum { STEPS=sizeof steps/sizeof *steps, ONE=5 };

static int step=ONE;          /* steps[step] is the zoom */
static double left=4, top=4;  /* the map pixel at the view's top left corner */
static struct { int step; double left, top; } kept[MAPS]={{ONE,4,4},{ONE,81,45},{ONE,80,22}};
static int shown;             /* the last paint zoomed */
static int wheel;             /* the wheel's part of a notch */
static int middle;            /* a middle drag */
static double grab_x, grab_y;
static int swallowed;         /* MK_LBUTTON, MK_RBUTTON: a press kept from the game */
static int replaying;         /* a right press given back to the game */
static int zoom_cursor_drawn, zoom_cursor_x, zoom_cursor_y, game_x, game_y;
static unsigned zoom_cursor_shape;

/* The right button held over the map, and the drag it may become. */
static struct {
    int held, dragging, located, pending;
    WPARAM key;
    LPARAM param;
    double u, v, x, y;        /* the press's picture point, its map pixel */
    uint16_t lon, aim_lon;    /* the spot grabbed, the centre wanted */
    int lat, aim_lat;
    ULONGLONG aimed;
} right;

/* The left button held over the strategy map, the box it may become,
   and the group the box picked (by troop number), with the last order's
   count of troops that marched and that stayed. */
static struct {
    int held, dragging, replaying;
    WPARAM key;
    LPARAM param;
    double u, v, du, dv;      /* the press's picture point, the pointer's */
    uint8_t chosen[68];
    int count, sent, stayed;
} group;
static char group_title[80];
static int group_retitle;

/* The window title's part for the group, changed only when its text is. */
static void group_text(void)
{
    char text[sizeof group_title]="";
    if (group.count) {
        int n=snprintf(text,sizeof text," - group of %d troop%s",group.count,group.count==1 ? "" : "s");
        if (n>0 && (size_t)n<sizeof text && (group.sent || group.stayed))
            snprintf(text+n,sizeof text-(size_t)n,": %d sent, %d stayed",group.sent,group.stayed);
    }
    if (strcmp(text,group_title)) {
        strcpy(group_title,text);
        group_retitle=1;
    }
}

static void group_clear(void)
{
    group.held=group.dragging=0;
    if (!group.count) return;
    memset(group.chosen,0,sizeof group.chosen);
    group.count=group.sent=group.stayed=0;
    group_text();
}

const char *map_zoom_title(void)
{
    return group_title;
}

int map_zoom_title_changed(void)
{
    int changed=group_retitle;
    group_retitle=0;
    return changed;
}

/* The arrows taken from the game while held: 1 up, 2 right, 4 down, 8 left. */
static struct {
    unsigned held;
    ULONGLONG clock, aimed;
    double x, y;              /* map pixels still to move the centre */
} arrows;

/* Everything held or under way lets go. */
static void let_go(void)
{
    shown=middle=wheel=0;
    right.held=right.dragging=right.pending=0;
    arrows.held=0;
    group.held=group.dragging=0;
}

static void reset(void)
{
    for (int m=0;m<MAPS;++m) {
        kept[m].step=ONE;
        kept[m].left=maps[m].l;
        kept[m].top=maps[m].t;
    }
    step=ONE;
    let_go();
    group_clear();
    left=g->l;
    top=g->t;
}

/* Map pixel X,Y (the page's) as map_wide's picture pixel, and back. */
static double wide_x(double x) { return which==STRATEGY ? x : 160+g->k*(x-g->ox); }
static double wide_y(double y) { return which==STRATEGY ? y : 76+g->k*(y-g->oy); }
static double page_x(double x) { return which==STRATEGY ? x : g->ox+(x-160)/g->k; }
static double page_y(double y) { return which==STRATEGY ? y : g->oy+(y-76)/g->k; }

static int head(double x, double y)
{
    return which==STRATEGY && x>=HEAD_L && x<HEAD_R && y>=HEAD_T && y<HEAD_B;
}

static void centre(uint16_t *lon, int *lat)
{
    if (which==PICKER) flight_wide_centre(lon,lat);
    else if (which==INSET) map_wide_inset_centre(lon,lat);
    else map_wide_centre(lon,lat);
}

/* The scroll's redraw, the picker's or the inset's, at a new centre. */
static int recentre_at(uint16_t lon, int lat)
{
    if (which==INSET) return play_inset_recentre(lon,lat);
    return which==PICKER ? play_destination_recentre(lon,lat) : play_map_recentre(lon,lat);
}

/* The planet's extent in map pixels; 0 without the map. */
static int planet(double *x0, double *y0, double *x1, double *y1)
{
    int l,t,w,h,lat;
    uint16_t lon;
    centre(&lon,&lat);
    if (which==INSET) {   /* the regions are in page pixels already */
        if (!map_wide_regions(lon,lat,&l,&t,&w,&h)) return 0;
        *x0=g->ox+l;
        *y0=g->oy+t;
        *x1=*x0+w;
        *y1=*y0+h;
        return 1;
    }
    if (!map_wide_terrain(lon,lat,&l,&t,&w,&h)) return 0;
    *x0=page_x(l);
    *y0=page_y(t);
    *x1=page_x(l+w);
    *y1=page_y(t+h);
    return 1;
}

/* The zoom that shows the whole planet. */
static double whole(void)
{
    double x0,y0,x1,y1;
    if (!planet(&x0,&y0,&x1,&y1)) return steps[1];
    double z=g->w/(x1-x0), fit=g->h/(y1-y0);
    return fit<z ? fit : z;
}

static double zoom(void)
{
    return step ? steps[step] : whole();
}

/* The lowest step above the whole planet. */
static int lowest(void)
{
    double z=whole();
    int i=1;
    while (i<ONE && steps[i]<=z) ++i;
    return i;
}

/* Map M's zoom and view become the current ones, the current kept. */
static void use(int m)
{
    if (m==which) return;
    kept[which].step=step;
    kept[which].left=left;
    kept[which].top=top;
    which=m;
    g=&maps[m];
    step=kept[m].step;
    left=kept[m].left;
    top=kept[m].top;
}

/* The dispatch inset drawn whole, not opening or closing (4710). */
static int inset_up(void)
{
    int l,t;
    return map_wide_inset(&l,&t);
}

/* The inset's body follows its corner; a view of it moves with it. */
static void inset_geometry(void)
{
    int l,t;
    map_wide_inset(&l,&t);
    Map *m=&maps[INSET];
    int dx=l+5-m->l, dy=t+7-m->t;
    if (!dx && !dy) return;
    m->l+=dx;
    m->t+=dy;
    m->ox+=dx;
    m->oy+=dy;
    if (which==INSET) left+=dx, top+=dy;
    else kept[INSET].left+=dx, kept[INSET].top+=dy;
}

/* The strategy map (with or without a report), the dispatch inset over
   it or the destination picker. Anywhere else, and over the globe, the
   zoom waits at 1x; each map keeps its own zoom and view, the strategy
   map's showing behind the inset. */
static int on_map(void)
{
    if (!enhancements_enabled()) {
        reset();
        return 0;
    }
    int now=play_map_screen() ? (dispatch_open() ? INSET : STRATEGY) : destination_open() ? PICKER : -1;
    if (now!=which) let_go();  /* a conversation, a room: the zoom waits */
    if ((now!=STRATEGY && now!=INSET) || globe_open()) group_clear();  /* off the map */
    if (now<0) return 0;
    if (now==INSET) inset_geometry();
    use(now);
    return now==STRATEGY ? play_on_map() || play_reporting() : 1;
}

void map_zoom_reset(void)
{
    reset();
    zoom_cursor_drawn=0;
}

int map_zoom_shown(void)
{
    return shown && enhancements_enabled();
}

/* The picture zoomed: this map, or behind the inset the strategy map. */
static int zoomed(void)
{
    return step!=ONE || (which==INSET && kept[STRATEGY].step!=ONE);
}

static int active(void)
{
    return shown && on_map() && zoomed();
}

/* Keep the view inside the ring's viewport (on the planet below 1x,
   centred where the planet is the smaller), its edges on the large
   picture's pixels. */
static void clamp(void)
{
    double z=zoom(), unit=SCALE*z, x0=g->l, y0=g->t, x1=g->l+g->w, y1=g->t+g->h;
    if (z<1 && !planet(&x0,&y0,&x1,&y1)) x0=g->l, y0=g->t, x1=g->l+g->w, y1=g->t+g->h;
    double wide=g->w/z, high=g->h/z;
    if (wide>=x1-x0) left=(x0+x1-wide)/2;
    else if (left<x0) left=x0;
    else if (left>x1-wide) left=x1-wide;
    if (high>=y1-y0) top=(y0+y1-high)/2;
    else if (top<y0) top=y0;
    else if (top>y1-high) top=y1-high;
    left=floor(left*unit+0.5)/unit;
    top=floor(top*unit+0.5)/unit;
}

/* Client point P in the window's 320x200 picture; 1 inside it. */
static int picture(RECT view, POINT p, double *u, double *v)
{
    if (IsRectEmpty(&view)) return 0;
    *u=(p.x-view.left+0.5)*320.0/(view.right-view.left);
    *v=(p.y-view.top+0.5)*200.0/(view.bottom-view.top);
    return PtInRect(&view,p);
}

static int in_view(double u, double v)
{
    return u>=g->l && u<g->l+g->w && v>=g->t && v<g->t+g->h;
}

/* The map pixel under picture point U,V, and back. */
static void world_at(double u, double v, double *x, double *y)
{
    double z=zoom();
    *x=left+(u-g->l)/z;
    *y=top+(v-g->t)/z;
}

static void picture_at(double x, double y, double *u, double *v)
{
    double z=zoom();
    *u=g->l+(x-left)*z;
    *v=g->t+(y-top)*z;
}

/* The panels as the zoomed map shows them: each moved by DX,DY large
   pixels, a popup beside its site and inside the ring. */
typedef struct { MapWidePanel p; int dx, dy; } Panel;

static void place(Panel *s)
{
    s->dx=s->dy=0;
    if (s->p.kind!=MAP_WIDE_POPUP || step==ONE) return;
    double u,v;
    picture_at(s->p.x+0.5,s->p.y+0.5,&u,&v);
    s->dx=(int)floor((u-(s->p.x+0.5))*SCALE+0.5);
    s->dy=(int)floor((v-(s->p.y+0.5))*SCALE+0.5);
    int l=s->p.left*SCALE+s->dx, t=s->p.top*SCALE+s->dy;
    int r=s->p.right*SCALE+s->dx, b=s->p.bottom*SCALE+s->dy;
    if (r>CR) s->dx-=r-CR, l-=r-CR;
    if (l<CL) s->dx+=CL-l;
    if (b>CB) s->dy-=b-CB, t-=b-CB;
    if (t<CT) s->dy+=CT-t;
}

static int panels(Panel out[MAP_WIDE_PANELS], int *direct)
{
    MapWidePanel list[MAP_WIDE_PANELS];
    *direct=0;
    if (which!=STRATEGY) return 0;  /* the picker and the inset have none */
    int n=map_wide_panels(list,direct);
    for (int i=0;i<n;++i) {
        out[i].p=list[i];
        place(&out[i]);
    }
    return n;
}

/* Where the game's point X,Y would be the 1x page's panel or the
   centrepiece rather than the map: step to the nearest point beside it,
   one pixel inside the map (5..314 by 5..146 on the strategy map) as
   below. */
static int covered(const Panel *s, int n, int x, int y)
{
    if (head(x,y)) return -1;
    for (int i=0;i<n;++i)
        if (x>=s[i].p.left && x<s[i].p.right && y>=s[i].p.top && y<s[i].p.bottom) return i;
    return -2;
}

static void beside(const Panel *s, int n, int *x, int *y)
{
    for (int k=0;k<4;++k) {
        int i=covered(s,n,*x,*y);
        if (i==-2) return;
        int l=i<0 ? HEAD_L : s[i].p.left, t=i<0 ? HEAD_T : s[i].p.top;
        int r=i<0 ? HEAD_R : s[i].p.right, b=i<0 ? HEAD_B : s[i].p.bottom;
        int to[4][2]={{l-1,*y},{r,*y},{*x,t-1},{*x,b}}, best=-1, gap=0;
        for (int j=0;j<4;++j) {
            int px=to[j][0], py=to[j][1];
            if (px<g->l+1 || px>g->l+g->w-2 || py<g->t+1 || py>g->t+g->h-2) continue;
            int d=abs(px-*x)+abs(py-*y);
            if (best<0 || d<gap) best=j, gap=d;
        }
        if (best<0) return;
        *x=to[best][0];
        *y=to[best][1];
    }
}

/* The game's point X,Y for picture point U,V. */
enum { DIRECT, CONTENT, BLOCKED, OUTSIDE };
static int classify(double u, double v, int *x, int *y)
{
    Panel s[MAP_WIDE_PANELS];
    int direct, n;
    *x=(int)u;
    *y=(int)v;
    if (v>=MAP_ROWS || step==ONE) return DIRECT;
    if (which==INSET && !inset_up()) return DIRECT;  /* opening or closing: its 1x picture */
    n=panels(s,&direct);
    if (direct) return DIRECT;
    double U=u*SCALE, V=v*SCALE;
    for (int i=n;i-->0;)
        if (U>=s[i].p.left*SCALE+s[i].dx && U<s[i].p.right*SCALE+s[i].dx &&
            V>=s[i].p.top*SCALE+s[i].dy && V<s[i].p.bottom*SCALE+s[i].dy) {
            *x=(int)floor((U-s[i].dx)/SCALE);
            *y=(int)floor((V-s[i].dy)/SCALE);
            return DIRECT;
        }
    if (!in_view(u,v) || head(u,v)) return DIRECT;
    double wx,wy;
    world_at(u,v,&wx,&wy);
    int mx=(int)floor(wx), my=(int)floor(wy);
    if (in_view(mx,my)) {
        *x=mx;
        *y=my;
        if (covered(s,n,mx,my)==-2) return CONTENT;
        beside(s,n,x,y);
        return BLOCKED;
    }
    int x0=g->l+1, x1=g->l+g->w-2, y0=g->t+1, y1=g->t+g->h-2;
    *x=mx<x0 ? x0 : mx>x1 ? x1 : mx;
    *y=my<y0 ? y0 : my>y1 ? y1 : my;
    beside(s,n,x,y);
    return OUTSIDE;
}

int map_zoom_point(RECT view, POINT p, int *x, int *y)
{
    double u,v;
    if (!active() || !picture(view,p,&u,&v)) return 0;
    classify(u,v,x,y);
    return 1;
}

/* The game's hover follows the map pixel now under the pointer. */
static void hover(HWND window, WPARAM key, POINT p)
{
    InvalidateRect(window,NULL,FALSE);
    UpdateWindow(window);
    SendMessageA(window,WM_MOUSEMOVE,key,MAKELPARAM(p.x,p.y));
}

static int zoom_wheel(HWND window, RECT view, WPARAM key, LPARAM param)
{
    POINT p={GET_X_LPARAM(param),GET_Y_LPARAM(param)};
    double u,v;
    if (!ScreenToClient(window,&p) || !on_map() || !picture(view,p,&u,&v) || v>=MAP_ROWS) return 0;
    if (which==INSET && (!inset_up() || !in_view(u,v))) return 0;  /* the inset's body alone */
    wheel+=GET_WHEEL_DELTA_WPARAM(key);
    int notches=wheel/WHEEL_DELTA;
    wheel-=notches*WHEEL_DELTA;
    int next=step+notches;
    if (next<0) next=0;
    if (next>=STEPS) next=STEPS-1;
    int low=lowest();         /* no step below the whole planet's */
    if (next>0 && next<low) next=notches<0 ? 0 : low;
    if (next==step) return 1;
    if (u<g->l) u=g->l;
    if (u>g->l+g->w) u=g->l+g->w;
    if (v<g->t) v=g->t;
    if (v>g->t+g->h) v=g->t+g->h;
    double x,y;
    world_at(u,v,&x,&y);
    step=next;
    double z=zoom();
    left=x-(u-g->l)/z;
    top=y-(v-g->t)/z;
    clamp();
    middle=0;
    right.dragging=right.pending=0;
    hover(window,GET_KEYSTATE_WPARAM(key),p);
    return 1;
}

/* A left press beyond the detail viewport: centre it on the spot, which
   then stays under the pointer. Off the planet nothing happens. */
static void recentre(HWND window, POINT p, WPARAM key, double u, double v)
{
    double wx,wy;
    int x,y,lat,lat0;
    uint16_t lon,lon0;
    centre(&lon0,&lat0);
    world_at(u,v,&wx,&wy);
    if (!map_wide_locate((int)floor(wide_x(wx)),(int)floor(wide_y(wy)),lon0,lat0,&lon,&lat)) return;
    if (recentre_at(lon,lat)<=0) {
        InvalidateRect(window,NULL,FALSE);
        return;
    }
    centre(&lon0,&lat0);
    map_wide_project(lon,lat,lon0,lat0,&x,&y);
    double z=zoom();
    left=page_x(x+0.5)-(u-g->l)/z;
    top=page_y(y+0.5)-(v-g->t)/z;
    clamp();
    hover(window,key,p);
}

/* At 1x and below: the detail centre that puts LON,LAT at map pixel
   X,Y, drawn now or, within AIM_MS of the last, at the next chance. */
static void aim(HWND window, int now_too)
{
    ULONGLONG now=GetTickCount64();
    if (!right.pending || (!now_too && now-right.aimed<AIM_MS)) return;
    uint16_t lon0;
    int lat0;
    centre(&lon0,&lat0);
    right.pending=0;
    if (right.aim_lon==lon0 && right.aim_lat==lat0) return;
    right.aimed=now;
    recentre_at(right.aim_lon,right.aim_lat);
    InvalidateRect(window,NULL,FALSE);
}

/* Zoomed in the view follows the pointer. At 1x and below the grabbed
   spot goes where the drag carries it from its place at the press, in
   the map's pixels about the centre (the view below 1x may follow the
   planet's edge as the centre moves). */
static void right_drag(HWND window, double u, double v)
{
    double z=zoom();
    if (step>ONE) {
        left=right.x-(u-g->l)/z;
        top=right.y-(v-g->t)/z;
        clamp();
        InvalidateRect(window,NULL,FALSE);
        return;
    }
    if (!right.located) return;
    double wx=right.x+(u-right.u)/z, wy=right.y+(v-right.v)/z;
    map_wide_aim(right.lon,right.lat,(int)floor(wide_x(wx)),(int)floor(wide_y(wy)),
                 &right.aim_lon,&right.aim_lat);
    if (right.aim_lat<-g->limit) right.aim_lat=-g->limit;
    if (right.aim_lat>g->limit) right.aim_lat=g->limit;
    right.pending=1;
    aim(window,0);
}

/* A right press over the map is held back until it drags or lets go. */
static int right_button(HWND window, UINT message, WPARAM key, LPARAM param,
                        int over, double u, double v)
{
    if (message==WM_RBUTTONDOWN) {
        right.held=right.dragging=right.pending=0;
        if (replaying || !over || !on_map() || input_keys_message() || v>=MAP_ROWS) return 0;
        if (which==INSET && !inset_up()) return 0;
        int x,y;
        int kind=classify(u,v,&x,&y);
        if (!in_view(u,v) || (kind==DIRECT && step!=ONE)) return 0;
        /* At 1x the panels and the centrepiece are the game's; the inset's
           body (in_view above) is the map that pans. */
        if (step==ONE && which!=INSET) {
            Panel s[MAP_WIDE_PANELS];
            int direct, n=panels(s,&direct);
            if (direct || covered(s,n,(int)u,(int)v)!=-2) return 0;
        }
        uint16_t lon0;
        int lat0;
        centre(&lon0,&lat0);
        right.held=1;
        right.key=key;
        right.param=param;
        right.u=u;
        right.v=v;
        world_at(u,v,&right.x,&right.y);
        right.located=map_wide_locate((int)floor(wide_x(right.x)),(int)floor(wide_y(right.y)),
                                      lon0,lat0,&right.lon,&right.lat);
        return 1;
    }
    if (!right.held) return 0;
    if (message==WM_MOUSEMOVE) {
        if (!(key&MK_RBUTTON) || !on_map()) {
            right.held=right.dragging=0;
            aim(window,1);
            return 0;
        }
        if (!right.dragging && fabs(u-right.u)<=THRESHOLD && fabs(v-right.v)<=THRESHOLD) return 1;
        right.dragging=1;
        right_drag(window,u,v);
        return 1;
    }
    if (message==WM_RBUTTONUP) {
        int dragged=right.dragging;
        right.held=right.dragging=0;
        if (dragged) {
            aim(window,1);
            POINT p={GET_X_LPARAM(param),GET_Y_LPARAM(param)};
            hover(window,key,p);
            return 1;
        }
        /* No drag. With a group the click clears it alone. */
        if (group.count) {
            group_clear();
            InvalidateRect(window,NULL,FALSE);
            return 1;
        }
        /* The press reaches the game now, then this release. */
        ++replaying;
        SendMessageA(window,WM_RBUTTONDOWN,right.key,right.param);
        --replaying;
        if (swallowed&MK_RBUTTON) {   /* the press fell beside the map */
            swallowed&=~MK_RBUTTON;
            return 1;
        }
        return 0;
    }
    return 0;
}

static unsigned arrow_bit(WPARAM key)
{
    switch (key) {
    case VK_UP: return 1;
    case VK_RIGHT: return 2;
    case VK_DOWN: return 4;
    case VK_LEFT: return 8;
    }
    return 0;
}

/* The picker, the dispatch inset drawn whole (18858 moves its centre,
   as the arrows here do), or the strategy map with no inset and no drag. */
static int arrows_allowed(void)
{
    MapWidePanel list[MAP_WIDE_PANELS];
    int direct, n;
    if (!on_map()) return 0;
    if (which==PICKER) return 1;
    if (which==INSET) return inset_up();
    n=map_wide_panels(list,&direct);
    if (direct) return 0;
    for (int i=0;i<n;++i)
        if (list[i].kind==MAP_WIDE_INSET) return 0;  /* the inset outside a send */
    return 1;
}

/* A latitude row in map pixels: the arrows' least step of the centre. */
static int row_pixels(void)
{
    return 4/g->k;
}

/* While an arrow is held: zoomed in the view pans the map's speed in
   picture pixels a second; at 1x and below the centre moves as fast,
   redrawn every AIM_MS by the scroll's or the picker's redraw
   (recentre_at). */
static void arrow_tick(HWND window)
{
    static const int keys[4]={VK_UP,VK_RIGHT,VK_DOWN,VK_LEFT};
    /* A release the pause took (pause_tick) lets go too. */
    for (int i=0;i<4;++i)
        if ((arrows.held&1u<<i) && GetAsyncKeyState(keys[i])>=0) arrows.held&=~(1u<<i);
    if (!arrows.held) return;
    if (!arrows_allowed()) {
        arrows.held=0;
        return;
    }
    ULONGLONG now=GetTickCount64();
    double dt=(double)(now-arrows.clock)/1000;
    if (dt>0.1) dt=0.1;
    arrows.clock=now;
    int dx=!!(arrows.held&2)-!!(arrows.held&8), dy=!!(arrows.held&4)-!!(arrows.held&1);
    double z=zoom(), speed=g->speed/z;
    if (step>ONE) {
        left+=dx*speed*dt;
        top+=dy*speed*dt;
        clamp();
        InvalidateRect(window,NULL,FALSE);
        return;
    }
    arrows.x+=dx*speed*dt;
    arrows.y+=dy*speed*dt;
    if (!dx) arrows.x=0;
    if (!dy) arrows.y=0;
    if (now-arrows.aimed<AIM_MS) return;
    int q=row_pixels(), ix=(int)arrows.x, iy=q*(int)(arrows.y/q);
    if (!ix && !iy) return;
    uint16_t lon0,lon;
    int lat0,lat;
    centre(&lon0,&lat0);
    arrows.x-=ix;
    arrows.y-=iy;
    if (!map_wide_locate(160+g->k*ix,76+g->k*iy,lon0,lat0,&lon,&lat)) return;
    if (lat<-g->limit) lat=-g->limit;
    if (lat>g->limit) lat=g->limit;
    if (lon==lon0 && lat==lat0) return;
    arrows.aimed=now;
    recentre_at(lon,lat);
    InvalidateRect(window,NULL,FALSE);
}

/* The cursor-block arrows (extended keys, bit 24) without Ctrl. The
   keypad's arrows, and these with Ctrl, stay DOS's pointer keys. */
static int arrow_key(HWND window, UINT message, WPARAM key, LPARAM param)
{
    unsigned bit=arrow_bit(key);
    if (!bit) return 0;
    if (message==WM_KEYUP) {
        if (!(arrows.held&bit)) return 0;
        arrows.held&=~bit;
        return 1;
    }
    if (arrows.held&bit) return 1;        /* the keyboard's repeat */
    if (!(param&(1L<<24)) || (param&(1L<<30)) || GetKeyState(VK_CONTROL)<0 ||
        !arrows_allowed()) return 0;
    if (!arrows.held) {
        arrows.clock=GetTickCount64();
        arrows.aimed=0;
        arrows.x=arrows.y=0;
    }
    arrows.held|=bit;
    /* The first step at once. */
    if (step<=ONE) {
        int q=row_pixels();
        if (bit&10) arrows.x+=bit==2 ? q : -q;
        else arrows.y+=bit==4 ? q : -q;
    }
    arrow_tick(window);
    return 1;
}

static int left_button(HWND window, UINT message, WPARAM key, LPARAM param,
                       int over, double u, double v);

int map_zoom_message(HWND window, RECT view, UINT message, WPARAM key, LPARAM *param)
{
    if (!enhancements_enabled()) return 0;
    if (message==WM_MOUSEWHEEL) return zoom_wheel(window,view,key,*param);
    if (message==WM_KEYDOWN && key==VK_ESCAPE && (group.count || group.held)) {
        group_clear();      /* Esc clears the group, the game never sees it */
        InvalidateRect(window,NULL,FALSE);
        return 1;
    }
    if (message==WM_KEYDOWN || message==WM_KEYUP) return arrow_key(window,message,key,*param);
    if (message==WM_KILLFOCUS) {
        arrows.held=0;
        right.held=right.dragging=0;
        if (group.dragging) InvalidateRect(window,NULL,FALSE);
        group.held=group.dragging=0;
        return 0;
    }
    if (message==WM_TIMER) {
        /* 16B34 stepped the markers: the page repaints only for the
           entries it moved, the zoomed map for every marker it shows. */
        static unsigned stepped;
        unsigned now=map_wide_marker_clock();
        if (now!=stepped && shown && which==STRATEGY) InvalidateRect(window,NULL,FALSE);
        stepped=now;
        arrow_tick(window);
        if (right.pending && !right.held) aim(window,1);
        else aim(window,0);
        return 0;
    }
    if (message<WM_MOUSEFIRST || message>WM_MOUSELAST) return 0;
    POINT p={GET_X_LPARAM(*param),GET_Y_LPARAM(*param)};
    double u=0,v=0;
    int over=picture(view,p,&u,&v);
    if (message==WM_MBUTTONDOWN) {
        if (!over || !active() || step==ONE || v>=MAP_ROWS) return 0;
        if (which==INSET && (!inset_up() || !in_view(u,v))) return 0;
        middle=1;
        world_at(u,v,&grab_x,&grab_y);
        return 1;
    }
    if (message==WM_MBUTTONUP) {
        int held=middle;
        middle=0;
        return held;
    }
    if (message==WM_LBUTTONDOWN) swallowed&=~MK_LBUTTON;
    if (message==WM_RBUTTONDOWN && !replaying) swallowed&=~MK_RBUTTON;
    /* The release of a press the game never saw. */
    if (message==WM_LBUTTONUP && (swallowed&MK_LBUTTON)) { swallowed&=~MK_LBUTTON; return 1; }
    if (message==WM_RBUTTONUP && (swallowed&MK_RBUTTON)) { swallowed&=~MK_RBUTTON; return 1; }
    if (message==WM_MOUSEMOVE && middle) {
        if (!(key&MK_MBUTTON) || !active() || step==ONE || IsRectEmpty(&view)) middle=0;
        else {
            double z=zoom();
            left=grab_x-(u-g->l)/z;
            top=grab_y-(v-g->t)/z;
            clamp();
            InvalidateRect(window,NULL,FALSE);
        }
    }
    if (message==WM_MOUSEMOVE || message==WM_RBUTTONDOWN || message==WM_RBUTTONUP)
        if (right_button(window,message,key,*param,over,u,v)) return 1;
    /* A right press the map does not hold still clears the group. */
    if (message==WM_RBUTTONDOWN && !replaying && group.count) {
        group_clear();
        InvalidateRect(window,NULL,FALSE);
    }
    if (message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN || message==WM_LBUTTONUP)
        if (left_button(window,message,key,*param,over,u,v)) return 1;
    if (message!=WM_MOUSEMOVE && message!=WM_LBUTTONDOWN && message!=WM_LBUTTONUP &&
        message!=WM_RBUTTONDOWN && message!=WM_RBUTTONUP) return 0;
    /* input_win's messages at the keys' pointer are in game coordinates. */
    if (!over || !active() || input_keys_message()) return 0;
    int x,y, kind=classify(u,v,&x,&y);
    if (kind==OUTSIDE && message==WM_LBUTTONDOWN) {
        swallowed|=MK_LBUTTON;
        recentre(window,p,key&~MK_LBUTTON,u,v);
        return 1;
    }
    if ((kind==OUTSIDE || kind==BLOCKED) && (message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN)) {
        swallowed|=message==WM_LBUTTONDOWN ? MK_LBUTTON : MK_RBUTTON;
        return 1;
    }
    int w=view.right-view.left, h=view.bottom-view.top;
    *param=MAKELPARAM(view.left+(2*x+1)*w/640,view.top+(2*y+1)*h/400);
    return 0;
}

int map_zoom_begin(int presentable)
{
    zoom_cursor_drawn=0;
    shown=presentable && enhancements_enabled() && on_map() && zoomed();
    if (shown && which==INSET) {  /* the strategy map behind, then the inset's own */
        use(STRATEGY);
        if (step!=ONE) clamp();
        use(INSET);
    }
    if (shown && step!=ONE) clamp();
    return shown;
}

/* The game's point X,Y on the large picture, the view panned to it when
   it is a map pixel out of sight. */
static void forward(int x, int y, double *lx, double *ly)
{
    Panel s[MAP_WIDE_PANELS];
    int direct, n=panels(s,&direct);
    *lx=(x+0.5)*SCALE;
    *ly=(y+0.5)*SCALE;
    if (y>=MAP_ROWS || direct || !in_view(x,y)) return;
    int i=covered(s,n,x,y);
    if (i==-1) return;
    if (i>=0) {
        *lx+=s[i].dx;
        *ly+=s[i].dy;
        return;
    }
    double u,v;
    picture_at(x+0.5,y+0.5,&u,&v);
    if (!in_view(u,v)) {
        double z=zoom();
        left=x+0.5-g->w/2.0/z;
        top=y+0.5-g->h/2.0/z;
        clamp();
        picture_at(x+0.5,y+0.5,&u,&v);
    }
    *lx=u*SCALE;
    *ly=v*SCALE;
}

/* The cursor is drawn on the large picture, at the desktop pointer when
   that is where the game's pointer is, else (the keypad's) at the game's
   pointer. */
void map_zoom_cursor(HWND window, RECT view, int x, int y, unsigned shape)
{
    POINT p;
    double u,v;
    int w=view.right-view.left, h=view.bottom-view.top;
    if (!shown || IsRectEmpty(&view)) return;
    zoom_cursor_drawn=1;
    zoom_cursor_shape=shape;
    game_x=x;
    game_y=y;
    if (GetCursorPos(&p) && ScreenToClient(window,&p) && picture(view,p,&u,&v)) {
        int mx,my;
        classify(u,v,&mx,&my);
        if (mx==x && my==y) {
            zoom_cursor_x=(p.x-view.left)*WIDE/w;
            zoom_cursor_y=(p.y-view.top)*HIGH/h;
            return;
        }
    }
    double lx,ly;
    forward(x,y,&lx,&ly);
    zoom_cursor_x=(int)lx;
    zoom_cursor_y=(int)ly;
}

/* hud_cursor's masks, from its strokes on black and on white: a pixel
   it keeps differs between the two, and one it inverts is white on
   black. Each picture pixel of the cursor is a SCALE square here. */
static void draw_cursor(unsigned *large)
{
    enum { AT=32 };
    static unsigned black[320*200], white[320*200];
    memset(black,0,sizeof black);
    for (int i=0;i<320*2*AT;++i) white[i]=0xffffff;
    hud_cursor(black,AT,AT,zoom_cursor_shape);
    hud_cursor(white,AT,AT,zoom_cursor_shape);
    for (int j=0;j<2*AT;++j)
        for (int i=0;i<2*AT;++i) {
            unsigned b=black[320*j+i], keep=b^white[320*j+i];
            if (keep && !b) continue;
            for (int dy=0;dy<SCALE;++dy) {
                int ly=zoom_cursor_y+(j-AT)*SCALE+dy;
                if (ly<0 || ly>=HIGH) continue;
                for (int dx=0;dx<SCALE;++dx) {
                    int lx=zoom_cursor_x+(i-AT)*SCALE+dx;
                    if (lx<0 || lx>=WIDE) continue;
                    unsigned *pixel=large+WIDE*ly+lx;
                    if (!keep) *pixel=0;
                    if (b) *pixel^=0xffffff;
                }
            }
        }
}

/* A sprite of ONMAP or ICONES, drawn once on 0 and once on FFh with a
   palette of its own: the pixels it sets are those equal in both. HALF
   is the half width DOS centres it by (1C202). */
enum { ICON_MAX=64, ICONS=256 };
typedef struct {
    int icones, made;
    unsigned sprite;
    int width, height, half;
    uint8_t colour[ICON_MAX*ICON_MAX], set[ICON_MAX*ICON_MAX];
} Icon;

static const Icon *icon(int icones, unsigned sprite)
{
    enum { AT=8 };
    static Icon icons[ICONS];
    static int count;
    static unsigned char *sheets[2];
    static size_t sizes[2];
    static int loaded[2];
    static const char *names[2]={"ONMAP.HSQ","ICONES.HSQ"};
    static uint8_t page[2][320*200];
    static unsigned own[256];
    icones=!!icones;
    for (int i=0;i<count;++i)
        if (icons[i].icones==icones && icons[i].sprite==sprite)
            return icons[i].made>0 ? &icons[i] : NULL;
    if (count>=ICONS) return NULL;
    Icon *c=&icons[count++];
    c->icones=icones;
    c->sprite=sprite;
    c->made=-1;
    if (!loaded[icones]) {
        loaded[icones]=1;
        sheets[icones]=archive_load(names[icones],&sizes[icones]);
    }
    const unsigned char *h=sheets[icones] ?
        sprite_lookup(sheets[icones],sizes[icones],(int)sprite,NULL) : NULL;
    if (!h) return NULL;
    unsigned flags=h[0]|(unsigned)h[1]<<8;
    c->width=(int)(flags&0x1ff);
    c->half=(int)(flags&0xfff)/2;
    c->height=h[2];
    if (!c->width || !c->height || c->width>ICON_MAX || c->height>ICON_MAX) return NULL;
    memset(page[0],0,sizeof page[0]);
    memset(page[1],0xff,sizeof page[1]);
    for (int i=0;i<2;++i)
        if (!sprite_draw(sheets[icones],sizes[icones],(int)sprite,page[i],own,AT,AT)) return NULL;
    for (int j=0;j<c->height;++j)
        for (int i=0;i<c->width;++i) {
            int k=320*(AT+j)+AT+i;
            c->colour[ICON_MAX*j+i]=page[0][k];
            c->set[ICON_MAX*j+i]=page[0][k]==page[1][k];
        }
    c->made=1;
    return c;
}

/* The paint's state: the map pixel of each large column and row, and
   whether the base there is map.c's backdrop: a column's and a row's
   map pixel inside the viewport (IN_VIEW) and under the centrepiece (BY_HEAD). */
static unsigned large[WIDE*HIGH];
static int column[WIDE], row[MAP_HIGH], fine;   /* FINE: the strategy map at 1x or more */
static uint8_t column_at[WIDE], row_at[MAP_HIGH];
enum { IN_VIEW=1, BY_HEAD=2 };

static uint8_t where(int x, int lo, int n, int head_lo, int head_hi)
{
    return (uint8_t)((x>=lo && x<lo+n ? IN_VIEW : 0)|(which==STRATEGY && x>=head_lo && x<head_hi ? BY_HEAD : 0));
}

static void locate(void)
{
    for (int i=CL;i<CR;++i) column_at[i]=where(column[i],g->l,g->w,HEAD_L,HEAD_R);
    for (int j=CT;j<CB;++j) row_at[j]=where(row[j],g->t,g->h,HEAD_T,HEAD_B);
}

/* Large pixel LX,LY: map pixel column[LX],row[LY] in the viewport, not
   the centrepiece's. */
static int on_backdrop(int lx, int ly)
{
    int both=column_at[lx]&row_at[ly];
    return fine && (both&IN_VIEW) && !(both&BY_HEAD);
}

/* PASS: 0 every mark, 1 all but the player's, 2 the player's alone. */
typedef struct { const unsigned *dac; double unit, size; int pass; } Marks;

/* A mark with its top left at large pixel X,Y, each of its pixels a
   SIZE square, inside the ring's viewport; one of the backdrop's only
   where the backdrop is not the base. */
static void draw_icon(const unsigned *dac, const Icon *c, double x, double y, double size,
                      int backdrop)
{
    int x0=(int)floor(x), y0=(int)floor(y);
    int x1=(int)ceil(x+c->width*size), y1=(int)ceil(y+c->height*size);
    if (x0<CL) x0=CL;
    if (y0<CT) y0=CT;
    if (x1>CR) x1=CR;
    if (y1>CB) y1=CB;
    static int across[WIDE];  /* the sprite's column of each large column */
    for (int lx=x0;lx<x1;++lx) across[lx]=(int)floor((lx+0.5-x)/size);
    for (int ly=y0;ly<y1;++ly) {
        int j=(int)floor((ly+0.5-y)/size);
        if (j<0 || j>=c->height) continue;
        const uint8_t *set=c->set+ICON_MAX*j, *colour=c->colour+ICON_MAX*j;
        for (int lx=x0;lx<x1;++lx) {
            int i=across[lx];
            if (i<0 || i>=c->width || !set[i]) continue;
            if (backdrop && on_backdrop(lx,ly)) continue;
            large[WIDE*ly+lx]=dac[colour[i]];
        }
    }
}

static void visit_mark(void *context, const MapWideMark *m)
{
    const Marks *k=context;
    if (k->pass && (m->kind==MAP_WIDE_PLAYER)!=(k->pass==2)) return;
    const Icon *c=icon(m->icones,m->sprite);
    if (!c) return;
    int tx=m->x, ty=m->y;
    if (m->anchor==MAP_WIDE_CENTRED) tx-=c->half, ty-=c->height/2;
    else if (m->anchor==MAP_WIDE_BOTTOM) ty-=c->height;
    double size=m->kind==MAP_WIDE_VEGETATION ? k->unit : k->size, u,v;
    if (size==k->unit) picture_at(tx,ty,&u,&v);
    else {  /* larger than the map's scale, about the sprite's centre */
        picture_at(tx+c->width/2.0,ty+c->height/2.0,&u,&v);
        u-=c->width/2.0*size/SCALE;
        v-=c->height/2.0*size/SCALE;
    }
    draw_icon(k->dac,c,u*SCALE,v*SCALE,size,m->kind!=MAP_WIDE_TROOP);
}

/* A part of the 1x picture at its place, moved by DX,DY large pixels. */
static void paste(const unsigned *pixels, int l, int t, int r, int b, int dx, int dy)
{
    int x0=l*SCALE+dx, y0=t*SCALE+dy, x1=r*SCALE+dx, y1=b*SCALE+dy;
    if (x0<0) x0=0;
    if (y0<0) y0=0;
    if (x1>WIDE) x1=WIDE;
    if (y1>MAP_HIGH) y1=MAP_HIGH;
    for (int ly=y0;ly<y1;++ly) {
        const unsigned *from=pixels+320*((ly-dy)/SCALE);
        unsigned *to=large+WIDE*ly;
        for (int lx=x0;lx<x1;++lx) to[lx]=from[(lx-dx)/SCALE];
    }
}

/* The marks' scale: the picker's sprites stay at 1x, its sites being
   symbols over a map a quarter of the strategy map's scale. */
static Marks marks(const unsigned *dac, int pass)
{
    double z=zoom(), unit=SCALE*z;
    Marks k={dac,unit,z<0.5 && unit<2 ? 2 : unit,pass};
    if (which!=STRATEGY && unit>SCALE) k.size=SCALE;
    return k;
}

/* One large square of side SIZE about large point X,Y, in the map. */
static void dot(double x, double y, double size, unsigned colour)
{
    int x0=(int)floor(x-size/2), y0=(int)floor(y-size/2);
    int x1=x0+(int)ceil(size), y1=y0+(int)ceil(size);
    if (x0<CL) x0=CL;
    if (y0<CT) y0=CT;
    if (x1>CR) x1=CR;
    if (y1>CB) y1=CB;
    for (int ly=y0;ly<y1;++ly)
        for (int lx=x0;lx<x1;++lx) large[WIDE*ly+lx]=colour;
}

/* A line of the inset as draw_masked_line draws it, mask 5555h: after
   the first pixel (a slanted line's is skipped) every other one, from
   the low end of a level or upright line. Each page pixel is drawn at
   its place, in squares no larger than the marks' pixels. */
static void visit_line(void *context, const MapWideLine *m)
{
    const Marks *k=context;
    int x0=m->x0, y0=m->y0, x1=m->x1, y1=m->y1;
    int axis=x0==x1 || y0==y1;
    if (axis && (x1<x0 || y1<y0)) {
        int t=x0; x0=x1; x1=t;
        t=y0; y0=y1; y1=t;
    }
    int major=abs(x1-x0)>abs(y1-y0) ? abs(x1-x0) : abs(y1-y0);
    int sub=k->unit>1 ? (int)ceil(k->unit) : 1;
    double size=k->size<SCALE ? k->size : SCALE;
    for (int i=0;i<(major+1)*sub;++i) {
        double s=(i+0.5)/sub-0.5;
        int n=(int)floor(s+0.5);
        if (axis ? !(n&1) : !n || (n&1)) continue;
        if (s<0) s=0;
        if (s>major) s=major;
        double f=major ? s/major : 0, u, v;
        picture_at(x0+(x1-x0)*f+0.5,y0+(y1-y0)*f+0.5,&u,&v);
        dot(u*SCALE,v*SCALE,size,k->dac[m->colour]);
    }
}

/* Port: enhancement. The site a left click on the inset would pick
   (map_pick, 9 pixels about the pointer) ringed, the ring inverted. */
static void ring_pick(const Marks *k)
{
    int sx,sy;
    if (!zoom_cursor_drawn || !in_view(game_x,game_y) ||
        !map_wide_inset_pick(game_x,game_y,&sx,&sy)) return;
    double u,v;
    picture_at(sx+0.5,sy+0.5,&u,&v);
    double half=4.5*k->size, width=2;
    int x0=(int)floor(u*SCALE-half), y0=(int)floor(v*SCALE-half);
    int x1=(int)ceil(u*SCALE+half), y1=(int)ceil(v*SCALE+half);
    for (int ly=y0;ly<y1;++ly) {
        if (ly<CT || ly>=CB) continue;
        for (int lx=x0;lx<x1;++lx) {
            if (lx<CL || lx>=CR) continue;
            if (lx>=x0+width && lx<x1-width && ly>=y0+width && ly<y1-width) continue;
            large[WIDE*ly+lx]^=0xffffff;
        }
    }
}

/* The zoomed inset's body over its 1x panel: 4710's region colours,
   then its sites, the detail map's outline, the chief's target and the
   route (map_wide_inset_marks). Off the planet's ring it is black. */
static void present_inset(const unsigned *dac)
{
    double z=zoom();
    uint16_t lon0;
    int lat0, l=0, t=0, w=0, h=0;
    centre(&lon0,&lat0);
    const uint8_t *regions=map_wide_regions(lon0,lat0,&l,&t,&w,&h);
    fine=0;
    /* the page's pixels, about the body's centre */
    for (int i=CL;i<CR;++i) column[i]=(int)floor(left+((i+0.5)/SCALE-g->l)/z)-g->ox-l;
    for (int j=CT;j<CB;++j) row[j]=(int)floor(top+((j+0.5)/SCALE-g->t)/z)-g->oy-t;
    locate();
    for (int j=CT;j<CB;++j) {
        int y=row[j];
        unsigned *to=large+WIDE*j;
        for (int i=CL;i<CR;++i) {
            int x=column[i];
            uint8_t c=regions && x>=0 && x<w && y>=0 && y<h ? regions[(size_t)w*(size_t)y+(size_t)x] : 0;
            to[i]=c ? dac[c] : 0;
        }
    }
    Marks k=marks(dac,0);
    map_wide_inset_marks(visit_mark,visit_line,&k);
    ring_pick(&k);
}

/* The map inside the ring, or inside DS:149C: the base, then the marks
   (the picker's aircraft after the cockpit, present_frame). */
static void present_map(const unsigned *dac)
{
    double z=zoom();
    uint16_t lon0;
    int lat0, l=0, t=0, w=0, h=0;
    centre(&lon0,&lat0);
    const uint8_t *terrain=map_wide_terrain(lon0,lat0,&l,&t,&w,&h);
    const uint8_t *backdrop=which==STRATEGY ? map_wide_backdrop() : NULL;
    /* Below 1x the viewport's edge is on screen: there map.c's terrain
       meets map_wide's, a shade apart, and a sprite centred just outside
       it (not on the backdrop) would be cut along it. map_wide's terrain
       and every mark serve the whole map instead. From 1x clamp keeps
       the view inside the viewport. */
    fine=which==STRATEGY && z>=1;
    /* map_wide's picture pixels, the page's on the strategy map */
    for (int i=CL;i<CR;++i) column[i]=(int)floor(wide_x(left+((i+0.5)/SCALE-g->l)/z));
    for (int j=CT;j<CB;++j) row[j]=(int)floor(wide_y(top+((j+0.5)/SCALE-g->t)/z));
    locate();
    /* Each column's terrain sample, -1 off the terrain; black for 0. */
    static int across[WIDE];
    unsigned shade[256];
    for (int i=CL;i<CR;++i) across[i]=terrain && column[i]>=l && column[i]<l+w ? column[i]-l : -1;
    for (int c=0;c<256;++c) shade[c]=c ? dac[c] : 0;
    for (int j=CT;j<CB;++j) {
        int y=row[j];
        unsigned *to=large+WIDE*j;
        const uint8_t *ground=terrain && y>=t && y<t+h ? terrain+(size_t)w*(size_t)(y-t) : NULL;
        const uint8_t *own=backdrop && fine && (row_at[j]&IN_VIEW) ? backdrop+320*y : NULL;
        int headed=row_at[j]&BY_HEAD;
        for (int i=CL;i<CR;++i) {
            if (own && (column_at[i]&IN_VIEW) && !(column_at[i]&headed)) to[i]=dac[own[column[i]]];
            else to[i]=ground && across[i]>=0 ? shade[ground[across[i]]] : 0;
        }
    }
    Marks k=marks(dac,which==PICKER);
    if (which==PICKER) flight_wide_marks(visit_mark,&k);
    else map_wide_marks(visit_mark,&k);
}

/* The cockpit's pixels over DS:149C (14358 draws ORNYPAN's sprite 2 at
   79,45 over the map); NULL if it cannot be drawn. */
static const uint8_t *cockpit(void)
{
    static uint8_t set[320*200];
    static int made;
    static uint8_t page[2][320*200];
    static unsigned own[256];
    if (!made) {
        size_t size;
        unsigned char *data=archive_load("ORNYPAN.HSQ",&size);
        made=-1;
        memset(page[0],0,sizeof page[0]);
        memset(page[1],0xff,sizeof page[1]);
        if (data && sprite_draw(data,size,2,page[0],own,79,45) &&
            sprite_draw(data,size,2,page[1],own,79,45)) {
            for (int i=0;i<320*200;++i) set[i]=page[0][i]==page[1][i];
            made=1;
        }
        free(data);
    }
    return made>0 ? set : NULL;
}

/* The 1x picture's frame and panels over it. */
static void present_frame(const unsigned *pixels)
{
    int l=g->l, t=g->t, r=g->l+g->w, b=g->t+g->h;
    paste(pixels,0,0,320,t,0,0);
    paste(pixels,0,b,320,MAP_ROWS,0,0);
    paste(pixels,0,t,l,b,0,0);
    paste(pixels,r,t,320,b,0,0);
    if (which==PICKER) {
        const uint8_t *set=session.cockpit_picker ? cockpit() : NULL;
        if (set)
            for (int y=t;y<b;++y)
                for (int x=l;x<r;++x)
                    if (set[320*y+x]) paste(pixels,x,y,x+1,y+1,0,0);
        return;
    }
    unsigned frame=world.panel_frame<=10 ? world.panel_frame : 0;
    const Icon *c=icon(1,16+frame);   /* 11797's centrepiece */
    if (c)
        for (int j=0;j<c->height && HEAD_T+j<HEAD_B;++j)
            for (int i=0;i<c->width && HEAD_L+i<320;++i)
                if (c->set[ICON_MAX*j+i]) paste(pixels,HEAD_L+i,HEAD_T+j,HEAD_L+i+1,HEAD_T+j+1,0,0);
    Panel s[MAP_WIDE_PANELS];
    int direct, n=panels(s,&direct);
    for (int i=0;i<n;++i)
        paste(pixels,s[i].p.left,s[i].p.top,s[i].p.right,s[i].p.bottom,s[i].dx,s[i].dy);
    const uint8_t *back;
    MapWidePanel opening;
    const uint8_t *effect=map_wide_effect(&back,&opening);
    if (!effect) return;
    Panel o={opening,0,0};
    place(&o);
    for (int y=0;y<MAP_ROWS;++y)
        for (int x=0;x<320;++x)
            if (effect[320*y+x]!=back[320*y+x]) paste(pixels,x,y,x+1,y+1,o.dx,o.dy);
}

/* Port: enhancement. The group's troops: each troop marker
   map_wide_marks gives, its centre in map pixels and its sprite's size. */
enum { MEMBERS=256 };
typedef struct { uint8_t troop, listed; double x, y; int w, h; } Member;
static Member members[MEMBERS];
static int member_count;

static void visit_member(void *context, const MapWideMark *m)
{
    (void)context;
    if (m->kind!=MAP_WIDE_TROOP || !m->troop || m->troop>67 || member_count>=MEMBERS) return;
    const Icon *c=icon(m->icones,m->sprite);
    if (!c) return;
    int tx=m->x, ty=m->y;
    if (m->anchor==MAP_WIDE_CENTRED) tx-=c->half, ty-=c->height/2;
    else if (m->anchor==MAP_WIDE_BOTTOM) ty-=c->height;
    members[member_count++]=(Member){m->troop,m->listed,tx+c->width/2.0,ty+c->height/2.0,
                                     c->width,c->height};
}

/* At 1x the page's markers are its moving sprite list alone. */
static void collect_members(void)
{
    member_count=0;
    map_wide_marks(visit_member,NULL);
    if (step!=ONE) return;
    int n=0;
    for (int i=0;i<member_count;++i)
        if (members[i].listed) members[n++]=members[i];
    member_count=n;
}

/* A troop of the player's: recruited (task bit 80h clear), not the
   enemy's (flag 80h). Whether it may move is the send's to say. */
static int players_troop(unsigned id)
{
    const Troop *t=&world.troops[id-1];
    return t->id && !(t->task&0x80) && !(t->flags&0x80);
}

/* The map pixel under picture point U,V, kept inside the viewport. */
static void box_corner(double u, double v, double *x, double *y)
{
    if (u<g->l) u=g->l;
    if (u>g->l+g->w) u=g->l+g->w;
    if (v<g->t) v=g->t;
    if (v>g->t+g->h) v=g->t+g->h;
    world_at(u,v,x,y);
}

/* The box's troops become the group. */
static void select_box(void)
{
    double x0,y0,x1,y1;
    box_corner(group.u<group.du ? group.u : group.du,group.v<group.dv ? group.v : group.dv,&x0,&y0);
    box_corner(group.u<group.du ? group.du : group.u,group.v<group.dv ? group.dv : group.v,&x1,&y1);
    memset(group.chosen,0,sizeof group.chosen);
    group.count=group.sent=group.stayed=0;
    collect_members();
    for (int i=0;i<member_count;++i) {
        const Member *m=&members[i];
        if (group.chosen[m->troop] || !players_troop(m->troop) ||
            m->x<x0 || m->x>=x1 || m->y<y0 || m->y>=y1) continue;
        group.chosen[m->troop]=1;
        ++group.count;
    }
    group_text();
}

/* Each troop of the group sent to SITE as its own send would be. */
static void group_move(HWND window, int site)
{
    int sent=0, stayed=0;
    for (unsigned id=1;id<=67;++id) {
        if (!group.chosen[id]) continue;
        if (play_group_move(id,site)>0) ++sent;
        else ++stayed;
    }
    group.sent=sent;
    group.stayed=stayed;
    group_text();
    InvalidateRect(window,NULL,FALSE);
}

/* A left press over the strategy map's content, not on a troop's
   marker, is held back until it drags or lets go; with a group a press
   on a site sends the group there. */
static int left_button(HWND window, UINT message, WPARAM key, LPARAM param,
                       int over, double u, double v)
{
    if (message==WM_LBUTTONDOWN) {
        group.held=group.dragging=0;
        if (group.replaying || !over || !on_map() || which!=STRATEGY || !play_on_map() ||
            input_keys_message() || v>=MAP_ROWS || !in_view(u,v)) return 0;
        int x=(int)u, y=(int)v, kind=CONTENT;
        Panel s[MAP_WIDE_PANELS];
        int direct, n=panels(s,&direct);
        if (step!=ONE) {
            kind=classify(u,v,&x,&y);
            if (kind!=CONTENT && kind!=OUTSIDE) return 0;
        } else if (direct || covered(s,n,x,y)!=-2) return 0;  /* the panels are the game's */
        if (kind==CONTENT && map_troop_at(x,y)) return 0;      /* a marker opens its report */
        double wx,wy, z=zoom();
        world_at(u,v,&wx,&wy);
        if (group.count) {
            int limit=z<1 ? (int)ceil(8/z) : 20;
            if (limit<20) limit=20;
            int site=map_wide_site_at((int)floor(wx),(int)floor(wy),limit);
            if (site) {
                swallowed|=MK_LBUTTON;
                group_move(window,site);
                return 1;
            }
        }
        group.held=1;
        group.key=key;
        group.param=param;
        group.u=group.du=u;
        group.v=group.dv=v;
        return 1;
    }
    if (!group.held) return 0;
    if (message==WM_MOUSEMOVE) {
        if (!(key&MK_LBUTTON) || !on_map() || which!=STRATEGY) {
            if (group.dragging) InvalidateRect(window,NULL,FALSE);
            group.held=group.dragging=0;
            return 0;
        }
        if (!group.dragging && fabs(u-group.u)<=THRESHOLD && fabs(v-group.v)<=THRESHOLD) return 1;
        group.dragging=1;
        group.du=u;
        group.dv=v;
        InvalidateRect(window,NULL,FALSE);
        return 1;
    }
    if (message==WM_LBUTTONUP) {
        int dragged=group.dragging;
        group.held=group.dragging=0;
        if (dragged) {
            group.du=u;
            group.dv=v;
            select_box();
            POINT p={GET_X_LPARAM(param),GET_Y_LPARAM(param)};
            hover(window,key,p);
            return 1;
        }
        /* No drag: the press reaches the game now, then this release. */
        ++group.replaying;
        SendMessageA(window,WM_LBUTTONDOWN,group.key,group.param);
        --group.replaying;
        if (swallowed&MK_LBUTTON) {   /* the press recentred or fell beside the map */
            swallowed&=~MK_LBUTTON;
            return 1;
        }
        return 0;
    }
    return 0;
}

/* The group drawn on CANVAS, CANVAS_W pixels wide and CANVAS_UNIT of
   them a picture pixel: the large picture zoomed (the frame and panels
   pasted over it after), the 1x picture else, where the page's panels
   and the centrepiece stay on top. */
#define INVERT 0xffffffffu
#define RING 0xffffffu
#define EDGE 0u
static unsigned *canvas;
static int canvas_w, canvas_unit, canvas_panels;
static MapWidePanel canvas_panel[MAP_WIDE_PANELS];

static void bar(int l, int t, int r, int b, unsigned colour)
{
    int k=canvas_unit, x0=g->l*k, y0=g->t*k, x1=(g->l+g->w)*k, y1=(g->t+g->h)*k;
    if (l<x0) l=x0;
    if (t<y0) t=y0;
    if (r>x1) r=x1;
    if (b>y1) b=y1;
    for (int y=t;y<b;++y)
        for (int x=l;x<r;++x) {
            if (k==1) {
                int i=0;
                if (head(x,y)) continue;
                while (i<canvas_panels && !(x>=canvas_panel[i].left && x<canvas_panel[i].right &&
                                            y>=canvas_panel[i].top && y<canvas_panel[i].bottom)) ++i;
                if (i<canvas_panels) continue;
            }
            unsigned *pixel=canvas+(size_t)canvas_w*(size_t)y+(size_t)x;
            *pixel=colour==INVERT ? *pixel^0xffffff : colour;
        }
}

static void outline(int l, int t, int r, int b, int width, unsigned colour)
{
    if (r-l<=2*width || b-t<=2*width) {
        bar(l,t,r,b,colour);
        return;
    }
    bar(l,t,r,t+width,colour);
    bar(l,b-width,r,b,colour);
    bar(l,t+width,l+width,b-width,colour);
    bar(r-width,t+width,r,b-width,colour);
}

static void draw_group(void)
{
    int k=canvas_unit, width=k>1 ? SCALE/2 : 1;
    if (group.count) {
        double size=k>1 ? marks(NULL,0).size : 1;  /* a sprite pixel on the canvas */
        collect_members();
        for (int i=0;i<member_count;++i) {
            const Member *m=&members[i];
            if (!group.chosen[m->troop]) continue;
            double u=m->x, v=m->y;
            if (k>1) picture_at(m->x,m->y,&u,&v);
            double hw=m->w*size/2+width, hh=m->h*size/2+width;
            int l=(int)floor(u*k-hw), t=(int)floor(v*k-hh), r=(int)ceil(u*k+hw), b=(int)ceil(v*k+hh);
            outline(l,t,r,b,width,RING);
            outline(l-width,t-width,r+width,b+width,width,EDGE);
        }
    }
    if (group.dragging) {
        double u0=group.u<group.du ? group.u : group.du, u1=group.u<group.du ? group.du : group.u;
        double v0=group.v<group.dv ? group.v : group.dv, v1=group.v<group.dv ? group.dv : group.v;
        outline((int)floor(u0*k),(int)floor(v0*k),(int)ceil(u1*k),(int)ceil(v1*k),width,INVERT);
    }
}

void map_zoom_overlay(unsigned *pixels)
{
    int direct;
    if (shown || !enhancements_enabled() || !on_map() || which!=STRATEGY ||
        (!group.count && !group.dragging)) return;
    canvas=pixels;
    canvas_w=320;
    canvas_unit=1;
    canvas_panels=map_wide_panels(canvas_panel,&direct);
    if (direct) canvas_panels=0;
    draw_group();
}

int map_zoom_present(HDC dc, RECT view, const unsigned *pixels, const unsigned *dac)
{
    if (!shown) return 0;
    if (which==INSET) {
        /* The strategy map as it was, the report, the inset's panel and
           its zoom (map_wide_effect) over it at 1x; then the inset's body. */
        int mine=step!=ONE && inset_up();
        use(STRATEGY);
        if (step!=ONE) {
            present_map(dac);
            present_frame(pixels);
        } else paste(pixels,0,0,320,MAP_ROWS,0,0);
        use(INSET);
        if (mine) present_inset(dac);
    } else {
        present_map(dac);
        if (which==STRATEGY && (group.count || group.dragging)) {  /* under the frame and panels */
            canvas=large;
            canvas_w=WIDE;
            canvas_unit=SCALE;
            canvas_panels=0;
            draw_group();
        }
        present_frame(pixels);
    }
    if (which==PICKER) {
        Marks k=marks(dac,2);
        flight_wide_marks(visit_mark,&k);
    }
    for (int j=MAP_HIGH;j<HIGH;j+=SCALE) {
        const unsigned *from=pixels+320*(j/SCALE);
        unsigned *to=large+WIDE*j;
        for (int i=0;i<WIDE;++i) to[i]=from[i/SCALE];
        for (int k=1;k<SCALE;++k) memcpy(to+WIDE*k,to,WIDE*sizeof *to);
    }
    if (zoom_cursor_drawn) draw_cursor(large);
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=WIDE;
    info.bmiHeader.biHeight=-HIGH;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    StretchDIBits(dc,view.left,view.top,view.right-view.left,view.bottom-view.top,
                  0,0,WIDE,HIGH,large,&info,DIB_RGB_COLORS,SRCCOPY);
    return 1;
}

/* Emit native map interface queries for comparison with the CD routines
   15E6B find_nearest_map_sietch, 15ED0 lookup_map_marker, 17C63 and
   17C8F (the telepathy distances), 17EE2 find_equipment_column, 16231
   site_label_class, 16252 map_site_popup_kind, 15728/16639/1586E (the
   occupation bands), 1DC6A choose_cursor_shape with 1D6FE, 1B647
   world_to_map_screen, 15B55/15B5D (the map centre) and the clip copies
   15B8D, 15B93, 15B96, 15B99, 15BA0 and 15BA8, the troop markers
   16770, 16827 and 1686E, 16917 and 16946 over moving sprite lists,
   15D50, 1B69A, 1DAAA/1DAA3, 157E5 and 1617A, and the detail-map marker
   list after 18461 (with 1846C and 16757), 16715, 1697C, 169A3 and
   1C661 over the ONMAP sheet sent once as kind 21. 1C661's 1C6AD
   repaint is compared through its callees: while repaint is set,
   restore_clip_from_backdrop (1C443), sprite_draw_clipped (1C30D),
   hud_panel_animation (11797) and restore_rectangle_from_backdrop
   (1C51E) record their arguments instead of drawing. Kind 22 draws
   160AC draw_map_equipment_or_battle with draw_text_at (1D19B after
   1D194 or 1D04E) and sprite_draw (1C22F) recording instead of drawing.

   The probe includes map.c for its static routines. Each state writes
   DS:0000..3CBB, Session, the markers at A5C0 and the latitude tables
   4880 and 4948, then the queries with the native answers. */
#define restore_clip_from_backdrop probe_restore_clip
#define restore_rectangle_from_backdrop probe_restore_rectangle
#define sprite_draw_clipped probe_draw_clipped
#define hud_panel_animation probe_hud_animation
#define draw_text_at probe_text_at
#define sprite_draw probe_sprite_draw
#include "../src/map.c"
#undef draw_text_at
#undef sprite_draw
#undef restore_clip_from_backdrop
#undef restore_rectangle_from_backdrop
#undef sprite_draw_clipped
#undef hud_panel_animation
#include "dos_image.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x2468ace1u;

int restore_clip_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *clip);
int restore_rectangle_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *r);
int sprite_draw_clipped(const unsigned char *data,size_t size,int index,
                        unsigned char *screen,unsigned int *palette,int x,int y,
                        int left,int top,int right,int bottom);
int hud_panel_animation(uint8_t *screen,unsigned frame);
void draw_text_at(uint8_t *screen,unsigned phrase,int x,int y,uint16_t colours);
int sprite_draw(const unsigned char *data,size_t size,int index,
                unsigned char *screen,unsigned int *palette,int x,int y);

/* The repaint records: 'C' and D834 at 1C443, 'D' and AX, DX, BX at
   1C30D, 'H' at 11797, 'P' and DX, BX, BP, AX at 1C51E. */
static int repaint;
static uint8_t repaint_page[320*200];
static uint8_t repaint_log[1024];
static unsigned repaint_size;
static void repaint_record(int kind,int n,const unsigned *w)
{
    if (repaint_size+1+2*n>sizeof repaint_log) exit(1);
    repaint_log[repaint_size++]=(uint8_t)kind;
    for (int i=0;i<n;++i) {
        repaint_log[repaint_size++]=(uint8_t)w[i];
        repaint_log[repaint_size++]=(uint8_t)(w[i]>>8);
    }
}
static void repaint_bounds(int kind,const PanelBounds *r)
{
    repaint_record(kind,4,(const unsigned[]){ r->left,r->top,r->right,r->bottom });
}
/* Kind 22: 'T' and AX, D82C, D82E, DBE4 at 1D19B, 'S' and AX, DX, BX
   at 1C22F. */
static int popup_record;
void probe_text_at(uint8_t *screen,unsigned phrase,int x,int y,uint16_t colours)
{
    if (!popup_record) {
        draw_text_at(screen,phrase,x,y,colours);
        return;
    }
    repaint_record('T',4,(const unsigned[]){ phrase,(unsigned)x,(unsigned)y,colours });
}
int probe_sprite_draw(const unsigned char *data,size_t size,int index,
                      unsigned char *screen,unsigned int *palette,int x,int y)
{
    if (!popup_record) return sprite_draw(data,size,index,screen,palette,x,y);
    repaint_record('S',3,(const unsigned[]){ (unsigned)index,(unsigned)x,(unsigned)y });
    return 1;
}
int probe_restore_clip(uint8_t *back,const uint8_t *scene,const PanelBounds *clip)
{
    if (!repaint) return restore_clip_from_backdrop(back,scene,clip);
    repaint_bounds('C',clip);
    return 1;
}
int probe_restore_rectangle(uint8_t *back,const uint8_t *scene,const PanelBounds *r)
{
    if (!repaint) return restore_rectangle_from_backdrop(back,scene,r);
    repaint_bounds('P',r);
    return 1;
}
int probe_draw_clipped(const unsigned char *data,size_t size,int index,
                       unsigned char *screen,unsigned int *palette,int x,int y,
                       int left,int top,int right,int bottom)
{
    if (!repaint)
        return sprite_draw_clipped(data,size,index,screen,palette,x,y,left,top,right,bottom);
    repaint_record('D',3,(const unsigned[]){ (unsigned)index,(unsigned)x,(unsigned)y });
    return 1;
}
int probe_hud_animation(uint8_t *screen,unsigned frame)
{
    if (!repaint) return hud_panel_animation(screen,frame);
    repaint_record('H',0,NULL);
    return 1;
}

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

/* Troops on random sites, each site's list linked through next, some
   moving toward another site. */
static void randomize_world(unsigned round)
{
    for (int i=0;i<LOCATIONS;++i) {
        Site *s=&world.sites[i];
        s->longitude=(uint16_t)rnd(65536);
        s->latitude=(int16_t)(rnd(197)-98);
        s->type=(uint8_t)(rnd(4) ? rnd(0x32) : rnd(256));
        s->flags=(uint8_t)rnd(256);
        s->first_troop=0;
    }
    for (int i=0;i<67;++i) {
        Troop *t=&world.troops[i];
        t->id=(uint8_t)(i+1);
        t->task=(uint8_t)rnd(256);
        t->flags=(uint8_t)(rnd(3) ? 0 : rnd(256));
        t->longitude=(uint16_t)rnd(65536);
        t->latitude=(int16_t)(rnd(197)-98);
        t->population=(uint8_t)rnd(256);
        t->amount=(uint16_t)rnd(300);
        t->destination=(uint16_t)site_offset(&world.sites[rnd(LOCATIONS)]);
        t->next=0;
        Site *s=&world.sites[rnd(LOCATIONS)];
        t->location=(uint16_t)site_offset(s);
        if (!(t->task&0x40) || rnd(2)) {
            t->next=s->first_troop;
            s->first_troop=t->id;
        }
    }
    if (round%3) {
        world.mode=128;
        world.location=(uint16_t)site_offset(&world.sites[rnd(LOCATIONS)]);
        world.site=(uint8_t)rnd(LOCATIONS+1);
    } else {
        int lat=(int)rnd(197)-98;
        world.longitude=(uint16_t)rnd(65536);
        world.mode=(uint8_t)lat;
        world.site=(uint8_t)((uint16_t)lat>>8);
    }
    unsigned n=1+rnd(2*LOCATIONS);
    for (unsigned i=0;i<n;++i) {
        markers[i].site=(uint16_t)site_offset(&world.sites[rnd(LOCATIONS)]);
        markers[i].x=(int16_t)(rnd(400)-40);
        markers[i].y=(uint8_t)rnd(180);
        static const uint8_t views[]={DETAIL_VIEW,OVERVIEW_VIEW,DETAIL_VIEW|OVERVIEW_VIEW,HINT_VIEW};
        markers[i].view=views[rnd(4)];
    }
    memset(markers+n,0,sizeof markers-n*sizeof markers[0]);
    ui.globe_longitude=(uint16_t)rnd(65536);
    ui.globe_latitude=(uint16_t)(rnd(197)-98);
}

static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    putchar(1);
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    fwrite(markers,1,sizeof markers,stdout);
    fwrite(reciprocal,1,sizeof reciprocal,stdout);
    fwrite(latitude,1,sizeof latitude,stdout);
}

static void nearest(void)
{
    static const uint8_t views[]={DETAIL_VIEW,OVERVIEW_VIEW,DETAIL_VIEW|OVERVIEW_VIEW,HINT_VIEW,0};
    static const uint8_t limits[]={0x20,0x31,0xff,0x28,0x21,0};
    int x=(int)rnd(400)-40, y=(int)rnd(200);
    unsigned view=views[rnd(5)], limit=limits[rnd(6)], distance;
    const Site *s=find_nearest_map_sietch(x,y,view,limit,&distance);
    putchar(2);
    put_word((unsigned)x); put_word((unsigned)y);
    putchar(view); putchar(limit);
    put_word(s ? site_offset(s) : 0);
    put_word(distance);
}

static void lookup(void)
{
    int id=1+(int)rnd(LOCATIONS);
    const struct marker *m=lookup_map_marker(id);
    putchar(3);
    put_word(site_offset(location(id)));
    put_word(m ? 0xa5c0+6u*(unsigned)(m-markers) : 0);
}

static void distances(void)
{
    unsigned i=rnd(67);
    const Troop *t=&world.troops[i];
    putchar(4);
    put_word(troop_offset(t));
    put_word((unsigned)distance_to(t->longitude,t->latitude));
    const Site *s=&world.sites[rnd(LOCATIONS)];
    put_word(site_offset(s));
    put_word((unsigned)distance_to(s->longitude,s->latitude));
}

static void columns(void)
{
    uint16_t c[7][2];
    for (int i=0;i<7;++i) {
        c[i][0]=(uint16_t)(rnd(4) ? 20+i*40+rnd(10) : 0);
        c[i][1]=(uint16_t)(c[i][0]+rnd(45));
    }
    int x=(int)rnd(330);
    if (rnd(3)==0) { int i=(int)rnd(7); x=c[i][rnd(2)]; }
    putchar(5);
    fwrite(c,1,sizeof c,stdout);
    put_word((unsigned)x);
    int r=find_equipment_column((const uint16_t (*)[2])c,x);
    putchar(r<0 ? 7 : r);
}

static void popup_query(void)
{
    const Site *s=&world.sites[rnd(LOCATIONS)];
    putchar(6);
    put_word(site_offset(s));
    putchar(site_class(s));
    putchar(map_site_popup_kind(s));
    putchar(occupation(s));
}

static void cursor_query(void)
{
    PanelBounds r;
    r.left=(uint16_t)rnd(200); r.right=(uint16_t)(r.left+rnd(150));
    r.top=(uint16_t)rnd(120); r.bottom=(uint16_t)(r.top+rnd(100));
    int present=rnd(8)!=0;
    ui.mixer_control=(uint8_t)(rnd(10)==0);
    session.overview_drag=(uint8_t)(rnd(10)==0);
    cursor_rectangle=present ? &r : NULL;
    int x,y;
    switch (rnd(4)) {
    case 0: x=(int)r.left+(int)rnd(3)-1; y=(int)r.top+(int)rnd(r.bottom-r.top+3)-1; break;
    case 1: x=(int)r.right+(int)rnd(3)-1; y=(int)r.bottom+(int)rnd(3)-1; break;
    default: x=(int)rnd(340)-10; y=(int)rnd(210)-5; break;
    }
    putchar(7);
    putchar(ui.mixer_control);
    putchar(session.overview_drag);
    putchar(present);
    fwrite(&r,1,sizeof r,stdout);
    put_word((unsigned)x); put_word((unsigned)y);
    putchar(choose_cursor_shape(x,y));
    putchar(point_inside_panel_rectangle(&r,x,y));
    cursor_rectangle=NULL;
    session.overview_drag=0;
    ui.mixer_control=0;
}

static void projection(void)
{
    static const uint8_t views[]={DETAIL_VIEW,OVERVIEW_VIEW,DETAIL_VIEW|OVERVIEW_VIEW};
    unsigned view=views[rnd(3)];
    int lon=(int)rnd(65536), lat=(int)rnd(197)-98;
    int longitude=rnd(2) ? (int)rnd(65536) : (lon+(int)rnd(8000)-4000)&0xffff;
    int latitude0=(int)rnd(197)-98;
    overview_rectangle.left=(uint16_t)rnd(150);
    overview_rectangle.top=(uint16_t)rnd(50);
    int x,y;
    world_to_map_point(view,lon,lat,longitude,latitude0,&x,&y);
    putchar(8);
    putchar(view);
    put_word((unsigned)lon); put_word((unsigned)lat);
    put_word((unsigned)longitude); put_word((unsigned)latitude0);
    put_word(view&DETAIL_VIEW ? CENTRE_X : overview_rectangle.left+85u);
    put_word(view&DETAIL_VIEW ? CENTRE_Y : overview_rectangle.top+51u);
    put_word((unsigned)x); put_word((unsigned)y);
}

static void centre(void)
{
    int site=1+(int)rnd(LOCATIONS);
    putchar(9);
    put_word(site_offset(location(site)));
    center_map_on_location(site);
    put_word(ui.globe_longitude); put_word(ui.globe_latitude);
    center_map_on_player();
    put_word(ui.globe_longitude); put_word(ui.globe_latitude);
}

static void random_bounds(PanelBounds *r)
{
    r->left=(uint16_t)rnd(65536); r->top=(uint16_t)rnd(65536);
    r->right=(uint16_t)rnd(65536); r->bottom=(uint16_t)rnd(65536);
}

static void clips(void)
{
    unsigned entry=rnd(5);
    PanelBounds target;
    random_bounds(&map_rectangle);
    random_bounds(&sprite_clip);
    random_bounds(&damage_clip);
    random_bounds(&target);
    putchar(10);
    putchar(entry);
    fwrite(&map_rectangle,1,8,stdout);
    fwrite(&sprite_clip,1,8,stdout);
    fwrite(&damage_clip,1,8,stdout);
    fwrite(&target,1,8,stdout);
    switch (entry) {
    case 0: set_map_clips(); break;                    /* 15B8D */
    case 1: set_map_sprite_clip(); break;              /* 15B93 */
    case 2: copy_map_rectangle(&target); break;        /* 15B96 */
    case 3: reset_secondary_clip_rect(&damage_clip); break; /* 15BA0 */
    default: reset_sprite_clip(&sprite_clip); break;   /* 15BA8 */
    }
    fwrite(&sprite_clip,1,8,stdout);
    fwrite(&damage_clip,1,8,stdout);
    fwrite(&target,1,8,stdout);
}

/* 1D6B7 over random enabled items. The sampled cursor (2582) is at
   the queried point, so hud_cursor_shape reads it as DOS does. */
static void hit_query(void)
{
    PanelControl saved[24];
    memcpy(saved,ui.panel_items,sizeof saved);
    for (unsigned i=0;i<24;++i) {
        PanelControl *c=&ui.panel_items[i];
        c->bounds.left=(uint16_t)rnd(300);
        c->bounds.right=(uint16_t)(c->bounds.left+rnd(80));
        c->bounds.top=(uint16_t)rnd(190);
        c->bounds.bottom=(uint16_t)(c->bounds.top+rnd(40));
        c->flags=(uint16_t)(rnd(2) ? 0x80|rnd(128) : rnd(128)) | (uint16_t)(rnd(256)<<8);
    }
    uint16_t handlers=ui.input_handlers, cursor=runtime.cursor_offset;
    int16_t cx=runtime.cursor_x, cy=runtime.cursor_y;
    uint8_t defeat=session.defeat;
    ui.input_handlers=rnd(3) ? (uint16_t)0x1ad6 : (uint16_t)(0x1a00+2*rnd(128));
    session.defeat=(uint8_t)(rnd(4)==0);
    unsigned shape=rnd(8);
    runtime.cursor_offset=(uint16_t)(shape<6 ? CURSOR_SHAPES_BASE+sizeof(CursorShape)*shape : 0x2584);
    int x,y;
    const PanelControl *near=&ui.panel_items[rnd(24)];
    if (rnd(2)) {
        x=(int)near->bounds.left+(int)rnd(near->bounds.right-near->bounds.left+3)-1;
        y=(int)near->bounds.top+(int)rnd(near->bounds.bottom-near->bounds.top+3)-1;
    } else {
        x=(int)rnd(320);
        y=(int)rnd(200);
    }
    runtime.cursor_x=(int16_t)x;
    runtime.cursor_y=(int16_t)y;
    putchar(11);
    fwrite(ui.panel_items,1,sizeof ui.panel_items,stdout);
    put_word(ui.input_handlers);
    putchar(session.defeat);
    put_word(runtime.cursor_offset);
    put_word((unsigned)x); put_word((unsigned)y);
    put_word(hit_test_panel(x,y));
    memcpy(ui.panel_items,saved,sizeof saved);
    ui.input_handlers=handlers;
    session.defeat=defeat;
    runtime.cursor_offset=cursor;
    runtime.cursor_x=cx;
    runtime.cursor_y=cy;
}

/* 16770 troop_marker_animation (16827 for a moving troop) with random
   flags, order, gear and slot. */
static void animation_query(void)
{
    Troop *t=&world.troops[rnd(67)];
    Troop saved=*t;
    t->flags=(uint8_t)rnd(256);
    t->task=(uint8_t)rnd(256);
    t->gear=(uint8_t)rnd(256);
    t->slot=(uint8_t)rnd(256);
    putchar(12);
    put_word(troop_offset(t));
    fwrite(t,1,sizeof *t,stdout);
    put_word(troop_marker_animation(t));
    *t=saved;
}

/* 1686E project_troop_marker on the detail map against a listed marker. */
static void troop_projection(void)
{
    unsigned n=0;
    while (markers[n].site) ++n;
    const Troop *t=&world.troops[rnd(67)];
    unsigned index=rnd(n);
    uint16_t lon=(uint16_t)(rnd(2) ? rnd(65536) : t->longitude+rnd(4000)-2000);
    int lat=(int)rnd(197)-98, x=0, y=0;
    draw_order=next_map_sprite;
    int ok=project_troop_marker(t,&markers[index],lon,lat,&x,&y);
    draw_order=first_map_sprite;
    putchar(13);
    put_word(troop_offset(t));
    put_word(0xa5c0+6*index);
    put_word(lon); put_word((unsigned)lat);
    putchar(ok);
    put_word((unsigned)x); put_word((unsigned)y);
}

/* 16917 find_troop_sprite and 16946 map_troop_at over a random moving
   sprite list, written as the DOS 3CBE count and 3CC0 entries. */
static void sprite_list_query(void)
{
    unsigned n=rnd(13);
    map_sprite_count=n;
    for (unsigned i=0;i<n;++i) {
        MapSprite *m=&map_sprites[i];
        m->left=(int)rnd(300);
        m->top=(int)rnd(140);
        m->right=m->left+1+(int)rnd(40);
        m->bottom=m->top+1+(int)rnd(30);
        m->sprite=rnd(256);
        m->troop=1+rnd(67);
        m->flags=(uint8_t)(rnd(6) ? 0 : SPRITE_FOCUS);
    }
    unsigned id=n && rnd(4) ? map_sprites[rnd(n)].troop : 1+rnd(67);
    int x=4+(int)rnd(312), y=4+(int)rnd(144);
    if (n && rnd(2)) {
        const MapSprite *m=&map_sprites[rnd(n)];
        x=m->left+(int)rnd((unsigned)(m->right-m->left+2));
        y=m->top+(int)rnd((unsigned)(m->bottom-m->top+2));
        if (x<4) x=4;
        if (x>315) x=315;
        if (y<4) y=4;
        if (y>147) y=147;
    }
    uint16_t range=world.telepathy_range;
    world.telepathy_range=2;
    draw_order=next_map_sprite;
    int found=find_troop_sprite(id);
    unsigned at=map_troop_at(x,y);
    draw_order=first_map_sprite;
    world.telepathy_range=range;
    putchar(14);
    putchar(n);
    for (unsigned i=0;i<n;++i) {
        const MapSprite *m=&map_sprites[i];
        put_word((unsigned)m->left); put_word((unsigned)m->top);
        put_word((unsigned)m->right); put_word((unsigned)m->bottom);
        put_word(m->sprite);
        put_word(troop_offset(&world.troops[m->troop-1]));
        putchar(m->flags);
        put_word(0); put_word(0);
    }
    put_word(troop_offset(&world.troops[id-1]));
    putchar(found<0 ? 0xff : found);
    put_word((unsigned)x); put_word((unsigned)y);
    put_word(at ? troop_offset(&world.troops[at-1]) : 0);
    map_sprite_count=0;
}

/* 15D50 invalidate_map_location through 162C9 in each view. */
static void invalidate_query(void)
{
    static const uint8_t views[]={0,DETAIL_VIEW,OVERVIEW_VIEW,DETAIL_VIEW|OVERVIEW_VIEW};
    uint8_t view=session.display_flags, changes=session.map_changes;
    uint16_t redraw=session.map_redraw;
    PanelBounds rect=map_rectangle, inset=overview_rectangle;
    session.display_flags=views[rnd(4)];
    session.map_redraw=0;
    session.map_changes=(uint8_t)rnd(256);
    map_rectangle.left=(uint16_t)rnd(160); map_rectangle.right=(uint16_t)(map_rectangle.left+rnd(200));
    map_rectangle.top=(uint16_t)rnd(80); map_rectangle.bottom=(uint16_t)(map_rectangle.top+rnd(120));
    overview_rectangle.left=(uint16_t)rnd(150);
    overview_rectangle.top=(uint16_t)rnd(50);
    const Site *s=&world.sites[rnd(LOCATIONS)];
    centre_lon=rnd(2) ? (uint16_t)rnd(65536) : (uint16_t)(s->longitude+rnd(2000)-1000);
    centre_lat=(int)rnd(197)-98;
    ui.overview_longitude=rnd(2) ? (uint16_t)rnd(65536) : (uint16_t)(s->longitude+rnd(8000)-4000);
    ui.overview_latitude=(int16_t)((int)rnd(197)-98);
    int detail=session.display_flags&DETAIL_VIEW;
    putchar(15);
    putchar(session.display_flags);
    putchar(session.map_changes);
    fwrite(&map_rectangle,1,8,stdout);
    put_word(site_offset(s));
    put_word(detail ? centre_lon : ui.overview_longitude);
    put_word((unsigned)(detail ? centre_lat : ui.overview_latitude));
    put_word(detail ? CENTRE_X : overview_rectangle.left+85u);
    put_word(detail ? CENTRE_Y : overview_rectangle.top+51u);
    invalidate_map_location(site_offset(s));
    putchar(session.map_changes);
    session.display_flags=view;
    session.map_changes=changes;
    session.map_redraw=redraw;
    map_rectangle=rect;
    overview_rectangle=inset;
}

/* 1B69A around 1B647: the overview projection from 1980/1982 and
   DCFA/DCFC while the detail centre stays in 197C/197E. */
static void overview_projection(void)
{
    int lon=(int)rnd(65536), lat=(int)rnd(197)-98;
    uint16_t detail_lon=(uint16_t)rnd(65536);
    int detail_lat=(int)rnd(197)-98;
    uint16_t inset_lon=(uint16_t)(lon+rnd(8000)-4000);
    int inset_lat=(int)rnd(197)-98, x, y;
    overview_rectangle.left=(uint16_t)rnd(150);
    overview_rectangle.top=(uint16_t)rnd(50);
    world_to_map_point(OVERVIEW_VIEW,lon,lat,inset_lon,inset_lat,&x,&y);
    putchar(16);
    put_word((unsigned)lon); put_word((unsigned)lat);
    put_word(detail_lon); put_word((unsigned)detail_lat);
    put_word(inset_lon); put_word((unsigned)inset_lat);
    put_word(overview_rectangle.left+85u); put_word(overview_rectangle.top+51u);
    put_word((unsigned)x); put_word((unsigned)y);
}

/* 1DAAA set_cursor_rectangle and 1DAA3 clear_cursor_rectangle. */
static void cursor_rectangle_query(void)
{
    PanelBounds r={0};
    set_cursor_rectangle(&r);
    int set=cursor_rectangle==&r;
    clear_cursor_rectangle();
    putchar(17);
    putchar(set);
    putchar(cursor_rectangle==NULL);
}

/* 157E5 build_region_colours for both overlays. */
static void region_colours_query(void)
{
    uint8_t colours[256];
    int overlay=rnd(2) ? 2 : 0;
    build_region_colours(colours,overlay);
    putchar(18);
    putchar(overlay);
    fwrite(colours,1,sizeof colours,stdout);
}

/* 1617A draw_horizontal_sprite_stack: the step and count of stack_step,
   rooms narrower than one icon included. */
static void stack_query(void)
{
    int x,room,span,count,drawn,step;
    /* A room left with under two pixels gives 161B3 CX zero and a
       65536-pass LOOP; the port draws nothing there, so it is not sampled. */
    do {
        x=(int)rnd(120); room=(int)rnd(rnd(4) ? 220 : 24); span=1+(int)rnd(60);
        count=1+(int)rnd(rnd(2) ? 12 : 255); drawn=count;
        step=stack_step(room,span,&drawn);
    } while (!drawn);
    putchar(19);
    put_word((unsigned)x); put_word((unsigned)room); put_word((unsigned)span);
    put_word((unsigned)count); put_word((unsigned)step); put_word((unsigned)drawn);
}

/* The DS offset of a sequence pointer: marker_data at 1692, the focus
   rings at 18FD and 1916. */
static unsigned sequence_offset(const uint8_t *p)
{
    if (!p) return 0;
    if (p>=marker_data && p<marker_data+sizeof marker_data) return 0x1692u+(unsigned)(p-marker_data);
    if (p>=focus_ring && p<focus_ring+sizeof focus_ring) return 0x18fdu+(unsigned)(p-focus_ring);
    if (p>=distant_focus_ring && p<distant_focus_ring+sizeof distant_focus_ring)
        return 0x1916u+(unsigned)(p-distant_focus_ring);
    return 0xffff;
}

/* 3CBE, the 3CC0 entries, 4752 and the D828 seed. */
static void put_sprite_list(void)
{
    put_word(map_sprite_count);
    for (unsigned i=0;i<map_sprite_count;++i) {
        const MapSprite *m=&map_sprites[i];
        put_word((unsigned)m->left); put_word((unsigned)m->top);
        put_word((unsigned)m->right); put_word((unsigned)m->bottom);
        put_word(m->sprite);
        put_word(troop_offset(&world.troops[m->troop-1]));
        putchar(m->flags);
        put_word(sequence_offset(m->next)); put_word(sequence_offset(m->start));
    }
    put_word(focus_sprite<0 ? 0 : 0x3cc0u+17u*(unsigned)focus_sprite);
    put_word(random_range_state());
}

static uint8_t *onmap;
static size_t onmap_size;

/* The marker list operations on the detail map: 18461 refresh (with
   1846C and 16757), 16715 over every visible troop, 1697C and 169A3 for
   the focus ring and 1C661. The starting list comes from 16715. */
static void marker_query(void)
{
    const Site *s=&world.sites[rnd(LOCATIONS)];
    centre_lon=rnd(2) ? (uint16_t)rnd(65536) : (uint16_t)(s->longitude+rnd(3000)-1500);
    centre_lat=rnd(2) ? (int)rnd(197)-98 : s->latitude+(int)rnd(30)-15;
    draw_order=next_map_sprite;
    map_sprite_count=0;
    focus_sprite=-1;
    unsigned op=rnd(6);
    if (op!=1) {
        draw_visible_map_troops(onmap,onmap_size,centre_lon,centre_lat);
        if (map_sprite_count && rnd(2)) {
            unsigned id=map_sprites[rnd(map_sprite_count)].troop;
            add_troop_focus_ring(onmap,onmap_size,id);
        }
    }
    random_range_stir((uint16_t)rnd(65536));
    unsigned id=map_sprite_count && rnd(4) ? map_sprites[rnd(map_sprite_count)].troop : 1+rnd(67);
    unsigned index=map_sprite_count ? rnd(map_sprite_count) : 0;
    int dx=(int)rnd(41)-20, dy=(int)rnd(41)-20;
    if (op==4 && !map_sprite_count) op=3;
    PanelBounds damage;
    damage.left=(uint16_t)rnd(320), damage.top=(uint16_t)rnd(152);
    damage.right=(uint16_t)(damage.left+rnd(rnd(3) ? 321-damage.left : 40));
    damage.bottom=(uint16_t)(damage.top+rnd(rnd(3) ? 153-damage.top : 40));
    /* 1C6AD: D83C within the map, no front panels (DBE0 clear). */
    PanelBounds saved_damage=damage_clip;
    uint8_t saved_opening=ui.opening;
    int panels[4]={ report_panel,popup_site,inset_visible,instructions_visible };
    unsigned saved_summary=summary_troop;
    if (op>=4) {
        damage_clip.left=(uint16_t)rnd(200), damage_clip.top=(uint16_t)rnd(100);
        damage_clip.right=(uint16_t)(damage_clip.left+rnd(321-damage_clip.left));
        damage_clip.bottom=(uint16_t)(damage_clip.top+rnd(153-damage_clip.top));
        ui.opening=(uint8_t)(rnd(4) ? 0 : 1+rnd(255));
        report_panel=popup_site=inset_visible=instructions_visible=0;
        summary_troop=0;
    }
    putchar(20);
    putchar(op);
    fwrite(&damage_clip,1,8,stdout);
    putchar(ui.opening);
    put_word(centre_lon); put_word((unsigned)centre_lat);
    put_word(troop_offset(&world.troops[id-1]));
    put_word(0x3cc0u+17u*index);
    put_word((unsigned)dx); put_word((unsigned)dy);
    put_sprite_list();
    switch (op) {
    case 0: refresh_troop_marker(id); break;
    case 1: draw_visible_map_troops(onmap,onmap_size,centre_lon,centre_lat); break;
    case 2: add_troop_focus_ring(onmap,onmap_size,id); break;
    case 3: remove_troop_focus_ring(); break;
    case 4:
        repaint=1, repaint_size=0;
        step_moving_sprite(&map_sprites[index],dx,dy);
        repaint=0;
        break;
    default:
        fwrite(&damage,1,8,stdout);
        repaint=1, repaint_size=0;
        invalidate_sprite_rectangle(repaint_page,map_palette,onmap,onmap_size,&damage);
        repaint=0;
    }
    put_sprite_list();
    if (op>=4) {
        put_word(repaint_size);
        fwrite(repaint_log,1,repaint_size,stdout);
    }
    damage_clip=saved_damage;
    ui.opening=saved_opening;
    report_panel=panels[0], popup_site=panels[1];
    inset_visible=panels[2], instructions_visible=panels[3];
    summary_troop=saved_summary;
    map_sprite_count=0;
    focus_sprite=-1;
    draw_order=first_map_sprite;
}

/* 160AC on a site whose stock and battle flag vary; the gauge needs a
   1627E battle, so some queries mark the site occupied (flag 2). */
static void equipment_query(void)
{
    Site *s=&world.sites[rnd(LOCATIONS)];
    Site saved=*s;
    if (!rnd(4)) s->flags^=2;
    for (int i=0;i<7;++i)
        s->equipment[i]=(uint8_t)(rnd(3) ? 0 : rnd(4) ? rnd(8) : rnd(256));
    int x=(int)rnd(200), cursor=(int)rnd(110), bottom=cursor+10+40+(int)rnd(60);
    for (int i=0;i<7;++i)
        equipment_columns[i][0]=(uint16_t)rnd(65536), equipment_columns[i][1]=(uint16_t)rnd(65536);
    putchar(22);
    put_word(site_offset(s));
    putchar((int)sizeof *s);
    fwrite(s,1,sizeof *s,stdout);
    put_word((unsigned)x); put_word((unsigned)cursor); put_word((unsigned)bottom);
    fwrite(equipment_columns,1,sizeof equipment_columns,stdout);
    popup_record=1, repaint_size=0;
    int ok=draw_map_equipment_or_battle(repaint_page,map_palette,onmap,onmap_size,s,x,cursor,bottom);
    popup_record=0;
    putchar(ok);
    put_word(repaint_size);
    fwrite(repaint_log,1,repaint_size,stdout);
    fwrite(equipment_columns,1,sizeof equipment_columns,stdout);
    *s=saved;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    onmap=archive_load("ONMAP.HSQ",&onmap_size);
    if (!onmap) return 1;
    for (unsigned round=0;round<60;++round) {
        randomize_world(round);
        emit_state();
        if (!round) {
            putchar(21);
            put_word((unsigned)(onmap_size&0xffff)); put_word((unsigned)(onmap_size>>16));
            fwrite(onmap,1,onmap_size,stdout);
        }
        for (int i=0;i<200;++i) nearest();
        for (int i=0;i<40;++i) lookup();
        for (int i=0;i<60;++i) distances();
        for (int i=0;i<40;++i) columns();
        for (int i=0;i<40;++i) popup_query();
        for (int i=0;i<100;++i) cursor_query();
        for (int i=0;i<100;++i) projection();
        for (int i=0;i<10;++i) centre();
        for (int i=0;i<10;++i) clips();
        for (int i=0;i<100;++i) hit_query();
        for (int i=0;i<60;++i) animation_query();
        for (int i=0;i<60;++i) troop_projection();
        for (int i=0;i<60;++i) sprite_list_query();
        for (int i=0;i<60;++i) invalidate_query();
        for (int i=0;i<30;++i) overview_projection();
        cursor_rectangle_query();
        for (int i=0;i<2;++i) region_colours_query();
        for (int i=0;i<20;++i) stack_query();
        for (int i=0;i<40;++i) marker_query();
        for (int i=0;i<20;++i) equipment_query();
    }
    putchar(0);
    free(onmap);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

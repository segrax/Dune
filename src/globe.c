#include "globe.h"
#include "panel.h"
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "travel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { COLUMNS = 0xcda, ROWS = 55, SITES = 70 };
static uint8_t *globe, *fresk, *icons;
static size_t fresk_size, icon_size;
static unsigned terrain_palette[256];
static const uint8_t *rows[ROWS];
static int centre[99], ready; /* the tilt is ui.globe_tilt, DS:2460 */
enum { MERIDIANS=398, GLOBE_TICKS=110 };
static unsigned phase_ticks;
static int showing_results;
static void (*present_view)(void);

void globe_set_present(void (*present)(void))
{
    present_view=present;
}
static uint8_t background[320*152];

/* 1B915, the closing slide, runs through globe_tick; its panels
   accumulate on the front page. slide.base holds the opening view of
   1B8F3 (1C474). */
static struct {
    uint8_t base[320*152], frame[320*152];
    int active, offset;
    unsigned elapsed;
} slide;

const uint8_t *globe_panel_frame(void)
{
    return slide.active ? slide.frame : NULL;
}

static int panels(uint8_t *screen,unsigned *pal,int offset)
{
    PanelBounds clip;
    reset_sprite_clip(&clip); /* 1B87E */
    return sprite_draw_clipped(fresk,fresk_size,0,screen,pal,offset,0,
                               clip.left,clip.top,clip.right,clip.bottom) &&
           sprite_draw_clipped(fresk,fresk_size,1,screen,pal,214-offset,0,
                               clip.left,clip.top,clip.right,clip.bottom);
}

static int slide_step(unsigned *pal)
{
    return panels(slide.frame,pal,slide.offset);
}

void globe_close(void)
{
    slide.active=0;
    free(globe);
    free(fresk);
    free(icons);
    globe = fresk = icons = NULL;
    ready = 0;
}

/* Port helper: the ONMAP terrain the DOS keeps resident from the map
   screens and the ICONES sheet of the globe panels. */
static int load_globe_art(uint8_t *screen)
{
    if (icons) return 1;
    size_t size;
    uint8_t *map = archive_load("ONMAP.HSQ", &size);
    if (!map) return 0;
    /* Entries the ONMAP palette chunk leaves keep the DAC (FFFFFFFF). */
    memset(terrain_palette,0xff,sizeof terrain_palette);
    int ok = sprite_draw(map,size,0,screen,terrain_palette,320,0);
    free(map);
    if (!ok) return 0;
    icons = archive_load("ICONES.HSQ", &icon_size);
    return icons!=NULL;
}

static void orient(int longitude,int lat);

/* 1B8A7 load_globe_data. 1B8AF reads GLOBDATA (resource 92h) to 4C60,
   1B8BA init_globe_view (1BA75) turns to 197C/197E, 1B8C0 selects
   sheet 1 (FRESK) and 1B8C3 jumps to 1C0F4, which publishes the page.
   GLOBDATA and FRESK do not change, so the port reads each once; it
   publishes at the frame boundary. */
static int load_globe_data(int longitude,int lat)
{
    if (!globe) {                                     /* 1B8AF */
        size_t size;
        globe = archive_load("GLOBDATA.HSQ", &size);
        if (!globe || size < COLUMNS + 64*200) goto fail;
        const uint8_t *p = globe;
        for (int i=0; i<ROWS; ++i) {
            rows[i] = p;
            int n = 255 - *p++;
            if (!n || n>64) goto fail;
            while (n--) if (*p++ > 98) goto fail;
        }
        for (int x=0; x<64; ++x)
            for (int a=0; a<=98; ++a)
                if (globe[COLUMNS+x*200+a]>196) goto fail;
    }
    orient(longitude,lat);                            /* 1B8BA */
    if (!fresk) fresk = archive_load("FRESK.HSQ", &fresk_size); /* 1B8C0 */
    if (!fresk) goto fail;
    return 1;                                         /* 1B8C3 */
fail:
    globe_close();
    return 0;
}

/* The globe as the open screens leave it: art, data and the view. */
static int load_globe(uint8_t *screen,int longitude,int lat)
{
    return load_globe_art(screen) && load_globe_data(longitude,lat);
}

/* 1BA2D and 1BD25. The tilt table encodes north in the high byte
   and a reversed meridian in the sign bit of the low byte. */
static int project(int column, int angle, int *offset)
{
    const uint8_t *p = globe + COLUMNS + column*200;
    int a = abs(angle);
    int reverse = a > 98;
    if (reverse) a = 197-a;
    int lat = p[a]/2;
    *offset = reverse ? latitude[lat][1]-p[a+100] : p[a+100];
    return angle<0 ? -lat : lat;
}

/* 1BC4E, 1BD25. The pointer uses x=160 as its origin on both halves.
   DNVGA draws the two central pixels at 159 and 160. */
int globe_point(int x, int y, int *longitude, int *lat)
{
    if (!ready || !map_origin || !longitude || !lat ||
        x<96 || x>=224 || y<25 || y>133)
        return 0;
    const uint8_t *row = rows[abs(y-79)];
    int col = abs(x-160), delta;
    if (col >= 255-row[0]) return 0;
    int angle = ui.globe_tilt + (y<79 ? -row[col+1] : row[col+1]);
    *lat = project(col,angle,&delta);
    int width = 2*latitude[abs(*lat)][1];
    int pos = centre[abs(*lat)] + (x<160 ? -delta : delta);
    *longitude = ((pos+width)%width)*65536/width;
    return 1;
}

/* 1BAF2. Invert the column lookup, unfold the far side, and find
   the closest matching row within the visible part of the disc. */
static int marker(int longitude, int lat, int *x, int *y)
{
    if (ui.opening) return 0; /* 1BAF2 returns through 1BAF1 */
    if (abs(lat)>98) return 0;
    int r = latitude[abs(lat)][1];
    int dx = ((longitude*2*r+32768)>>16) - centre[abs(lat)];
    if (dx>=r) dx -= 2*r;
    if (dx< -r) dx += 2*r;
    int far_side = abs(dx)>=r/2;
    int dist = far_side ? 2*(r/2)-abs(dx) : abs(dx);
    int angle = 0, col;
    for (col=0; col<64; ++col) {
        const uint8_t *p = globe+COLUMNS+col*200;
        int a = angle;
        while (a<99 && p[a]!=2*abs(lat)) ++a;
        if (a==99) break;
        angle = a;
        if (dist<=p[a+100]) break;
    }
    if (col==64) return 0;
    if (far_side) angle = 197-angle;
    if (lat<0) angle = -angle;
    /* 1BB90 searches 128 tilt entries starting 64 above centre.
       The last candidate is 63 below, even if row rounding would
       still place the flag on the edge of the disc. */
    int diff = angle-ui.globe_tilt, best=3;
    if (diff < -63 || diff>64) return 0;
    for (int row=0; row<54 && col<255-rows[row][0]; ++row) {
        int d = rows[row][col+1]-abs(diff);
        if (d>=0 && d<best) {
            *x = 160 + (dx<0 ? -col : col);
            *y = 79 + (diff<0 ? -row : row);
            best = d;
            if (!d) break;
        }
    }
    return best<3;
}

/* DNVGA 1D4C and 1DC9. The driver patches the branch between modes. */
static uint8_t colour(uint8_t tile, int results)
{
    int zone = tile&48, value = tile&15;
    if (results)
        return (uint8_t)(value + (zone==48 ? 48 : zone ? 32 : 16));
    return (uint8_t)(16 + value + (zone==16 && value<8 ? 12 : 0));
}

/* 1B9E0 and 1B9F6. The equator is the master index. */
static void meridians(int cell)
{
    cell=(cell+MERIDIANS)%MERIDIANS;
    int fraction = (cell*65536+32768)/398;
    centre[0] = cell;
    for (int i=1; i<=98; ++i)
        centre[i] = (fraction*2*latitude[i][1])>>16;
}

static void surface(uint8_t *screen,int results)
{
    for (int y=-54; y<=54; ++y) {
        const uint8_t *row = rows[abs(y)];
        uint8_t *out = screen + (79+y)*320+160;
        for (int x=0; x<255-row[0]; ++x) {
            int delta;
            int ring = project(x,ui.globe_tilt+(y<0 ? -row[x+1] : row[x+1]),&delta);
            const uint16_t *l = latitude[abs(ring)];
            int width = l[1]*2, c = centre[abs(ring)];
            const uint8_t *src = map_origin + (ring<0 ? -l[0] : l[0]);
            out[-x-1] = colour(src[(c+width-delta)%width],results);
            out[x] = colour(src[(c+delta)%width],results);
        }
    }
}

static int icon(int id, uint8_t *page, unsigned *pal, int x, int y)
{
    return sprite_draw(icons,icon_size,id,page,pal,x,y);
}

static uint8_t target_height[6], bar_height[6];
static unsigned bar_ticks;

static int label(uint8_t *page,const TextPlacement *p,int small)
{
    const uint8_t *end=NULL;
    const uint8_t *text=get_text_pointer(p->text,&end);
    if (!text) return 0;
    /* 1BF73 writes the first two figures as percentages and 1BF61
       the others in tens, each after the first digit run. */
    if (p->text>=196 && p->text<=203 && (p->text-196)%3<2) {
        int i=(p->text-196)/3*2+(p->text-196)%3;
        uint8_t *field=skip_decimal_field((uint8_t *)text,end);
        if (field-text<(i<2 ? 3 : 6)) return 0;
        if (i<2) format_decimal3(field,world.results_values[i]);
        else {
            *--field='0';
            format_decimal5(field,world.results_values[i]);
        }
    }
    if (small) select_small_font();
    else select_large_font();
    draw_text_at(page,p->text,p->x,p->y,(uint16_t)(p->ink|p->paper<<8));
    return 1;
}

/* 1BED7. Both views read the latest population and spice totals. */
static int results_labels(uint8_t *page)
{
    world.results_day_reference=world.ticks&0xfff0;
    update_statistics();
    for (int i=0;i<6;++i) {
        unsigned shift=i<2 ? 1 : i<4 ? 4 : 8;
        target_height[i]=(uint8_t)(1+(world.results_values[i]>>shift));
    }
    /* 1BED7. The two entries at 2482 are followed by 2492, FFFFh. */
    uint16_t headings[9];
    memcpy(headings,results_headings,sizeof results_headings);
    headings[8]=headings_end;
    select_large_font();
    draw_positioned_labels(page,headings);
    for (int i=0;i<11;++i) if (!label(page,&results_label_places[i],1)) return 0;
    return 1;
}

/* 1BE1D. Start the display with empty columns. */
int globe_statistics(uint8_t *page,unsigned *pal)
{
    if (!globe && !load_globe(page,0,0)) return 0;  /* Port: the tests */
    for (int i=0;i<2;++i) {
        const SpritePlacement *p=&results_frame[i];
        if (!sprite_draw(fresk,fresk_size,p->sprite,page,pal,p->x,p->y)) return 0;
    }
    memset(bar_height,0,sizeof bar_height);
    bar_ticks=0;
    if (!results_labels(page)) return 0;
    /* 1BE54 installs 1BE57 every 12 ticks and falls into it. */
    return globe_bars(page,pal,12)>=0;
}

/* 1BDBB keeps the partially filled bars. For a column already at its
   target, repeat just the final step to repaint the trend arrow. */
int globe_refresh_results(uint8_t *page)
{
    if (!results_labels(page)) return 0;
    for (int i=0;i<6;++i)
        if (bar_height[i]==target_height[i]) --bar_height[i];
    return 1;
}

/* 1BE57. Cap the visible column at 30, but keep counting to the
   byte target before placing the trend indicator. */
int globe_bars(uint8_t *page,unsigned *pal,unsigned ticks)
{
    int changed=0;
    bar_ticks+=ticks;
    while (bar_ticks>=12) {
        bar_ticks-=12;
        for (int i=0;i<6;++i) {
            if (bar_height[i]==target_height[i]) continue;
            bar_height[i]+=bar_height[i]<target_height[i] ? 1 : -1;
            int x=results_bars[i].x;
            int y=results_bars[i].y-(bar_height[i]<30 ? bar_height[i] : 30);
            if (!icon(55+(i&1),page,pal,x,y) || !icon(57,page,pal,x,y-10)) return -1;
            if (bar_height[i]==target_height[i]) {
                char trend[]={(char)world.results_trends[i],0};
                text_label(page,x+4,y-10,i&1 ? 37 : 63,0,1,trend);
            }
            changed=1;
        }
    }
    return changed;
}

/* 1407E get_world_position, for 1BAF2 and 1BA9E: the location at 114E
   while at a site. Port: no site leaves the travelling position. */
static void player_position(int *lon,int *lat)
{
    if (get_world_position(lon,lat)) return;
    *lon=world.longitude;
    *lat=(int8_t)world.mode;
}

/* 1B98E redraw_globe_with_player: 1B999 present_clip_rectangle puts the
   view on the screen (the window's present_view) with the flag (1B9A2)
   on it; then the next rotation uses the cell after the one just
   published (1B9A8). */
int publish_globe(uint8_t *screen,unsigned *pal)
{
    surface(background,showing_results);
    static const PanelBounds clip={96,15,234,134};
    if (!present_clip_rectangle(screen,background,&clip)) return 0; /* 1B999 */
    int x,y,lon,lat;
    player_position(&lon,&lat);
    if (marker(lon,lat,&x,&y)) {
        const uint8_t *flag=sprite_lookup(icons,icon_size,54,NULL);
        if (!flag || !sprite_draw_clipped(icons,icon_size,54,screen,pal,x,y-flag[2],96,15,234,134)) return 0;
    }
    if (present_view) present_view();
    meridians(centre[0]+1);
    return 1;
}

/* 1B683 shortest_wrapped_delta: the turn from the centre meridian to the
   target, the shorter way round; at half a revolution the positive one. */
static int shortest_wrapped_delta(int target,int current)
{
    int dx=target-current;
    if (dx>MERIDIANS/2) dx-=MERIDIANS;
    if (dx<=-MERIDIANS/2) dx+=MERIDIANS;
    return dx;
}

/* 1BA9E rotate_globe_to_player, the centre item of 1DC6 and 1BC81: 1BAB0
   shortest_wrapped_delta, CX=1 plus one for each axis clamped to 20h meridians or 18h rows, then
   1BAE4 rotate_globe, 1BAE8 tilt_globe and 1BAEB redraw_globe_with_player,
   which shows the step; 1BAEF loops while a step was clamped and 1BAF1
   returns. */
int rotate_globe_to_player(uint8_t *screen,unsigned *pal)
{
    if (!ready) return 0;
    int clamped;
    do {
        int lon,lat;
        player_position(&lon,&lat);                    /* 1BA9E */
        int dx=shortest_wrapped_delta(lon*MERIDIANS>>16,centre[0]); /* 1BAB0 */
        int dy=lat-ui.globe_tilt;
        clamped=dx>=32 || dx<=-32 || dy>=24 || dy<=-24;
        meridians(centre[0]+(dx>32 ? 32 : dx< -32 ? -32 : dx)); /* 1BAE4 */
        ui.globe_tilt=(int16_t)(ui.globe_tilt+(dy>24 ? 24 : dy< -24 ? -24 : dy)); /* 1BAE8 */
        if (!publish_globe(screen,pal)) return 0;            /* 1BAEB */
    } while (clamped);                                 /* 1BAEF */
    return 1;
}

int globe_tick(uint8_t *screen,unsigned *pal,unsigned ticks)
{
    if (!ready) return 0;
    int sliding=slide.active;
    if (sliding) {
        /* One presentation interval (15 ms) per DOS blit. */
        slide.elapsed+=ticks;
        while (slide.active && slide.elapsed>=3) {
            slide.elapsed-=3;
            slide.offset+=16;                 /* 1B91B, the closing slide */
            if (slide.offset>0) slide.active=0;
            else {
                if (!slide_step(pal)) return -1;
                if (present_view) present_view();
            }
        }
    }
    int changed=showing_results ? globe_bars(screen,pal,ticks) : 0;
    if (changed<0) return -1;
    phase_ticks+=ticks;
    if (phase_ticks<GLOBE_TICKS) return changed || sliding;
    unsigned frames=phase_ticks/GLOBE_TICKS;
    phase_ticks%=GLOBE_TICKS;
    meridians(centre[0]+(int)((frames-1)%MERIDIANS));
    return publish_globe(screen,pal) ? 1 : -1;
}

/* Handlers B9B9..B9DA move the planet under the pointer. */
int globe_turn(uint8_t *screen,unsigned *pal,int direction)
{
    if (!ready || (unsigned)direction>4) return 0;
    slide.active=0;
    phase_ticks=0;
    if (direction==4) return rotate_globe_to_player(screen,pal);
    if (direction==1 || direction==3)
        meridians(centre[0]+(direction==1 ? -32 : 32));
    else ui.globe_tilt=(int16_t)(ui.globe_tilt+(direction==0 ? 8 : -8));
    if (ui.globe_tilt>98) ui.globe_tilt=98;
    if (ui.globe_tilt< -98) ui.globe_tilt=-98;
    return publish_globe(screen,pal);
}

static int globe_page(uint8_t *screen,unsigned *pal,int results)
{
    ready = 0;
    if (!screen || !pal || !map_origin || !globe) return 0;
    memset(screen,240,320*152); /* 1B851 fills view 1470 only. */
    for (int i=0;i<256;++i)
        if (terrain_palette[i]!=0xffffffffu) pal[i]=terrain_palette[i];
    if (!sprite_draw(fresk,fresk_size,2,screen,pal,91,20)) return 0;
    slide.active=0;
    showing_results=results;
    runtime.globe_results=results ? 0xff : 0; /* 1B827, 1B96E */
    phase_ticks=0;
    surface(screen,results);
    if (results) {
        if (!globe_statistics(screen,pal)) return 0;
    } else if (!panels(screen,pal,0)) return 0;
    save_view_to_backdrop(background,screen);
    /* The rows are 204A's, which 1B941 set_globe_commands installs and
       1D397 draws after the globe. */
    if (!hud_globe(screen,pal)) return 0;
    ready = 1;
    return 1;
}

/* 1B8F3 open_globe_results: 1B8F3 draws the globe of 1B84A and
   1B8F9 the results of 1BE1D, then 1C474 saves view 1470 with the
   globe of 1B84A (DD02 still 0). Each step restores it (1C43E), draws
   the panels at DD0F (1B87E) and presents (1C4DD), DD0F falling by
   10h while above -6Ah. */
static int open_globe_results(uint8_t *screen,unsigned *pal)
{
    if (!globe_page(screen,pal,1)) return 0;                   /* 1B8F3..1B8F9 */
    save_view_to_backdrop(slide.base,screen);                  /* 1B8FC */
    surface(slide.base,0);
    for (int offset=0; offset>-0x6a; offset-=16) {             /* 1B908..1B912 */
        if (!restore_view_from_backdrop(screen,slide.base) ||  /* 1B8FF */
            !panels(screen,pal,offset)) return 0;              /* 1B902 */
        if (present_view) present_view();                      /* 1B905 */
    }
    return 1;                                                  /* 1B914 */
}

int globe_toggle(uint8_t *screen,unsigned *pal,int results)
{
    if (!ready || !screen || !pal) return 0;
    if (results) {
        /* 1B96B runs the slide before 1B972 redraws the globe over
           its last step. */
        if (!open_globe_results(screen,pal)) return 0;         /* 1B96B */
        save_view_to_backdrop(background,screen);
        return publish_globe(screen,pal);                      /* 1B972 */
    }
    save_view_to_backdrop(slide.frame,screen);
    if (!globe_page(screen,pal,results)) return 0;
    slide.offset=results ? 0 : -96;
    slide.elapsed=0;
    if (!slide_step(pal) || !publish_globe(screen,pal)) return 0;
    slide.active=1;
    return 1;
}

/* 1BA75 init_globe_view. Its 1BA86..1BA93 clamp of the tilt away from
   the equator is in the callers' latitudes. */
static void orient(int longitude,int lat)
{
    meridians((uint16_t)longitude*MERIDIANS>>16);
    ui.globe_tilt=(int16_t)(lat < -98 ? -98 : lat > 98 ? 98 : lat); /* 1BA96 */
}

int globe_intro(uint8_t *screen, int longitude, int lat)
{
    ready = 0;
    if (!map_origin || !load_globe(screen,longitude,lat)) return 0;
    surface(screen,0);
    return 1;
}

int globe_draw(uint8_t *screen, unsigned *palette, int longitude, int lat)
{
    ready = 0;
    if (!screen || !palette || !map_origin || !load_globe(screen,longitude,lat)) return 0;
    return globe_page(screen,palette,0);
}

int globe_results(uint8_t *screen, unsigned *palette, int longitude, int lat)
{
    ready = 0;
    if (!screen || !palette || !map_origin || !load_globe(screen,longitude,lat)) return 0;
    return globe_page(screen,palette,1);
}

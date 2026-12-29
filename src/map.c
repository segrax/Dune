#include "map.h"
#include "flight.h"
#include "dispatch.h"
#include "panel.h"
#include "pointer.h"
#include "play.h"
#include "archive.h"
#include "combat.h"
#include "init.h"
#include "mixer.h"
#include "phrase.h"
#include "portrait.h"
#include "sheet.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "hud.h"
#include "travel.h"
#include "troops.h"
#include "economy.h"
#include "story.h"
#include "map_wide.h"  /* Port: enhancement */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LOCATIONS=70, CENTRE_X=160, CENTRE_Y=76,
       DETAIL_VIEW=0x80, OVERVIEW_VIEW=0x40, HINT_VIEW=1 };

/* DS:A5C0. The high byte of the saved row is the view at 15E09. */
#pragma pack(push,1)
struct marker {
    uint16_t site;
    int16_t x;
    uint8_t y, view;
};
#pragma pack(pop)
_Static_assert(sizeof(struct marker)==6 && offsetof(struct marker,site)==0 &&
               offsetof(struct marker,x)==2 && offsetof(struct marker,y)==4 &&
               offsetof(struct marker,view)==5,"CD map location marker");
static struct marker markers[2*LOCATIONS+1]; /* detail, inset, zero site */
static int inset_site;
/* 4723 is session.overview_drag; the port keeps the last pointer here. */
static struct { int x,y; } overview_drag;
static uint8_t legend[8][158];

/* 3CBE counts the entries of the moving sprite list at 3CC0, 11h bytes
   each (1C60B): the rectangle with exclusive right and bottom, the
   sprite, the troop record, the flags, and the next and first frames
   of the sequence. 4752 points at the focus ring's entry; the port
   keeps its index. The port's capacity allows every troop twice, as
   a moving troop may still be on a site list, plus the ring. */
typedef struct {
    int left, top, right, bottom;
    unsigned sprite, troop;
    uint8_t flags;
    const uint8_t *next, *start;
} MapSprite;
enum { SPRITE_ANIMATED=1, SPRITE_ONCE=2, SPRITE_FOCUS=0x40, SPRITE_REMOVED=0x80,
       MAP_SPRITES=2*67+1 };
static MapSprite map_sprites[MAP_SPRITES];
static unsigned map_sprite_count;
static int focus_sprite=-1;

/* DS:2786, the draw order 1C6AD follows: 1C827 by default, 1C835 from
   15A86 until 15ADF puts 1C827 back. */
static int first_map_sprite(MapSprite *const *list,unsigned n);
static int next_map_sprite(MapSprite *const *list,unsigned n);
static int (*draw_order)(MapSprite *const *list,unsigned n)=first_map_sprite;
/* 16B34 tick_map_markers in the timed callback list DC66: 15A66 adds it
   and 15ADF removes it (1DA5F). 1D9D2 calls it on every screen, so it
   steps the list wherever it is dispatched. The port presents the moved
   sprites from the screen's own tick, which markers_moved signals. */
static void tick_map_markers(void);
static int markers_moved;
static uint8_t landscape[320*152], below_popup[320*152];
static int popup_site, inset_visible;
/* 46F7, the kind of the open popup plus one, and 46D8, which skips the
   close effect of 15F91 once. 46F7 only counts while popup_site is set. */
static int popup_kind;
/* DS:4710 is the inset rectangle. 15406 copies the saved corner into
   its first two words and 179EE moves it beside a chief's marker; 1542F
   sets the far edges. DS:46E3 is the map rectangle, copied from
   1482 by 15A56. DS:DC58 points at the rectangle that 1DC6A tests.
   dispatch_inset stands for 4720=18F3 (test_dispatch_overview); 4722 is
   session.overview_flag. 197C and 197E hold the detail centre; 1541F
   copies them to 1980 and 1982. */
#define overview_rectangle session.overview_rectangle
static PanelBounds map_rectangle;
static const PanelBounds *cursor_rectangle;
static PanelBounds sprite_clip={0,0,320,152}, damage_clip={0,0,320,152}; /* DS:D834, D83C */
static const PanelBounds view_bounds={0,0,320,152}; /* DS:1470 */

/* 15B99. Four MOVSW, with DS and ES equal. */
static void copy_rectangle_words(PanelBounds *to,const PanelBounds *from)
{
    *to=*from;
}

/* 15B96. SI=46E3, destination supplied by the caller. */
static void copy_map_rectangle(PanelBounds *to)
{
    copy_rectangle_words(to,&map_rectangle);
}

/* 15B93. Direct sprite draws use D834. */
static void set_map_sprite_clip(void)
{
    copy_map_rectangle(&sprite_clip);
}

/* 15B8D. 1C6AD uses the secondary clip for damaged regions. */
static void set_map_clips(void)
{
    copy_map_rectangle(&damage_clip);
    set_map_sprite_clip();
}

static int dispatch_inset;
static uint16_t centre_lon;
static int centre_lat;
/* 46EB bit 6 on the strategy map. It outlives the native redraws, so
   only the redraw that opens the inset copies the centre (1541F). */
static int overview_open;
static unsigned summary_troop;
static int instructions_visible; /* DBE0=194A */
static struct {
    int x,y,left,top,height;
    unsigned remaining;
} popup;
enum { POPUP_STEP_MS=3*5, POPUP_DURATION=15*POPUP_STEP_MS };
/* Port: 1C0E8 is blocking in DOS. As for popup.remaining, advance
   the closing report on map ticks after the menu releases the panel. */
static unsigned report_close_remaining;

/* The front page under the outline of 1C0E8, the effect of 17B0F and
   17B2B, which the window shows through map_popup_frame. */
static uint8_t effect_back[320*152];

/* 17B1B fill_panel. DNVGA 38DD fills rect SI with its fill byte [si+9]
   inside the outline [si+8]; 17B28 1C551 shows it on the front page. */
static void fill_panel(uint8_t *page,const PanelRect *panel)
{
    fill_bordered_panel(page,panel);
}

/* 17B0F open_panel_effect. It clears 46D8, 17B17 1C0E8 runs effect AL
   from D816 to rect SI over the front page, and 17B1B fills the panel.
   The opening report uses the clock already started by begin_report in
   play.c. */
static unsigned panel_effect; /* AL of the running 1C0E8 effect */
static void open_panel_effect(uint8_t *page,unsigned effect,const PanelRect *panel)
{
    session.skip_panel_close=0;                      /* 17B0F */
    panel_effect=effect;
    report_close_remaining=0;
    memcpy(effect_back,page,sizeof effect_back);     /* 17B17 */
    popup.remaining=effect==6 ? POPUP_DURATION : 0;
    fill_panel(page,panel);                          /* 17B1B */
}

/* 17B2B close_panel_effect. 17B30 skips the effect while 46D8 is set
   (17B36, a map change); 17B32 jumps to 1C0E8 over the front page. */
static void close_panel_effect(const uint8_t *page,unsigned effect)
{
    popup.remaining=report_close_remaining=0;
    if (session.skip_panel_close) return;            /* 17B2B */
    panel_effect=effect;
    if (page) memcpy(effect_back,page,sizeof effect_back); /* 17B32 */
    if (effect==4) report_close_remaining=REPORT_DURATION;
    else popup.remaining=POPUP_DURATION;
}
/* DS:DBE0, the front-buffer panel slot. 179EE points it at the report
   rectangle 18E9 and 17B58 clears it. While it is set 1C6AD restores the
   front buffer inside it after every sprite redraw, so a report that a
   map arrow leaves open (18850) survives 15A9A. report_front holds the
   panel's pixels across the port's whole-page redraw. */
static int report_panel;
/* DS:4758, the chief's troop that 17A9C stores and 168EB reads on the
   overview. */
static unsigned report_chief;
static uint8_t report_front[320*67];
static int report_rectangle(PanelBounds *r);
/* DBE0 names the report rectangle 18E9 or, from 15BB3 until 15BEB, the
   instructions 194A (10,10)..(190,64). */
static int front_slot(PanelBounds *r)
{
    if (report_panel) return report_rectangle(r);
    if (!instructions_visible) return 0;
    *r=(PanelBounds){10,10,191,65};
    return 1;
}
static void save_report_front(const uint8_t *page)
{
    PanelBounds r;
    if (!front_slot(&r)) return;
    for (int y=r.top;y<r.bottom;++y)
        memcpy(report_front+320*(y-r.top)+r.left,page+320*y+r.left,r.right-r.left);
}
static void restore_report_front(uint8_t *page)
{
    PanelBounds r;
    if (!front_slot(&r)) return;
    for (int y=r.top;y<r.bottom;++y)
        memcpy(page+320*y+r.left,report_front+320*(y-r.top)+r.left,r.right-r.left);
}
/* DS:DBE2, the second slot. 17DD9 points it at the stored-equipment
   panel 1940 and 17D68 clears it. 1C7B0 restores it after DBE0, but
   1C7A8 skips both while DBE0 is clear. 15526 puts the inset 4710 here
   behind a report and 15909 clears it; the inset_visible copies stand
   for 4710 in DBE0. */
static const PanelBounds *front_panel;
static uint8_t panel_front[320*152];
static void save_panel_front(const uint8_t *page)
{
    const PanelBounds *r=front_panel;
    if (!report_panel || !r || r->right>320 || r->bottom>152 || r->left>=r->right) return;
    for (int y=r->top;y<r->bottom;++y)
        memcpy(panel_front+320*y+r->left,page+320*y+r->left,r->right-r->left);
}
static void restore_panel_front(uint8_t *page)
{
    const PanelBounds *r=front_panel;
    if (!report_panel || !r || r->right>320 || r->bottom>152 || r->left>=r->right) return;
    for (int y=r->top;y<r->bottom;++y)
        memcpy(page+320*y+r->left,panel_front+320*y+r->left,r->right-r->left);
}

/* get_sprite_pointer through the sheet's table (sheet.h). */
static const SpriteHeader *sheet_sprite(const uint8_t *sheet,size_t size,unsigned sprite)
{
    if (!sheet || size<sizeof(SheetHeader)) return NULL;
    const SheetHeader *header=(const SheetHeader *)sheet;
    if ((size_t)header->table+2*sprite+2>size) return NULL;
    const OffsetTable *table=(const OffsetTable *)(sheet+header->table);
    size_t p=(size_t)header->table+table->offset[sprite];
    if (p+sizeof(SpriteHeader)>size) return NULL;
    return (const SpriteHeader *)(sheet+p);
}

static const Site *location(int id)
{
    return &world.sites[id-1];
}

static int visible(int id)
{
    if (id < 1 || id > LOCATIONS)
        return 0;
    const Site *p = location(id);
    return p->region && p->region != 255 && !(p->flags & 128) && abs(p->latitude) <= 93;
}

int map_next(int selected, int step)
{
    if (selected < 1 || selected > LOCATIONS)
        selected = step < 0 ? 1 : LOCATIONS;
    for (int i = 0; i < LOCATIONS; ++i) {
        selected += step < 0 ? -1 : 1;
        if (selected < 1) selected = LOCATIONS;
        if (selected > LOCATIONS) selected = 1;
        if (visible(selected)) return selected;
    }
    return 0;
}

/* 1D6FE point_inside_panel_rectangle. All four edges are outside. */
int point_inside_panel_rectangle(const PanelBounds *r,int x,int y)
{
    uint16_t dx=(uint16_t)x, bx=(uint16_t)y;
    if (dx<=r->left) return 0;       /* 1D700 */
    if (dx>=r->right) return 0;      /* 1D705 */
    if (bx<=r->top) return 0;        /* 1D70A */
    return bx<r->bottom;             /* 1D70C returns carry */
}

/* 1DAA3 clear_cursor_rectangle. */
void clear_cursor_rectangle(void)
{
    cursor_rectangle=NULL;
}

/* 1DAAA set_cursor_rectangle. */
void set_cursor_rectangle(const PanelBounds *r)
{
    cursor_rectangle=r;
}

/* 15AD9 set_cursor_to_map_rectangle, entered at 15ADC with si=46E3. */
static void set_cursor_to_map_rectangle(void)
{
    set_cursor_rectangle(&map_rectangle);
}

/* 15AD3 restore_map_input: set_input_handlers(1A9E), then 15AD9 with
   si=46E3. */
void restore_map_input(void)
{
    set_input_handlers(INPUT_MAP);
    set_cursor_to_map_rectangle();
}

/* 1DC6A choose_cursor_shape. A picked mixer control forces the
   crosshair and an inset drag the arrow. The rectangle's edges are
   excluded from the crosshair but not from the scroll arrows. */
unsigned choose_cursor_shape(int x,int y)
{
    if (ui.mixer_control) return 1;
    if (session.overview_drag) return 0;
    const PanelBounds *r=cursor_rectangle;
    if (!r || y>=155) return 0;
    if (point_inside_panel_rectangle(r,x,y)) return 1;
    if (y>=r->top && y<r->bottom) {
        if ((unsigned)(r->left-x)<50) return 5;
        if ((unsigned)(x-r->right)<50) return 3;
    } else if (x>=r->left && x<r->right) {
        if ((unsigned)(r->top-y)<25) return 2;
        if ((unsigned)(y-r->bottom)<25) return 4;
    }
    return 0;
}

int map_overview_legend_at(int x,int y)
{
    return inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y) && y>=overview_rectangle.top+96;
}

int map_in_overview(int x,int y)
{
    return inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y);
}

static int dispatch_overview_click(int x,int y);

/* 15C76 left_click_map calls 15944 for a click inside the inset. On the
   strategy map the upper six rows contain a close control and a draggable
   title bar. The legend is left to map_overview_legend_at. */
int map_overview_press(int x,int y)
{
    if (!(inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y)) || y>=overview_rectangle.top+7) return OVERVIEW_NONE;
    return dispatch_overview_click(x,y);
}

/* 1599F. The inset remains at its original position until release.
   Only the outline uses the live coordinates in the save record. */
int map_overview_release(void)
{
    if (!session.overview_drag) return OVERVIEW_NONE;
    session.overview_drag=0;
    if (world.overview_x==overview_rectangle.left && world.overview_y==overview_rectangle.top)
        return OVERVIEW_HANDLED;
    /* 159B8 releases DBE0 before the pan rebuild, not on an unmoved click. */
    inset_visible=0;
    return OVERVIEW_MOVED;
}

/* 159C1. Apply each pointer delta separately. After hitting the edge
   the first inward motion immediately moves the outline again. */
int map_overview_move(int x,int y)
{
    if (!session.overview_drag) return OVERVIEW_NONE;
    if (y>=152) return map_overview_release();
    int left=world.overview_x+x-overview_drag.x;
    int top=world.overview_y+y-overview_drag.y;
    world.overview_x=(uint16_t)(left<5 ? 5 : left>145 ? 145 : left);
    world.overview_y=(uint16_t)(top<5 ? 5 : top>29 ? 29 : top);
    overview_drag.x=x;
    overview_drag.y=y;
    return OVERVIEW_HANDLED;
}

/* 15E6B find_nearest_map_sietch loads AL=20h. The map handlers
   enter at 15E6D with their own exclusive limit already in AL. */
static const Site *find_nearest_map_sietch(int x,int y,unsigned view,unsigned limit,
                                          unsigned *distance)
{
    const Site *best=NULL;
    *distance=0xffff;
    for (const struct marker *m=markers;m->site;++m) {
        const Site *site=site_at(m->site);
        if (site->type>=limit || m->view!=view) continue;
        unsigned d=(unsigned)(abs((int16_t)(m->x-x))+abs((int16_t)(m->y-y)));
        if (d>=*distance) continue; /* 15EB5 keeps the first tie */
        *distance=d;
        best=site;
    }
    return best;
}

int map_pick(int x,int y)
{
    if (x<4 || x>=316 || y<4 || y>=148) return 0;
    unsigned distance;
    const Site *site;
    if (inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y)) {
        /* 15C37..15C49 and 18200..1820D */
        site=find_nearest_map_sietch(x,y,OVERVIEW_VIEW,0xff,&distance);
        if (distance>=9) return 0;
    } else {
        /* 15CB7..15CBF includes both palaces. With 46EB still C0h
           outside the inset, neither list matches and 15CD0 closes it. */
        unsigned view=inset_visible ? DETAIL_VIEW|OVERVIEW_VIEW : DETAIL_VIEW;
        site=find_nearest_map_sietch(x,y,view,0x31,&distance);
        if (distance>=0x14) return 0;
    }
    return (int)(site-world.sites)+1;
}

/* DNVGA 1F25. Horizontal interpolation uses signed byte differences,
   including across the longitude seam. Each sample spans four pixels. */
static void terrain_row(uint8_t *row, int longitude, int y)
{
    const uint16_t *lat = latitude[abs(y)];
    const uint8_t *src = map_origin + (y < 0 ? -lat[0] : lat[0]);
    int width = 2 * lat[1], count = width < 88 ? width : 88;
    int position = width * longitude;
    int x = ((position >> 16) + width - count / 2) % width;
    int column = 200 - 2 * count - ((position >> 14) & 3);
    /* 1FA7 loads [SI-1] before the wrap loop. For a ring beginning
       at the viewport's left edge this is the preceding MAP byte. */
    int previous = (src[x-1] & 15) * 16 + 8;
    for (int i = 0; i <= count; ++i) {
        int value = (src[x] & 15) * 16 + 8;
        int delta = (int8_t)(value - previous) / 4;
        for (int j = 0; j < 4; ++j)
            row[column++] = (uint8_t)(previous + j * delta);
        previous = value;
        if (++x == width) x = 0;
    }
}

/* DNVGA 2023 and 2053 expand each side from the narrower latitude
   ring to the wider one, accumulating one scale factor per scanline. */
static void interpolate(uint8_t rows[5][400], int y)
{
    int a = y < 0 ? 0 : 4, b = 4 - a;
    int radius = latitude[abs(y < 0 ? y : y+1)][1];
    int next = latitude[abs(y < 0 ? y+1 : y)][1];
    int ratio = (next - radius) * 65536 / radius;
    for (int side = -1; side <= 1; side += 2) {
        int pos = side < 0 ? 199 : 200;
        int q = pos, dst[3] = {pos,pos,pos};
        int phase = ratio;
        int step[] = {(ratio/4 + 128)/256, (ratio/2 + 128)/256,
                      (ratio/2 + ratio/4 + 128)/256};
        int carry[] = {step[0],step[1],step[2]};
        for (int i = 0; i < 176 && q >= 0 && q < 400; ++i, pos += side) {
            int value = rows[a][pos];
            int delta = (int8_t)(rows[b][q] - value) / 4;
            for (int j = 0; j < 3; ++j) {
                int row = a == 0 ? j+1 : 3-j;
                value += delta;
                carry[j] += step[j];
                for (int n = 1 + (carry[j] >> 8); n; --n) {
                    if ((unsigned)dst[j] < 400)
                        rows[row][dst[j]] = (uint8_t)value;
                    dst[j] += side;
                }
                carry[j] &= 255;
            }
            phase += ratio;
            q += side * (1 + (phase >> 16));
            phase &= 65535;
        }
    }
}

/* DNVGA 21A0. The polar edges are asymmetric. Each of the four
   scanlines in a latitude band has a width byte and four rim colours. */
static void shade_pole(uint8_t *row,int band,int line)
{
    static const uint8_t north[7][4]={
        {5,3,2,1},{16,13,11,8},{28,25,22,18},{44,39,36,32},
        {63,57,52,48},{89,81,74,68},{138,119,107,97}
    };
    static const uint8_t south[7][4]={
        {1,2,3,5},{8,11,13,16},{19,22,25,28},{32,36,39,44},
        {48,52,57,63},{68,74,81,89},{97,107,119,138}
    };
    static const uint8_t rim[]={28,25,24,23};
    int width=band<0 ? north[-band-87][line] : south[band-86][line];
    for (int i=0;i<width;++i) {
        int shade=i+4-width;
        row[i]=row[311-i]=shade<0 ? 16 : rim[shade];
    }
}

/* 1B6C3 and DNVGA 1E4C, 2243. Draw the 312x144 detail viewport. */
void map_terrain(uint8_t *screen,uint16_t longitude,int latitude0)
{
    if (!screen || !map_origin) return;
    if (latitude0 < -75) latitude0=-75;
    if (latitude0 > 75) latitude0=75;
    /* 2228 recycles the last ring. At the pole short rings leave the
       outside samples intact, even between consecutive redraws. */
    static uint8_t rows[5][400];
    terrain_row(rows[0], longitude, latitude0 - 18);
    for (int block = 0; block < 36; ++block) {
        int y = latitude0 - 18 + block;
        terrain_row(rows[4], longitude, y+1);
        interpolate(rows, y);
        for (int j = 0; j < 4; ++j) {
            uint8_t *out = screen + 320 * (4 + block * 4 + j);
            for (int x = 4; x < 316; ++x)
                out[x] = (uint8_t)(16 + (rows[j][40 + x] >> 4));
            if (y<=-87 || y>=86) shade_pole(out+4,y,j);
        }
        memcpy(rows[0], rows[4], 400);
    }
}

/* 1B647 world_to_map_screen on the detail map. The 16-bit longitude
   difference wraps at half a turn. The caller keeps lat within the 99
   rows of the latitude table. */
static void world_to_map_screen(int lon, int lat, int longitude, int latitude0, int *x, int *y)
{
    int diff = (int16_t)(lon - longitude);
    int product = diff * 8 * latitude[abs(lat)][1];
    *x = CENTRE_X + (product >= 0 ? product / 65536 : -((-product + 65535) / 65536));
    *y = CENTRE_Y + (lat - latitude0) * 4;
}

/* 1B647 with the map bounds that the location callers test. */
static int project(int lon, int lat, int longitude, int latitude0, int *x, int *y)
{
    world_to_map_screen(lon, lat, longitude, latitude0, x, y);
    return *x >= 4 && *x < 316 && *y >= 4 && *y < 148;
}

static int panel(uint8_t *screen, unsigned int *palette, const Site *site)
{
    size_t size;
    uint8_t *icons = archive_load("ICONES.HSQ", &size);
    static const int pieces[][3] = {
        {0,0,152}, {3,228,152}, {14,92,152}, {27,92,159}, {27,92,167},
        {27,92,175}, {27,92,183}, {27,92,191}, {33,255,162},
        {30,284,172}, {32,255,172}
    };
    if (!icons) return 0;
    for (size_t i = 0; i < sizeof pieces / sizeof pieces[0]; ++i) {
        if (!sprite_draw(icons, size, pieces[i][0], screen, palette, pieces[i][1], pieces[i][2])) {
            free(icons);
            return 0;
        }
    }
    free(icons);
    char place[48], suffix[48], kind[48], exit_label[48];
    int type = site->type < 32 ? 68 : site->type == 33 ? 70 : site->type < 40 || site->type >= 48 ? 69 : 71;
    if (!text_read(0, type, 0, kind, sizeof kind) ||
        !text_read(0, site->region, 0, place, sizeof place) ||
        !text_read(0, 12 + site->name, 0, suffix, sizeof suffix) ||
        !text_read(0, 99, 0, exit_label, sizeof exit_label))
        return 0;
    text_draw(screen, 96, 160, 250, kind);
    text_draw(screen, 96, 170, 254, place);
    text_draw(screen, 100 + text_width(place), 170, 254, suffix);
    text_draw(screen, 96, 192, 254, exit_label);
    return 1;
}

static int centered(const uint8_t *sheet,size_t size,unsigned sprite,
                    uint8_t *screen,unsigned *pal,int x,int y);

/* 15E42 map_location_sprite and 15E4F classify_location. The base is
   ICONES 58 on the overview and ONMAP 122 on the detail map; each type
   threshold adds one. Settlements out of telepathy range add five. */
static unsigned map_location_sprite(unsigned view,int id)
{
    const Site *p=location(id);
    unsigned sprite=view&DETAIL_VIEW ? 122 : 58;
    sprite+=(p->type>=32)+(p->type>=33)+(p->type>=40)+(p->type>=48);
    if (p->type<32 && !map_contact(id)) sprite+=5;
    return sprite;
}

/* 1B647 world_to_map_screen in either view. 46EB bit 7 picks the
   fourfold detail scale; on the overview DCF6 and DCF8 are the inset
   centre and the centre is 1980/1982. */
static void world_to_map_point(unsigned view,int lon,int lat,int longitude,int latitude0,int *x,int *y)
{
    if (view&DETAIL_VIEW) {
        world_to_map_screen(lon,lat,longitude,latitude0,x,y);
        return;
    }
    int cx=overview_rectangle.left+85, cy=overview_rectangle.top+51;
    if (view==HINT_VIEW) {
        cx=(hint_view.left+hint_view.right)/2;
        cy=(hint_view.top+hint_view.bottom-1)/2;
    }
    *x=cx+((int16_t)(lon-longitude)*2*latitude[abs(lat)][1]>>16);
    *y=lat+cy-latitude0;
}

/* 162D6 project_and_clip_map_point. The point must fall inside 46E3,
   the map rectangle or, in 1542F, the body of the inset. The port also
   keeps the latitude inside the 99 rows of the table. */
static int project_and_clip_map_point(unsigned view,const PanelBounds *clip,int lon,int lat,
                                      int longitude,int latitude0,int *x,int *y)
{
    if (abs(lat)>98) return 0;
    world_to_map_point(view,lon,lat,longitude,latitude0,x,y);
    return *x>=clip->left && *x<clip->right && *y>=clip->top && *y<clip->bottom;
}

static int draw_map_vegetation(uint8_t *page,unsigned *pal,const uint8_t *sheet,size_t size,
                               uint16_t longitude,int latitude0);

/* 15DCE. Detail and dialogue start at A5C0. An overview redraw
   replaces the tail beginning at the first bit-6 entry or terminator. */
static int draw_visible_map_locations(uint8_t *screen,unsigned *palette,const uint8_t *sheet,
                                      size_t size,unsigned view,uint16_t lon,int lat)
{
    if ((view&DETAIL_VIEW) && !draw_map_vegetation(screen,palette,sheet,size,lon,lat)) return 0;
    struct marker *m=markers;
    if (view&OVERVIEW_VIEW)
        while (m->site && !(m->view&OVERVIEW_VIEW)) ++m;
    for (int id=1;id<=LOCATIONS;++id) {
        const Site *p=location(id);
        if (p->region==255 && p->name==255) break;
        if (p->flags&128) continue;
        int x,y;
        if (!project_and_clip_map_point(view,&map_rectangle,p->longitude,p->latitude,
                                        lon,lat,&x,&y)) continue;
        *m++=(struct marker){(uint16_t)site_offset(p),(int16_t)x,(uint8_t)y,(uint8_t)view};
        if (!centered(sheet,size,map_location_sprite(view,id),screen,palette,x,y)) {
            m->site=0;
            return 0;
        }
    }
    m->site=0;
    return 1;
}

/* 15B69 draw_map_border. Four outlines around 46E3, each one pixel
   further out and two colours lower, from FCh. */
static void draw_map_border(uint8_t *screen)
{
    const PanelBounds *r=&map_rectangle;
    uint8_t c=0xfc;
    int left=r->left, top=r->top, right=r->right, bottom=r->bottom;
    for (int i=0;i<4;++i,c-=2) {
        --left;
        --top;
        draw_panel_line(screen,left,top,right,top,c);
        draw_panel_line(screen,left,bottom,right,bottom,c);
        draw_panel_line(screen,left,top,left,bottom,c);
        draw_panel_line(screen,right,top,right,bottom,c);
        ++right;
        ++bottom;
    }
}

/* 15A9A redraw_dune_map, up to the locations. The troops, commands,
   overview and cursor rectangle follow in map_strategy_at. */
static int redraw_dune_map(uint8_t *screen,unsigned *palette,uint16_t longitude,int latitude0)
{
    size_t size;
    uint8_t *sheet=archive_load("ONMAP.HSQ",&size);
    if (!sheet) return 0;
    map_terrain(screen,longitude,latitude0);
    int ok=draw_visible_map_locations(screen,palette,sheet,size,DETAIL_VIEW,longitude,latitude0);
    free(sheet);
    return ok;
}

/* 15A56 init_dune_map_frame. Port: each whole-page redraw rebuilds
   the frame and clears the marker state 15ADF clears on leaving. */
static int init_dune_map_frame(uint8_t *screen,unsigned *palette,uint16_t longitude,int latitude0)
{
    session.overview_drag=0;
    markers[0].site=0;
    report_close_remaining=popup.remaining=summary_troop=session.summary_record=0;
    map_sprite_count=markers_moved=popup_site=inset_visible=dispatch_inset=0;
    session.popup_site=session.popup_kind=0;
    int entering=draw_order!=next_map_sprite || session.map_redraw!=0x5a9a;
    if (entering) session.marker_phase=0;
    focus_sprite=-1;
    if (!screen || !palette || !world_map)
        return 0;
    if (latitude0 < -75) latitude0 = -75;
    if (latitude0 > 75) latitude0 = 75;
    centre_lon=longitude;
    centre_lat=latitude0;
    /* 15A66 add_timed_callback(16B34, 0Fh). 15A5B jumps past it while
       46EB bit 7 marks the map as up, so it is added once per visit. The
       port's frame runs on every redraw and checks the list instead. */
    if (!timed_callback_installed(TIMED_MAP_MARKERS))
        add_timed_callback(15,TIMED_MAP_MARKERS,tick_map_markers);
    /* 15A56 leaves the DAC alone. ONMAP supplies only its own ranges. */
    /* 15A5B. Preserve the frame across redraws on the same page. A
       freshly supplied page still needs its own border. */
    static uint8_t *framed;
    if (entering || framed!=screen) {
        copy_rectangle_words(&map_rectangle,&strategy_bounds); /* 15A75 */
        draw_map_border(screen); /* 15A78 */
        framed=screen;
        draw_order=next_map_sprite; /* 15A86 [2786]=C835 */
        session.map_redraw=0x5a9a; /* 15A8F */
    }
    set_map_clips(); /* 15A9D */
    uint8_t flags=session.display_flags;
    session.display_flags=DETAIL_VIEW; /* 15AA2 */
    int ok=redraw_dune_map(screen,palette,longitude,latitude0);
    session.display_flags=flags;
    return ok;
}

/* The map is drawn at the detail centre 197C and 197E. Only 15B60, the
   scroll 18846, 1BC70 and the swap 1B69A move it; the selected site
   only names the panel. */
int map_draw(uint8_t *screen,unsigned *palette,int selected)
{
    if (!visible(selected)) return 0;
    const Site *site=location(selected);
    return init_dune_map_frame(screen,palette,ui.globe_longitude,ui.globe_latitude) &&
           panel(screen,palette,site);
}

/* 1813E selects a dashed route in colour 12. */
static void route_line(uint8_t *screen,const PanelBounds *clip,int x,int y,int xe,int ye)
{
    draw_masked_line(screen,clip,x,y,xe,ye,12,0x5555);
}

/* 1813E draw_troop_route for troop id in view, centred on lon and lat.
   181D7 projects each vertex unclipped: the troop, then the prospector
   stops (4718) or the troop's site. Compare the wrapped longitude
   difference with the projected difference. At a seam move the endpoint
   outside 46E3 by 190h. */
static void draw_troop_route(uint8_t *screen,const PanelBounds *clip,unsigned view,unsigned id,
                             int lon,int lat)
{
    if (!screen || !id || id>67) return;
    const Troop *t=&world.troops[id-1];
    if (abs(t->latitude)>98) return;
    int x,y;
    world_to_map_point(view,t->longitude,t->latitude,lon,lat,&x,&y);
    int previous=t->longitude;
    unsigned stops=id==3 ? session.route_count : 1;
    for (unsigned i=0;i<stops && i<3;++i) {
        const Site *stop=id==3 ? site_at(session.route[i]) : site_at(t->location);
        if (!stop || stop==&world.retired_troop_site || abs(stop->latitude)>98) return;
        int x1,y1;
        world_to_map_point(view,stop->longitude,stop->latitude,lon,lat,&x1,&y1);
        int diff=(int16_t)(previous-stop->longitude);
        if ((diff<0)!=(x<x1) && abs(x-x1)>=80) {
            if (x>=clip->left && x<clip->right)
                route_line(screen,clip,x1+(x1<x ? 400 : -400),y1,x,y);
            else
                route_line(screen,clip,x+(x<x1 ? 400 : -400),y,x1,y1);
        } else {
            route_line(screen,clip,x,y,x1,y1);
        }
        previous=stop->longitude;
        x=x1;
        y=y1;
    }
}

/* 1813E on the detail map centred on the selected site, with 46E3 at
   1482. DOS draws the route only from 1542F; tools/check_map.py runs it
   on the detail scale. */
void map_route(uint8_t *screen, int selected, unsigned id)
{
    if (!screen || !visible(selected)) return;
    const Site *centre=location(selected);
    int lon=centre->longitude, lat=centre->latitude;
    if (lat<-75) lat=-75;
    if (lat>75) lat=75;
    static const PanelBounds detail={4,4,316,148};
    draw_troop_route(screen,&detail,DETAIL_VIEW,id,lon,lat);
}

void map_mark_player(uint8_t *screen,int selected)
{
    if (!visible(selected) || world.mode==128 || abs((int8_t)world.mode)>98) return;
    const Site *site=location(selected);
    int x,y;
    if (project(world.longitude,(int8_t)world.mode,site->longitude,site->latitude,&x,&y))
        for (int i=-1; i<=1; ++i) memset(screen+(y+i)*320+x-1,254,3);
}

/* 17C63 and 17C8F. The player's position is 1407E's: the location
   at 114E while at a site. Longitude wraps on the player's parallel. */
static int distance_to(int lon, int lat)
{
    int x,y;
    if (!get_world_position(&x,&y)) return 65536;
    if (abs(y)>98 || !reciprocal[abs(y)]) return 65536; /* Port: 4880 has 99 rows */
    int dx=abs((int16_t)(lon-x))/reciprocal[abs(y)];
    int dy=abs(lat-y);
    return dx>dy ? dx : dy;
}

static int in_range(int lon, int lat)
{
    return distance_to(lon,lat)<=world.telepathy_range;
}

int map_contact(int site)
{
    if (!visible(site)) return 0;
    const Site *p=location(site);
    return in_range(p->longitude,p->latitude);
}

int map_troop_in_range(unsigned id)
{
    if (!id || id>67) return 0;
    const Troop *t=&world.troops[id-1];
    return in_range(t->longitude,t->latitude);
}

int map_troop_contact(unsigned id)
{
    if (!id || id>67) return 0;
    const Troop *t=&world.troops[id-1];
    if (!t->id || ((t->task&0xa0) && t->task!=0x22) || (t->flags&128)) return 0;
    if (world.telepathy_range<2 && t->location!=world.location) return 0;
    return map_troop_in_range(id);
}

/* 15B1E centres the map on the prospector troop at 08E0: 15B2D stores
   its position [si+6] and [si+8] in 197C and 197E (15B60). */
int map_prospectors(void)
{
    const Troop *t=&world.troops[2];
    ui.globe_longitude=t->longitude; /* 15B26 */
    ui.globe_latitude=t->latitude;   /* 15B29 */
    /* Port: the troop's visible site, for the tests. */
    const Site *site=site_at(t->location);
    if (!t->id || (t->task&128) || !site || site==&world.retired_troop_site) return 0;
    int id=(int)(site-world.sites)+1;
    return visible(id) ? id : 0;
}

/* 15B55. The inset click 1593E stores the location's [di+2] and [di+4]
   in 197C and 197E (15B60). */
void center_map_on_location(int site)
{
    if (site<1 || site>70) return;
    ui.globe_longitude=world.sites[site-1].longitude;
    ui.globe_latitude=world.sites[site-1].latitude;
}

static int centered(const uint8_t *sheet,size_t size,unsigned sprite,
                    uint8_t *screen,unsigned *pal,int x,int y)
{
    const SpriteHeader *h=sheet_sprite(sheet,size,sprite);
    if (!h) return 0;
    return sprite_draw_clipped(sheet,size,(int)sprite,screen,pal,
                               x-(h->width_flags&0xfff)/2,y-h->height/2,
                               sprite_clip.left,sprite_clip.top,sprite_clip.right,sprite_clip.bottom);
}

/* 1633B..163EF. Scan both ways from the rounded cell at the centre.
   The paired-tree test reads the adjacent byte even at a ring seam.
   Position jitter comes from the byte offset in MAP.HSQ. */
static int draw_map_vegetation(uint8_t *page,unsigned *pal,const uint8_t *sheet,size_t size,
                   uint16_t longitude,int latitude0)
{
    if (!page || !pal || !sheet || !map_origin || abs(latitude0)>75) return 0;
    for (int y=4;y<148;y+=4) {
        int lat=latitude0+(y-CENTRE_Y)/4;
        const uint16_t *ring=latitude[abs(lat)];
        int base=(int)(map_origin-world_map)+(lat<0 ? -ring[0] : ring[0]);
        int width=2*ring[1];
        if (base<0 || !width || (size_t)(base+width+1)>=world_map_size) return 0;
        for (int step=1;step>=-1;step-=2) {
            int tile=(longitude*width+32768)>>16;
            for (int x=CENTRE_X;x>=4 && x<316;x+=4*step) {
                int offset=base+tile;
                if ((world_map[offset]&0x30)==0x10) {
                    int pair=(world_map[offset+1]&0x30)==0x10;
                    if (!centered(sheet,size,120u+pair,page,pal,
                                  x+(((width+offset)>>2)&3),y+(offset&3))) return 0;
                }
                tile+=step;
                if (tile<0) tile+=width;
                if (tile>=width && step>0) tile-=width;
            }
        }
    }
    return 1;
}

/* Port: standalone draws take the full view, independent of the
   clipping rectangle left by an earlier map or inset. */
int map_vegetation(uint8_t *page,unsigned *pal,const uint8_t *sheet,size_t size,
                   uint16_t longitude,int latitude0)
{
    PanelBounds saved=sprite_clip;
    sprite_clip=(PanelBounds){0,0,320,152};
    int ok=draw_map_vegetation(page,pal,sheet,size,longitude,latitude0);
    sprite_clip=saved;
    return ok;
}

/* 1456C. The region and suffix choose the recording, independent of the
   index of the settlement in the location table. */
unsigned map_place_voice(unsigned place)
{
    const Site *site=site_at(place);
    if (!site || site==&world.retired_troop_site || !site->region || site->region==255) return 0;
    return 0x2bc+(((site->region-1u)<<4)|site->name);
}

/* DNVGA 22EB and 2310. Small windows read one sample per pixel. At
   either pole the driver masks a progressively wider strip on each edge. */
void map_terrain_row(uint8_t *out,int longitude,int y,int columns)
{
    static const uint8_t trim[]={2,4,6,8,11,14,16,19,22,25,28,32,36,41,47,54,65,75};
    /* 22C0 and 22D9 store little-endian colour pairs. */
    static const uint8_t edge[]={28,25,24,23};
    int lat=abs(y);
    int width=latitude[lat][1]*2;
    int count=width<columns ? width : columns;
    int x0=(columns-count)/2;
    int left=(longitude*width>>16)+width-count/2;
    int offset=latitude[lat][0];
    const uint8_t *row=map_origin+(y<0 ? -offset : offset);
    memset(out,0,columns);
    for (int i=0;i<count;++i) out[x0+i]=(uint8_t)(16+(row[(left+i)%width]&15));
    if (lat<70) return;
    int skip=trim[lat-70];
    if (2*skip>columns) { memset(out,0,columns); return; }
    for (int i=0;i<skip;++i) {
        int j=i+4-skip;
        out[i]=out[columns-1-i]=j<0 ? 0 : edge[j];
    }
}

/* 1A28E. DS:22E4 is a PALPLAN sprite list, followed by the
   update rectangle at 22EC and the viewport at 22F4. */
int map_dialogue(uint8_t *page,unsigned *palette,unsigned place,unsigned caption_mode)
{
    if (caption_mode==MIXER_BALLOONS || place==world.location || !place) return 1;
    const Site *target=site_at(place);
    if (!page || !palette || !map_origin || !target || target==&world.retired_troop_site) return 0;
    const SpritePlacement *frame=&hint_frame;
    const PanelBounds *rect=&hint_view;
    int left=rect->left, top=rect->top, right=rect->right, bottom=rect->bottom;
    if (left>=right || top>=bottom || right>320 || bottom>145 || bottom-top>144) return 0;
    size_t size;
    uint8_t *panel=archive_load("PALPLAN.HSQ",&size);
    int ok=panel && sprite_draw(panel,size,frame->sprite,page,palette,frame->x,frame->y);
    free(panel);
    if (!ok) return 0;
    /* 1B714 uses (height-1)/2 for the centre scanline. */
    int cy=(top+bottom-1)/2;
    int lat=target->latitude, limit=86-(cy-top);
    if (lat>limit) lat=limit;
    if (lat< -limit) lat=-limit;
    uint8_t patch[320*152];
    for (int y=top;y<bottom;++y)
        map_terrain_row(patch+y*320+left,target->longitude,lat+y-cy,right-left);
    uint8_t *icons=archive_load("ICONES.HSQ",&size);
    if (!icons) return 0;
    /* 1A2E0..1A2F7. The hint uses the same 15DCE pass, view 1. */
    PanelBounds saved=map_rectangle, saved_clip=sprite_clip;
    copy_rectangle_words(&map_rectangle,rect);
    set_map_sprite_clip();
    ok=draw_visible_map_locations(patch,palette,icons,size,HINT_VIEW,target->longitude,lat);
    /* 1A2FB enters at 162FE with the site itself, bypassing the
       moving-troop branch of 162F2. 16330 subtracts the icon height. */
    int flag_x,flag_y;
    if (ok && project_and_clip_map_point(HINT_VIEW,rect,target->longitude,target->latitude,
                                         target->longitude,lat,&flag_x,&flag_y)) {
        const SpriteHeader *h=sheet_sprite(icons,size,54);
        ok=h && sprite_draw_clipped(icons,size,54,patch,palette,flag_x,flag_y-h->height,
                                     left,top,right,bottom);
    }
    /* Port: restore the caller's viewport on return from the hint. */
    map_rectangle=saved;
    sprite_clip=saved_clip;
    free(icons);
    if (!ok) return 0;
    for (int j=top;j<bottom;++j) memcpy(page+j*320+left,patch+j*320+left,right-left);
    portrait_protect(frame->x,frame->y,130,74);
    session.room_flags=0;
    return 1;
}

/* 16827. Prefer the horizontal axis on equal distances. Only the
   signed high byte of the wrapped longitude difference is used. */
static unsigned moving_troop_sequence(const Troop *t,const Site *site)
{
    int dx=(int8_t)((uint16_t)(site->longitude-t->longitude)>>8);
    int dy=(int16_t)(site->latitude-t->latitude);
    int dir=2;
    if (abs(dx)>=abs(dy)) {
        --dir;
        dy=dx;
    }
    if (dy<0) dir^=2;
    return moving_markers[(t->task&15)>>2][dir];
}

/* 16770. The independent troop branch precedes the marching bit.
   167D2 applies slot variants only to the two indicated sequences. */
static unsigned troop_marker_animation(const Troop *t)
{
    if (t->flags&16) return 0;
    const Site *site=site_at(t->location);
    if (!site || site==&world.retired_troop_site) return 0; /* Port: invalid record */
    if (!(t->flags&128) && (t->task&128)) return (site->flags&16) ? 0x181f : 0;
    if (t->task&64) return moving_troop_sequence(t,site);
    unsigned order=t->task&15, gear=t->gear&0xc0;
    if (t->task&48) {
        if (order || !gear) return idle_markers[order];
        return gear==0x80 ? 0x1813 : gear==0x40 ? 0x1817 : 0x181b;
    }
    if (!order && gear) return gear==0x80 ? 0x17bc : gear==0x40 ? 0x17c9 : 0x1806;
    unsigned seq=task_markers[order];
    if (seq!=0x1774) {
        if (seq!=0x1732) return seq;
        if (site->flags&2) return 0x16aa;
    }
    int slot=(t->slot-1)&7;
    if (slot<3) return seq;
    if (slot==3) return seq+10;
    if (slot==4) return seq+20;
    return seq+30;
}

/* A sequence by its DS offset, inside marker_data (DS:1692). The port
   also requires the terminating zero to lie inside it. */
static const uint8_t *marker_sequence(unsigned offset)
{
    enum { MARKER_DATA=0x1692 };
    if (offset<MARKER_DATA || offset>=MARKER_DATA+sizeof marker_data-3) return NULL;
    const uint8_t *start=marker_data+(offset-MARKER_DATA);
    const uint8_t *end=marker_data+sizeof marker_data;
    /* 1C5D4 tests the next entry. Sprite zero is the idle troop. */
    for (const uint8_t *p=start+3;p<end;p+=3) {
        if (!*p) return start;
        if (end-p<3) return NULL;
    }
    return NULL;
}

/* 1C60B spawn_moving_sprite. 1C202 center_sprite takes half of the
   twelve-bit width and half of the height; the entry keeps the sprite's
   full rectangle. Nothing is drawn until the rectangle is invalidated.
   The frame pointers keep what the slot held; only 1C5CF sets them, and
   only an animated entry reads them. */
static MapSprite *spawn_moving_sprite(const uint8_t *art,size_t size,unsigned sprite,
                                      int x,int y,unsigned troop)
{
    const SpriteHeader *h=sheet_sprite(art,size,sprite);
    if (!h || map_sprite_count>=MAP_SPRITES) return NULL;
    int width=h->width_flags&0x0fff;
    MapSprite *m=&map_sprites[map_sprite_count++];
    m->left=x-(width>>1);
    m->top=y-(h->height>>1);
    m->sprite=sprite;
    m->troop=troop;
    m->flags=0;
    m->right=m->left+width;
    m->bottom=m->top+h->height;
    return m;
}

/* 1C5CF spawn_sprite_sequence. A sequence of more than one frame
   animates from a random frame, so neighbouring markers do not move in
   lockstep; random_inclusive takes the number of frames after the first. */
static MapSprite *spawn_sprite_sequence(const uint8_t *art,size_t size,const uint8_t *seq,
                                        int x,int y,unsigned troop)
{
    if (!seq[3]) return spawn_moving_sprite(art,size,seq[0],x,y,troop);
    MapSprite *m=spawn_moving_sprite(art,size,seq[0],x,y,troop);
    if (!m) return NULL;
    m->start=seq;
    unsigned extra=0;
    while (seq[3*(extra+1)]) ++extra;
    m->next=seq+3*random_range((uint16_t)extra);
    m->flags|=SPRITE_ANIMATED;
    return m;
}

static void invalidate_marker_area(const MapSprite *m);

/* 1C58A remove_moving_sprite. Close the gap and move the focus index
   down with the entries above it (1C5BD). Mark the sprite removed
   before invalidating its bounds so 1C6AD omits it from the redraw. */
static void remove_moving_sprite(int index)
{
    if (index<0 || (unsigned)index>=map_sprite_count) return;
    map_sprites[index].flags|=SPRITE_REMOVED;
    invalidate_marker_area(&map_sprites[index]);
    memmove(&map_sprites[index],&map_sprites[index+1],
            (map_sprite_count-index-1)*sizeof *map_sprites);
    --map_sprite_count;
    /* 1C5C4 compares >=. No second reference (4754) is installed
       by the CD program. The native -1 sentinel precedes slot zero. */
    if (focus_sprite>=index) --focus_sprite;
}

/* 1C661 step_moving_sprite. 18326 and 16B7F both damage the union
   of the old and new rectangles immediately. */
static void step_moving_sprite(MapSprite *m,int dx,int dy)
{
    MapSprite area=*m;
    m->left+=dx;
    m->top+=dy;
    m->right+=dx;
    m->bottom+=dy;
    if (dx<0) area.left=m->left; else area.right=m->right;
    if (dy<0) area.top=m->top; else area.bottom=m->bottom;
    invalidate_marker_area(&area);
}

/* 1C835, the strategy map's draw order (2786 after 15A86). Take the
   entry with the smallest right plus bottom, the later one on a tie;
   the focus ring counts as 7FFFh. Stop when the smallest key has the
   sign bit set. */
static int next_map_sprite(MapSprite *const *list,unsigned n)
{
    uint16_t best=0xffff;
    int index=-1;
    for (unsigned i=0;i<n;++i) {
        if (!list[i]) continue;
        uint16_t key=(uint16_t)(list[i]->right+list[i]->bottom);
        if (list[i]->flags&SPRITE_FOCUS) key=0x7fff;
        if (key>best) continue;
        best=key;
        index=(int)i;
    }
    return best&0x8000 ? -1 : index;
}

/* 1C827, the default draw order: the first entry left in the list. */
static int first_map_sprite(MapSprite *const *list,unsigned n)
{
    for (unsigned i=0;i<n;++i)
        if (list[i]) return (int)i;
    return -1;
}

/* 1C7D4 restore_front_intersection. A protected panel only contributes
   pixels inside both its bounds and the current D834 damage rectangle. */
static void restore_front_intersection(uint8_t *back,const uint8_t *front,
                                       const PanelBounds *panel,const PanelBounds *clip)
{
    if (panel->left>=clip->right || panel->top>=clip->bottom ||
        panel->right<=clip->left || panel->bottom<=clip->top) return;
    int left=panel->left<clip->left ? clip->left : panel->left;
    int right=panel->right>clip->right ? clip->right : panel->right;
    int top=panel->top<clip->top ? clip->top : panel->top;
    int bottom=panel->bottom>clip->bottom ? clip->bottom : panel->bottom;
    if (right<=left || bottom<=top) return;
    for (int y=top;y<bottom;++y)
        memcpy(back+y*320+left,front+y*320+left,right-left);
}

/* 1C6AD. D83C limits the damaged rectangle, D834 then clips each
   sprite. Port: the cursor is drawn on the presentation copy, so
   the temporary 1DBB2/1DBEC around a cursor overlap is unnecessary. */
static int invalidate_sprite_rectangle(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                                       const PanelBounds *r)
{
    /* Port: a local back page keeps the front intact through 1C7BB. */
    static uint8_t back[320*200];
    int left=(int16_t)r->left, top=(int16_t)r->top;
    int right=(int16_t)r->right, bottom=(int16_t)r->bottom;
    if (left<damage_clip.left) left=damage_clip.left;
    if (top<damage_clip.top) top=damage_clip.top;
    if (right>damage_clip.right) right=damage_clip.right;
    if (right<=left) return 1;
    if (bottom>damage_clip.bottom) bottom=damage_clip.bottom;
    if (bottom<=top) return 1;
    if (bottom>152 || right>320) return 0;
    sprite_clip=(PanelBounds){(uint16_t)left,(uint16_t)top,(uint16_t)right,(uint16_t)bottom};
    if (!restore_clip_from_backdrop(back,landscape,&sprite_clip)) return 0;
    MapSprite *list[MAP_SPRITES];
    unsigned n=0;
    for (unsigned i=0;i<map_sprite_count;++i) {
        MapSprite *m=&map_sprites[i];
        if (m->flags&SPRITE_REMOVED) continue;
        if (m->left<right && m->top<bottom && m->right>left && m->bottom>top) list[n++]=m;
    }
    for (int i;(i=draw_order(list,n))>=0;) {
        const MapSprite *m=list[i];
        list[i]=NULL;
        if (!sprite_draw_clipped(art,size,(int)m->sprite,back,pal,m->left,m->top,
                                 left,top,right,bottom)) return 0;
    }
    if (!ui.opening && bottom>=137 && right>=126 && left<194)
        if (!hud_panel_animation(back,world.panel_frame)) return 0; /* 1C79F */
    /* 1C7A2. Keep an unobscured copy for the native popup transitions. */
    if (popup_site || summary_troop || instructions_visible)
        restore_front_intersection(below_popup,back,&sprite_clip,&sprite_clip);
    PanelBounds primary;
    int protect=0;
    if (report_panel) {
        protect=report_rectangle(&primary);
    } else if (popup_site || summary_troop) {
        primary=(PanelBounds){(uint16_t)popup.left,(uint16_t)popup.top,
                              (uint16_t)(popup.left+106),(uint16_t)(popup.top+popup.height)};
        protect=1;
    } else if (instructions_visible) {
        primary=(PanelBounds){10,10,190,64};
        protect=1;
    } else if (inset_visible) {
        primary=overview_rectangle;
        protect=1;
    }
    if (protect) {
        restore_front_intersection(back,page,&primary,&sprite_clip);
        if (front_panel) restore_front_intersection(back,page,front_panel,&sprite_clip);
    }
    return restore_rectangle_from_backdrop(page,back,&sprite_clip);
}

/* 15ED0. A site can occur twice. The detail entry is first. */
static const struct marker *lookup_map_marker(int id)
{
    if (id<1 || id>LOCATIONS) return NULL;
    unsigned offset=site_offset(location(id));
    for (const struct marker *m=markers;m->site;++m)
        if (m->site==offset) return m;
    return NULL;
}

/* 16917 find_troop_sprite. The first entry of the troop other than the
   focus ring. DOS finds none outside the detail map (46EB clear of 80h),
   where the port has no entries. */
static int find_troop_sprite(unsigned id)
{
    if (draw_order!=next_map_sprite) return -1; /* Port: 15A86..15AF9, detail map active */
    for (unsigned i=0;i<map_sprite_count;++i)
        if (map_sprites[i].troop==id && !(map_sprites[i].flags&SPRITE_FOCUS)) return (int)i;
    return -1;
}

/* 16906 get_troop_record. The flag DOS returns, task below 80h, is
   left to the callers that test it. */
static const Troop *get_troop_record(unsigned id)
{
    return &world.troops[id-1];
}

/* 1686E project_troop_marker. DOS returns at once outside the detail
   map (46EB below 80h); the port only calls it there. A troop at a site
   takes its slot offset (1672) from the site marker, eight slots over
   when the site has flag 2. A moving troop is projected from its own
   coordinates and kept within -16..327 by -16..159 (168B8). The port
   also keeps the latitude inside the 99 rows of the table. */
static int project_troop_marker(const Troop *t,const struct marker *marker,
                                uint16_t lon,int lat,int *x,int *y)
{
    if (draw_order!=next_map_sprite) return 0; /* Port: same 46EB gate as 16917 */
    if (!(t->task&64)) {
        const Site *site=site_at(t->location);
        if (!site || !marker) return 0;
        int slot=(t->slot-1)&15;
        if (site->flags&2) slot^=8;
        *x=marker->x+map_slots[slot].dx;
        if (marker->view<DETAIL_VIEW) return 0; /* 168A4 */
        *y=marker->y+map_slots[slot].dy;
        return 1;
    }
    if (abs(t->latitude)>98) return 0;
    world_to_map_screen(t->longitude,t->latitude,lon,lat,x,y);
    return *x>-16 && *y>-16 && *x<0x148 && *y<0xa0;
}

/* 16757 draw_troop_marker. Spawn the troop's sequence at its projected
   position; the map draws it when 15AC2 invalidates 46E3. */
static void draw_troop_marker(const uint8_t *art,size_t size,unsigned id,
                              const struct marker *marker,uint16_t lon,int lat)
{
    const Troop *t=get_troop_record(id);
    int x,y;
    if (!project_troop_marker(t,marker,lon,lat,&x,&y)) return;
    unsigned seq=troop_marker_animation(t);
    if (seq<1) return;
    const uint8_t *frames=marker_sequence(seq);
    if (frames) spawn_sprite_sequence(art,size,frames,x,y,id);
}

/* 15D50. Only a visible location projected inside 46E3 increments
   the change count. 162C9 uses the current view, not the marker list. */
void invalidate_map_location(unsigned site)
{
    const Site *s=site_at(site);
    unsigned view=session.display_flags;
    if (!s || s==&world.retired_troop_site || (s->flags&128) || !view) return;
    int x,y;
    if (!(view&DETAIL_VIEW) && (session.map_redraw==0x4377 || session.map_redraw==0x49a0)) {
        if (flight_map_visible(s->longitude,s->latitude)) ++session.map_changes;
        return;
    }
    int lon=view&DETAIL_VIEW ? centre_lon : ui.overview_longitude;
    int lat=view&DETAIL_VIEW ? centre_lat : ui.overview_latitude;
    if (project_and_clip_map_point(view,&map_rectangle,s->longitude,s->latitude,
                                   lon,lat,&x,&y)) ++session.map_changes;
}

/* Port: simulation callbacks use the live display and load ONMAP in
   place of the DOS 1C13B sheet selection. Clip before narrowing to
   unsigned rectangle coordinates. */
static void invalidate_marker_area(const MapSprite *m)
{
    extern uint8_t page[320*200];
    extern unsigned palette[256];
    if (m->right<=0 || m->bottom<=0 || m->left>=320 || m->top>=152) return;
    PanelBounds rect={(uint16_t)(m->left<0 ? 0 : m->left),
                      (uint16_t)(m->top<0 ? 0 : m->top),
                      (uint16_t)m->right,(uint16_t)m->bottom};
    size_t size;
    const uint8_t *art=sprite_select_sheet(37,&size,palette);
    if (art) invalidate_sprite_rectangle(page,palette,art,size,&rect);
}

/* 166B6, also used by the off-map branch of 18326. */
void remove_troop_marker(unsigned id)
{
    int index=find_troop_sprite(id);
    if (index>=0) remove_moving_sprite(index);
}

/* 1846C. An arrival needs a site marker. A moving unit projects
   directly from its own coordinates. 168E6 enters without removing. */
void spawn_troop_marker(unsigned id)
{
    if (draw_order!=next_map_sprite || !id || id>67) return;
    const Troop *t=get_troop_record(id);
    const struct marker *marker=NULL;
    if (!(t->task&64)) {
        const Site *s=site_at(t->location);
        if (!s || s==&world.retired_troop_site) return;
        marker=lookup_map_marker((int)(s-world.sites)+1);
        if (!marker) return;
    }
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return;
    unsigned before=map_sprite_count;
    draw_troop_marker(art,size,id,marker,centre_lon,centre_lat);
    free(art);
    if (map_sprite_count>before) invalidate_marker_area(&map_sprites[before]);
}

/* 18461. Only an existing sprite is replaced on an order change. */
void refresh_troop_marker(unsigned id)
{
    int index=find_troop_sprite(id);
    if (index<0) return;
    remove_moving_sprite(index);
    spawn_troop_marker(id);
}

/* 18326. Keep the sequence position of an existing moving marker.
   1C653 centres its current sprite and 1C661 damages both bounds. */
void move_troop_marker(unsigned id)
{
    if (draw_order!=next_map_sprite || !id || id>67) return;
    int x,y;
    const Troop *t=get_troop_record(id);
    if (!project_troop_marker(t,NULL,centre_lon,centre_lat,&x,&y)) {
        remove_troop_marker(id);
        return;
    }
    int index=find_troop_sprite(id);
    if (index<0) {
        spawn_troop_marker(id);
        return;
    }
    MapSprite *m=&map_sprites[index];
    int dx=x-((m->right-m->left)>>1)-m->left;
    int dy=y-((m->bottom-m->top)>>1)-m->top;
    step_moving_sprite(m,dx,dy);
}

/* 16322. Draw ICONES sprite with its bottom edge on row y, clipped to
   D834, which 15B8D copied from 46E3. */
static int draw_map_icon(uint8_t *page,unsigned *pal,const PanelBounds *clip,unsigned sprite,int x,int y)
{
    size_t len;
    uint8_t *icons=archive_load("ICONES.HSQ",&len);
    const SpriteHeader *header=sheet_sprite(icons,len,sprite);
    int ok=header && sprite_draw_clipped(icons,len,(int)sprite,page,pal,x,y-header->height,
                                         clip->left,clip->top,clip->right,clip->bottom);
    free(icons);
    return ok;
}

/* 16314 draw_player_map_marker. 1407E get_world_position (the site
   at 114E when DS:6 is 80h), then ICONES 76 thirteen pixels left of
   Paul, independent of the selected site. */
static int draw_player_map_marker(uint8_t *page,unsigned *pal,unsigned view,const PanelBounds *clip,
                                  int lon,int lat)
{
    int player_x,player_y,px,py;
    if (!get_world_position(&player_x,&player_y)) return 1;             /* 16314 */
    if (!project_and_clip_map_point(view,clip,player_x,player_y,lon,lat,&px,&py)) return 1; /* 16317 */
    return draw_map_icon(page,pal,clip,76,px-13,py);
}

/* 162F2. ICONES 54 on the selected troop (168EB: 4758 on the overview),
   at its own coordinates while it moves (flag 40h), else at its site
   (162C9 project_map_location). */
static int draw_selected_troop_target(uint8_t *page,unsigned *pal,unsigned view,const PanelBounds *clip,
                                      unsigned id,int lon,int lat)
{
    if (!id || id>67) return 1;
    const Troop *t=get_troop_record(id);
    int x=0,y=0,inside;
    if (t->task&64)
        inside=project_and_clip_map_point(view,clip,t->longitude,t->latitude,lon,lat,&x,&y);
    else {
        const Site *site=site_at(t->location);
        inside=site && project_and_clip_map_point(view,clip,site->longitude,site->latitude,lon,lat,&x,&y);
    }
    return !inside || draw_map_icon(page,pal,clip,54,x,y);
}

/* 16715 draw_visible_map_troops. Walk each visible site's troop list
   from [di+9] through the next links, then the transit records, skipping
   those with flag 10h or without task bit 40h. The port bounds the
   site walk at 67 links. */
static void draw_visible_map_troops(const uint8_t *art,size_t size,uint16_t lon,int lat)
{
    for (int j=0;markers[j].site;++j) {
        const Site *site=site_at(markers[j].site);
        unsigned id=site->first_troop;
        for (unsigned n=0;n<67 && id && id<=67;++n) {
            draw_troop_marker(art,size,id,&markers[j],lon,lat);
            id=world.troops[id-1].next;
        }
    }
    for (unsigned id=1;id<=67;++id) {
        const Troop *t=&world.troops[id-1];
        if ((t->flags&16) || !(t->task&64)) continue;
        draw_troop_marker(art,size,id,NULL,lon,lat);
    }
}

/* 15728. Only active, non-prospecting groups contribute to the
   three symbols. The count routine receives carry from 16906. */
static void count_job(unsigned task,int counts[3])
{
    if (task>=128 || (task&15)==2) return;
    unsigned job=(task>>2)&3;
    ++counts[job>2 ? 2 : job];
}

/* 16639. 16603 visits the linked list, then the same callback
   receives each incoming record with the original task byte. */
static void visit_site_and_incoming(const Site *site,void (*visit)(unsigned,int *),int *counts)
{
    unsigned id=site->first_troop;
    for (int i=0;i<67 && id && id<=67;++i) {
        const Troop *t=&world.troops[id-1];
        visit(t->task,counts);
        id=t->next;
    }
    unsigned offset=site_offset(site);
    for (const Troop *t=world.troops;t<world.troops+67;++t) {
        if (!(t->task&0x40)) continue;
        unsigned destination=t->location;
        if ((t->task&3)==3) destination=t->destination; /* 16651 */
        if (destination==offset) visit(t->task,counts);
    }
}

/* 1586E. Store four two-bit occupation bands per region. */
static int occupation(const Site *site)
{
    int counts[3]={0};
    visit_site_and_incoming(site,count_job,counts);
    int a=counts[0],b=counts[1],c=counts[2];
    if (!a) {
        if (!b) return c ? 255 : 0;
        if (!c) return 170;
        return b==c ? 0xbb : b<c ? 0xef : 0xba;
    }
    if (!b) return !c ? 85 : a==c ? 0x77 : a<c ? 0xdf : 0x75;
    if (!c) return a==b ? 0x66 : a<b ? 0x9a : 0x65;
    if (a<b) return b<c ? 0xde : 0x9b;
    return a<c ? 0x7b : 0x67;
}

static void region_row(const uint8_t *regions,int lon,int lat,uint8_t row[160])
{
    int width=2*latitude[abs(lat)][1];
    int offset=latitude[abs(lat)][0];
    const uint8_t *src=regions+0x62fc+(lat<0 ? -offset : offset);
    int count=width<160 ? width : 160;
    int first=(lon*width>>16)+width-count/2;
    memset(row,0,160);
    for (int i=0; i<count; ++i) row[80-count/2+i]=src[(first+i)%width];
}

static int site_class(const Site *p)
{
    return (p->type>=32)+(p->type>=33)+(p->type>=40)-2*(p->type>=48);
}

/* 15605 clear_overview_label. Fill the strip between the body and the
   bottom edge (158 by 8 pixels) with F5h; 4724 forgets the spice level. */
static void clear_overview_label(uint8_t *page)
{
    int x=overview_rectangle.left+6,y=overview_rectangle.top+0x62;
    for (int j=0;j<8;++j) memset(page+(y+j)*320+x,245,158);
    inset_site=0;
    session.spice_level=-1; /* 15630 */
}

/* 1563E draw_overview_legend. Text 65h with the spice scale and its two
   signs, or text 68h on the occupation overlay. The port keeps the plain
   strip for mouse leave. */
static int draw_overview_legend(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size)
{
    int x=overview_rectangle.left+6,y=overview_rectangle.top+0x62;
    session.legend_colour=0xfe; /* 15647 */
    select_small_font();
    draw_text_at(page,inset_visible==2 ? 0x68 : 0x65,x,y,0xf5fe);
    if (inset_visible==1) {
        text_label(page,x+83,y,254,245,1,"-");
        text_label(page,x+152,y,254,245,1,"+");
        if (!sprite_draw(art,size,128,page,pal,x+89,y+1) ||
            !sprite_draw(art,size,129,page,pal,x+149,y+1)) return 0;
    }
    for (int j=0;j<8;++j) memcpy(legend[j],page+(y+j)*320+x,158);
    return 1;
}

/* 15692 draw_overview_location. Palaces and villages have no workforce
   label. */
static int draw_overview_location(uint8_t *page,unsigned *pal,int id)
{
    const Site *p=location(id);
    char type[48],region[48],name[48],label[160];
    if (!text_read(0,68+site_class(p),0,type,sizeof type) ||
        !text_read(0,p->region,0,region,sizeof region) ||
        !text_read(0,p->name+12,0,name,sizeof name)) return 0;
    int x=overview_rectangle.left+6,y=overview_rectangle.top+98;
    for (int j=0;j<8;++j) memset(page+(y+j)*320+x,245,158);
    snprintf(label,sizeof label,"%s%s%c%s",type,region,p->name<3 ? ' ' : '-',name);
    text_label(page,x,y,254,245,1,label);
    if (id<3 || p->type==33) return 1;
    int counts[3]={0};
    visit_site_and_incoming(p,count_job,counts);
    x=overview_rectangle.left+113;
    if (!(counts[0] || counts[1] || counts[2])) {
        if (!text_read(0,102,0,label,sizeof label)) return 0;
        text_label(page,x,y,251,245,1,label);
        return 1;
    }
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=1;
    for (int j=0;j<3;++j) {
        if (!counts[j]) continue;
        if (!sprite_draw(art,size,130+j,page,pal,x,y)) { ok=0; break; }
        char amount[]={':',(char)('0'+counts[j]),0};
        text_label(page,x+6,y,251,245,1,amount);
        x+=18;
    }
    free(art);
    return ok;
}

/* 155DD clear_enemy_territory_for_map_id. MAP2 labels the cells of each territory. On MAP only the
   ownership bits change, keeping the terrain and location marks. */
static void clear_enemy_territory_for_map_id(const uint8_t *regions,uint8_t id)
{
    if (!id) return;
    for (size_t i=0;i<world_map_size;++i)
        if (regions[i]==id && (world_map[i]&0x30)==0x30)
            world_map[i]&=0xef;
}

/* 155C0 liberate_region_territories. The seventh region also owns a territory without a site. */
static void liberate_region_territories(const uint8_t *regions,unsigned region)
{
    for (int i=0;i<LOCATIONS && world.sites[i].region!=255;++i) {
        const Site *site=&world.sites[i];
        if (site->region==region) clear_enemy_territory_for_map_id(regions,site->map_region);
    }
    if (region==7) clear_enemy_territory_for_map_id(regions,0x42);
}

/* 15584 apply_pending_region_liberation. Capturing a fort schedules a check when the overview opens.
   Even hidden forts can prevent the region from changing hands. */
static void apply_pending_region_liberation(const uint8_t *regions)
{
    unsigned pending=world.liberation_mask;
    world.liberation_mask=0;
    for (unsigned region=1;pending && region<=12;++region,pending>>=1) {
        if (!(pending&1)) continue;
        int occupied=0;
        for (int i=0;i<LOCATIONS && world.sites[i].region!=255;++i) {
            const Site *site=&world.sites[i];
            if (site->region==region && site->type>=40 && !(site->flags&8)) {
                occupied=1;
                break;
            }
        }
        if (!occupied) liberate_region_territories(regions,region);
    }
}

/* 157E5 build_region_colours. Every region starts at 70h. The spice
   overview gives each visible site's region 50h plus its spice over 16 once
   prospected (flag 40h), else 75h, or 78h with map flag 2. The occupation
   overlay (4722) stores the band pattern of 1586E instead. */
static void build_region_colours(uint8_t colours[256],int overlay_mode)
{
    memset(colours,0x70,256);
    for (int id=1;id<=LOCATIONS;++id) {
        const Site *p=location(id);
        if (p->region==0xff) break;
        if (p->flags&128) continue;
        colours[p->map_region]=overlay_mode==2 ? (uint8_t)occupation(p) :
            p->flags&64 ? (uint8_t)(0x50+(p->spice>>4)) : (map_options&2) ? 0x78 : 0x75;
    }
}

/* DNVGA 2396 and 23D7. Save the four edge colours on either
   side of a narrow latitude ring, leaving the middle for 24AD/24E9. */
static int clip_region_row(uint8_t *dst,int latitude0)
{
    static const uint8_t trim[]={2,4,6,8,11,14,16,19,22,25,28,32,36,41,47,54,65,75};
    static const uint8_t edge[]={28,25,24,23};
    if (abs(latitude0)<70) return 0;
    int skip=trim[abs(latitude0)-70];
    for (int x=0;x<skip;++x) {
        int j=x+4-skip;
        dst[x]=dst[159-x]=j<0 ? 0 : edge[j];
    }
    return skip;
}

/* DNVGA vector 395D (017E -> 2441) compares each region with the next
   column and next row. The last visible column only compares below. The
   occupation pass (BH=FFh) rotates its table after each row (2497). */
static const uint8_t region_scratch_tail[160]={0}; /* DS:91E8 */
static void draw_region_rows(uint8_t *page,const uint8_t *regions,int lon,int lat,
                             uint8_t colours[256],int overlay_mode)
{
    uint8_t row[160], below[160];
    int cx=overview_rectangle.left+85, cy=overview_rectangle.top+51;
    region_row(regions,lon,lat-44,row);
    for (int y=0;y<89;++y) {
        /* 1B714 builds 89 rows at DS:4C60; the last compares with the
           bytes after them (DS:91E8), zero until a taller view fills them. */
        if (y<88) region_row(regions,lon,lat-43+y,below);
        else memcpy(below,region_scratch_tail,sizeof below);
        uint8_t *dst=page+(cy-44+y)*320+cx-80;
        int skip=clip_region_row(dst,lat-44+y);
        for (int x=skip;x<160-skip;++x) {
            uint8_t c=0x70;
            if ((x==159-skip || row[x]==row[x+1]) && row[x]==below[x]) {
                c=colours[row[x]];
                if (overlay_mode==2 && c!=0x70) c=(uint8_t)(0x71+(c&3));
            }
            dst[x]=c;
        }
        if (overlay_mode==2)
            for (int i=255;i>=0;--i)
                if (colours[i]!=0x70) colours[i]=(uint8_t)((colours[i]<<2)|(colours[i]>>6));
        memcpy(row,below,sizeof row);
    }
}

/* 158E4 render_overview_regions: the colour table of 157E5 on the
   stack (158EA) and the legend 4722 in BH for DNVGA 395D (158F1). */
static void render_overview_regions(uint8_t *page,const uint8_t *regions,int lon,int lat,int overlay_mode)
{
    uint8_t colours[256];
    build_region_colours(colours,overlay_mode);                 /* 158EA */
    draw_region_rows(page,regions,lon,lat,colours,overlay_mode); /* 158F1 */
}

/* DS:4720, the rectangle the inset grows from. 15400 sets the toggle
   button 1E6E and 18129 the face rect 18F3 of report 18E9. */
static const PanelBounds overview_toggle_rect={150,137,170,160}; /* 1E6E */
static PanelBounds report_face_rect; /* 18F3 */
/* 1C0E8 run_vga_transition with AL=6, DNVGA 38D8: fifteen XOR outlines
   from the source corner plus 8 toward the destination, three ticks each
   (2572), on the front buffer before 1555B presents the inset. */
static struct {
    int x,y,dl,dt,dw,dh;
    unsigned remaining;
} inset_zoom;
static uint8_t inset_front[320*152];
static void run_inset_transition(const PanelBounds *from,const PanelBounds *to)
{
    inset_zoom.x=from->left+8;
    inset_zoom.y=from->top+8;
    inset_zoom.dl=(to->left-inset_zoom.x)/16;
    inset_zoom.dt=(to->top-inset_zoom.y)/16;
    inset_zoom.dw=(to->right-to->left)>>4;
    inset_zoom.dh=(to->bottom-to->top)>>4;
    inset_zoom.remaining=POPUP_DURATION;
}

/* The body of 1542F redraw_region_overview at the corner in 4710, which
   it does not move. The body rect is 46E3 (corner plus 5,7, 160 by 89);
   4710 adds the frame. */
static int draw_overview_body(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                              int lon,int lat,int overlay_mode)
{
    inset_site=0; /* 1542F */
    session.phrase_shown=0; /* 15435 */
    size_t bytes,icons_size;
    uint8_t *regions=archive_load("MAP2.HSQ",&bytes);
    uint8_t *icons=archive_load("ICONES.HSQ",&icons_size);
    int ok=0;
    /* 1C0E8 draws on the front buffer, which still shows the page
       without the inset. */
    if (session.overview_zoom_from) memcpy(inset_front,page,sizeof inset_front);
    overview_rectangle.right=(uint16_t)(overview_rectangle.left+170);
    overview_rectangle.bottom=(uint16_t)(overview_rectangle.top+108);
    if (!regions || bytes!=0xc5f9 || bytes!=world_map_size || !icons ||
        !sprite_draw(art,size,141,page,pal,overview_rectangle.left,overview_rectangle.top)) goto done;
    /* 1543E..15456, 15477. The body excludes the title and legend. */
    map_rectangle=(PanelBounds){(uint16_t)(overview_rectangle.left+5),
                                (uint16_t)(overview_rectangle.top+7),
                                (uint16_t)(overview_rectangle.left+165),
                                (uint16_t)(overview_rectangle.top+96)};
    set_map_clips();
    apply_pending_region_liberation(regions);
    /* 1B6DE stores the clamped latitude, here 1982 after the swap. */
    if (lat>42) lat=42;
    if (lat< -42) lat=-42;
    ui.overview_latitude=(int16_t)lat;
    render_overview_regions(page,regions,lon,lat,overlay_mode);
    if (!draw_visible_map_locations(page,pal,icons,icons_size,OVERVIEW_VIEW,(uint16_t)lon,lat))
        goto done;
    clear_overview_label(page);
    if (!draw_overview_legend(page,pal,art,size)) goto done;
    /* 154AD. Outline the detail viewport, 80 by 40 around the detail
       centre projected on the overview, clamped to the body of the inset
       and skipped when it collapses to a line; 2772 holds the dash mask 5555h. */
    int cx=overview_rectangle.left+85, cy=overview_rectangle.top+51;
    int x0=cx+((int16_t)(centre_lon-lon)*2*latitude[abs(centre_lat)][1]>>16);
    int y0=centre_lat+cy-lat;
    int left=x0-40, right=x0+39, top=y0-20, bottom=y0+19;
#define CLAMP(v,lo,hi) ((v)<(lo) ? (lo) : (v)>(hi) ? (hi) : (v))
    left=CLAMP(left,cx-80,cx+79);
    right=CLAMP(right,cx-80,cx+79);
    top=CLAMP(top,cy-44,cy+44);
    bottom=CLAMP(bottom,cy-44,cy+44);
#undef CLAMP
    if (top!=bottom && left!=right) {
        draw_masked_line(page,&map_rectangle,left,top,right,top,251,0x5555);
        draw_masked_line(page,&map_rectangle,left,bottom,right,bottom,251,0x5555);
        draw_masked_line(page,&map_rectangle,left,top,left,bottom,251,0x5555);
        draw_masked_line(page,&map_rectangle,right,top,right,bottom,251,0x5555);
    }
    /* 15526. 4710 takes DBE0 when that slot is free or already holds it,
       else DBE2. In the dispatch inset DBE0 holds the report 18E9 that
       that 180DF keeps on the front page. */
    int second=report_panel || dispatch_inset;
    if (second) front_panel=&overview_rectangle;
    else if (front_panel==&overview_rectangle) front_panel=NULL;
    /* 1553E. 4720 is used once: 1554A zooms from it to 4710. */
    uint16_t from=session.overview_zoom_from;
    session.overview_zoom_from=0;
    if (from) run_inset_transition(from==0x18f3 ? &report_face_rect : &overview_toggle_rect,
                                   &overview_rectangle);
    /* 1554E. 46E3 is the inset body here (D834 by 15477). */
    if (second) {
        if (!draw_selected_troop_target(page,pal,OVERVIEW_VIEW,&sprite_clip,report_chief,lon,lat)) goto done;
        draw_troop_route(page,&map_rectangle,OVERVIEW_VIEW,report_chief,lon,lat);
    } else if (!draw_player_map_marker(page,pal,OVERVIEW_VIEW,&sprite_clip,lon,lat)) goto done;
    /* 1555B presents 4710; 15575. */
    set_cursor_rectangle(&overview_rectangle);
    ok=1;
done:
    copy_rectangle_words(&map_rectangle,&strategy_bounds); /* 15569..1556F */
    set_map_clips(); /* 15572 */
    free(icons);
    free(regions);
    return ok;
}

/* 15406 draw_region_overview takes the saved corner 11C1h/11C3h, then
   falls through 1541F (the overview centre is the detail centre, here
   lon and lat) into the body of 1542F. The dispatch inset enters at 1542F
   through redraw_region_overview and keeps its corner. */
static int draw_region_overview(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                                int lon,int lat,int overlay_mode)
{
    if (!dispatch_inset) {
        overview_rectangle.left=world.overview_x;
        overview_rectangle.top=world.overview_y;
    }
    if (overview_rectangle.left>150 || overview_rectangle.top>44) {
        overview_rectangle.left=75;
        overview_rectangle.top=15;
    }
    return draw_overview_body(page,pal,art,size,lon,lat,overlay_mode);
}

/* 1617A and 17E3D. Both axes allow two pixels of padding, then
   overlap icons when necessary, keeping at least a two-pixel step.
   16199 and 161A5 divide unsigned 16-bit words, so a room smaller than
   one icon wraps as in DOS. */
static int stack_step(int room,int span,int *count)
{
    uint16_t di=(uint16_t)room, bp=(uint16_t)(span+2), cx=(uint16_t)*count;
    if (di/cx>=bp) return bp;   /* 1619B */
    di=(uint16_t)(di-bp);       /* 1619F */
    bp=(uint16_t)(di/cx);
    if (bp>=2) return bp;       /* 161A9 */
    *count=di>>1;               /* 161B1 */
    return 2;
}

/* 4C60 holds the column range of each stack the last 17E3D drew, and
   4C7C the copy 17D0C takes after the assigned gear. */
static uint16_t equipment_columns[7][2], carried_columns[7][2];

/* 17E3D draw_equipment_stacks. Every caller writes 4C60. With no item
   at all, text 69h goes five rows lower and twelve pixels right in the
   caller's DBE4 colours (1D04E, 1D19B), and BX keeps the lower row for
   the caller. Port: the font is selected again, as every caller has the
   large font current. */
static int draw_equipment_stacks(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                                 const uint8_t counts[7],int x,int *y,int bottom,uint16_t colours)
{
    memset(equipment_columns,0,sizeof equipment_columns);
    int i=0;
    while (i<7 && !counts[i]) ++i;
    if (i==7) {
        *y+=5;                                               /* 17E58 */
        select_large_font();
        draw_text_at(page,0x69,x+0x0c,*y,colours);           /* 17E5E */
        return 1;
    }
    const uint8_t *ids=gear_sprites;
    for (i=0;i<7;++i) {
        int count=counts[i];
        if (!count) continue;
        unsigned index=ids[i];
        const SpriteHeader *sprite=sheet_sprite(art,size,index);
        if (!sprite) return 0;
        equipment_columns[i][0]=(uint16_t)x;
        /* 161D3 draw_vertical_sprite_stack. */
        int step=stack_step(bottom-*y,sprite->height,&count);
        for (int j=0;j<count;++j)
            if (!sprite_draw(art,size,index,page,pal,x,*y+j*step)) return 0;
        x+=(sprite->width_flags&0xfff)+1;
        equipment_columns[i][1]=(uint16_t)x;
    }
    return 1;
}

/* 179EE saves the marker and the panel rectangle for both effects.
   report_top is the top of rect 18E9, which starts at 5 and keeps its
   last value when the chief has no marker. */
static int report_x,report_y,report_top=5;

/* Rect 18E9, the report panel that DBE0 points at. */
static int report_rectangle(PanelBounds *r)
{
    if (report_top<0 || report_top+67>152) return 0;
    *r=(PanelBounds){5,(uint16_t)report_top,232,(uint16_t)(report_top+67)};
    return 1;
}

/* 15C7C with DBE0 at rect 18E9. Outside the equipment screen 17E97
   ignores the click. */
int map_in_report(int x,int y)
{
    PanelBounds r;
    return report_panel && report_rectangle(&r) && point_inside_panel_rectangle(&r,x,y);
}

/* 1C13B mov ax,25h, falling into 1C13E select_sprite_sheet: ONMAP becomes
   the resident sheet (2784, DBB0) and 1C1AA applies its palette when DBB4
   names another sheet. 179EE and 1878C already end at 1C13B, so on the
   map the palette is already ONMAP's. The port loads ONMAP for each
   draw and sprite_draw applies its ranges, so there is no resident sheet
   to select. */
void select_onmap_sheet(void)
{
}

/* The rect 2244 of 179EE, at the top of the phrase area of rect 18E9. */
static int report_phrase_top(void)
{
    return report_top+3;
}

/* 18FD1 fill_phrase_background, reached by 18F84 when 46EB is set and
   by 180E3. Rect 1BE2 (ui.caption.bounds, from the last 18F28, or
   zeroed by 18888) is filled from two rows above its top in colour 18F2
   (FBh) through DNVGA 38DD on DBDA, and 1BEA/1BEE take 80h and 7BEDh.
   18FDF lowers 1BE4 by two and 18FEE restores it. */
static void fill_phrase_background(uint8_t *page)
{
    PanelBounds *r=&ui.caption.bounds;
    ui.caption.flags=0x80;                         /* 18FD5 */
    ui.caption.handler=NEAR_TROOP_REPORT;          /* 18FDA */
    vga_fill_rect(page,r->left,(uint16_t)(r->top-2),r->right,r->bottom,251); /* 18FDF..18FEA */
}

/* 18F28 for rect 2244 on the map, as 113B6 and 188CC reach it: 1BE2
   takes the phrase rect (x 78, width 153, 63 rows from 179EE) and
   18F84 goes to 18FD1 while 46EB is set. */
static void fill_report_phrase(uint8_t *page,int y,int height)
{
    ui.caption.bounds=(PanelBounds){78,(uint16_t)y,231,(uint16_t)(y+height)}; /* 18F31..18F7E */
    fill_phrase_background(page);                  /* 18F84 */
}

/* DS:2244, the phrase rectangle of rect 18E9: 179EE puts it three rows
   below the panel's top, 153 wide and 63 high. */
static TextBox phrase_rect={78,8,153,63};
/* Port: 180DF draws its prompt into the inset whether or not a report
   panel is open. */
static int marching;

/* 18CDC..18CF5 and 18DDB for 18B11 while 46EB is set: the phrase goes to
   rect 2244 with margins 0, 5, 0 and 1, and 18F28's 18F84 fills it
   through 18FD1 first. Port: 18CE3 opens the report of 46F1 (179EE)
   when 46EF is clear; the port's callers have opened it
   (map_open_troop_report), and without a panel nothing is drawn. */
int map_phrase(uint8_t *page,unsigned *pal,const char *s)
{
    (void)pal;
    if (!report_panel && !marching) return 1;
    fill_report_phrase(page,phrase_rect.y,phrase_rect.height); /* 18F84 18FD1 */
    text_chief(page,phrase_rect.x,phrase_rect.y,phrase_rect.height,s);
    return 1;
}

/* 180DF show_march_prompt, reached from 18064 and 18082 with phrase 54h
   or 55h, and from 188C7 for a story scene. The report panel and the
   face stay on the front page (1C08E). 18FD1 fills the last phrase
   rectangle, and 180E7 moves rect 2244 38 rows lower when it is at or
   below row 50, with height 19h, for 18106 188AF; 1811E puts it back.
   The voice (19EFD) plays only while 4774 is clear, for the phrase
   18110..18117 forms. 18129 marks the inset as the dispatch inset
   (4720=18F3, the face rect inside 18E9), clears 4722 and calls 1541F;
   18139 clears 1BEA. Port: VOICED is clear for the story scene's
   entry from 188C7, whose 113B6 has started the voice. */
static int march_prompt(uint8_t *page,unsigned *pal,uint16_t phrase,int voiced)
{
    /* 180E0 1C08E: Port: PAGE is the front buffer. */
    fill_phrase_background(page);                  /* 180E3 */
    int top=report_top;
    TextBox saved=phrase_rect;                     /* 180E7..180F1 */
    if (phrase_rect.y>=0x32) phrase_rect.y+=0x26;  /* 180F2..180FA */
    phrase_rect.height=0x19;                       /* 180FD */
    select_dialogue_font();                        /* 18102 */
    marching=1;
    int shown=present_phrase(phrase);              /* 18106 188AF */
    marching=0;
    if (!session.scripted_scene && voiced) {       /* 18109 */
        session.phrase=(uint16_t)(session.phrase+0x10a); /* 18110..18117 */
        portrait_march_voice(session.phrase);      /* 1811B */
    }
    phrase_rect=saved;                             /* 1811E..18122 */
    if (!shown) return 0;
    report_face_rect=(PanelBounds){9,(uint16_t)(top+3),70,(uint16_t)(top+64)};
    session.overview_zoom_from=0x18f3;             /* 18129 */
    session.overview_flag=0;                       /* 1812F */
    dispatch_inset=1;
    int ok=center_overview_on_detail_map(page,pal); /* 18134 */
    ui.caption.flags=0;                            /* 18137 */
    return ok;
}

/* 18064 and 18082 enter 180DF with phrase 54h, or 55h for the
   prospectors. Neither reads a selected site: the destination is
   picked on the inset afterwards (181EC). */
int show_march_prompt(uint8_t *page,unsigned *pal,unsigned id)
{
    if (!id || id>67) return 0;
    /* The chief that 17A9C stored, for a dispatch the port opens here. */
    report_chief=id;
    return march_prompt(page,pal,(uint16_t)(id==3 ? 85 : 84),1);
}

static int overview_hover(uint8_t *page,unsigned *pal,int x,int y);

/* 1541F center_overview_on_detail_map. Copy the detail centre and fall
   through into 1542F. */
int center_overview_on_detail_map(uint8_t *page,unsigned *pal)
{
    ui.overview_longitude=centre_lon;
    ui.overview_latitude=(int16_t)centre_lat;
    return redraw_region_overview(page,pal);
}

static int draw_map_site_details(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,int id);

/* 1542F redraw_region_overview on the strategy map, after 18858 moved
   the centre. The body is drawn into the back buffer and only rect 4710
   is presented, so the troops, the selection ring, the popups and a
   report around the inset stay as they are. The corner stays where 179EE
   or 15406 put it. The port keeps the popups above the new inset. */
static int redraw_strategy_overview(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size)
{
    static uint8_t back[320*200];
    memcpy(back,page,sizeof back);
    memcpy(back,below_popup,sizeof below_popup);
    if (!draw_overview_body(back,pal,art,size,ui.overview_longitude,ui.overview_latitude,inset_visible)) return 0;
    uint8_t panel[100][106];
    if (summary_troop)
        for (int j=0;j<100;++j) memcpy(panel[j],page+320*(popup.top+j)+popup.left,106);
    if (!present_screen_rectangle(page,back,&overview_rectangle)) return 0; /* 1555B */
    restore_front_intersection(below_popup,page,&overview_rectangle,&view_bounds);
    if (summary_troop)
        for (int j=0;j<100;++j) memcpy(page+320*(popup.top+j)+popup.left,panel[j],106);
    if (instructions_visible) map_instruction_panel(page);
    return !popup_site || draw_map_site_details(page,pal,art,size,popup_site);
}

/* 153F1..1541F or 15970. Only opening a new inset copies the saved
   corner and the detail centre. Switching legends keeps both centres. */
int open_region_overview(uint8_t *page,unsigned *pal,int overlay)
{
    if (!page || !pal || (overlay!=1 && overlay!=2)) return 0;
    if (!inset_visible) {
        session.overview_zoom_from=0x1e6e; /* 15400 */
        overview_rectangle.left=world.overview_x;
        overview_rectangle.top=world.overview_y;
        if (overview_rectangle.left>150 || overview_rectangle.top>44) {
            overview_rectangle.left=75;
            overview_rectangle.top=15;
        }
        ui.overview_longitude=centre_lon;
        ui.overview_latitude=(int16_t)centre_lat;
    }
    dispatch_inset=0;
    overview_open=1;
    session.overview_flag=overlay==2 ? 0xff : 0;
    inset_visible=overlay;
    session.display_flags|=0x40; /* 1542F */
    return redraw_region_overview(page,pal);
}

/* 1542F redraw_region_overview. 4722 picks the overlay of the dispatch
   inset. The native detail map has been redrawn, so the inset state that
   map_draw cleared is set again. */
int redraw_region_overview(uint8_t *page,unsigned *pal)
{
    if (!page || !pal) return 0;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    if (inset_visible && !dispatch_inset) {
        int ok=redraw_strategy_overview(page,pal,art,size);
        free(art);
        return ok;
    }
    int overlay=session.overview_flag ? 2 : 1;
    dispatch_inset=1;
    session.display_flags|=0x40; /* 1542F */
    inset_visible=overlay;
    inset_site=0;
    session.spice_level=-1;
    int ok=draw_region_overview(page,pal,art,size,ui.overview_longitude,ui.overview_latitude,overlay);
    free(art);
    /* 1555B. The inset is drawn on the presented page; 1C517 repaints
       the controls that rect 4710 reaches. */
    ok=ok && present_screen_rectangle(page,page,&overview_rectangle);
    if (ok) memcpy(below_popup,page,sizeof below_popup);
    else inset_visible=dispatch_inset=0;
    return ok;
}

/* 182A0 test_dispatch_overview: the active menu (1D41B) is the
   dispatch inset 212E or 2136 and 46EB has bit 6 (DOS: the zero flag). */
int test_dispatch_overview(void)
{
    uint16_t table=get_active_menu_table();                /* 182A0 */
    if (table!=MENU_INSET && table!=MENU_PROSPECTOR_INSET) /* 182A3, 182A9 */
        return 0;
    return (session.display_flags&0x40)!=0;                /* 182AF */
}

/* 1881F, 18824, 18829 and 1882E load the left, right, up or down step
   from 145E and share 18831, here for a held button. With the inset
   open (46EB bit 6) the step moves the overview centre and 18858 jumps
   to 1542F. Otherwise 15BEB dismisses the instructions and 18846 moves
   the detail centre; 18850 redraws. Returns 1 for the overview. */
int scroll_strategy_map(uint8_t *page,int direction)
{
    const int16_t *step=&map_scroll_steps[direction].longitude;
    if (inset_visible) {
        ui.overview_longitude=(uint16_t)(ui.overview_longitude+step[0]);
        ui.overview_latitude=(int16_t)(ui.overview_latitude+step[1]);
        return 1;
    }
    map_hide_popup(page);
    ui.globe_longitude=(uint16_t)(ui.globe_longitude+step[0]);
    ui.globe_latitude=(int16_t)(ui.globe_latitude+step[1]);
    return 0;
}

/* 15B5D center_map_on_player. 1407E get_world_position gives the site
   in mode 128 and the free position otherwise; 15B60 stores it in 197C
   and 197E. */
void center_map_on_player(void)
{
    int x,y;
    if (!get_world_position(&x,&y)) return; /* Port: no record at 114E */
    ui.globe_longitude=(uint16_t)x;
    ui.globe_latitude=(int16_t)y;
}

/* 15944 dispatch_overview_click. The caller has already checked that
   the point is inside the inset. Below the title strip, the legend toggles
   4722 (the caller then redraws, as 15975 jumps to 1542F) and the body
   returns to the caller. In the title strip, the close box closes the
   overview on the strategy map, or runs close_menu while a destination
   is chosen. The rest of the strip starts a drag on the strategy map
   only. */
static int dispatch_overview_click(int x,int y)
{
    if (y-overview_rectangle.top-7>=0) {
        if (y-overview_rectangle.top-7-0x59<0) return OVERVIEW_NONE;
        session.overview_flag^=0xff;
        return MAP_DISPATCH_LEGEND;
    }
    if (x-overview_rectangle.left-10<0)
        return dispatch_inset ? MAP_DISPATCH_CANCEL : OVERVIEW_CLOSE;
    if (dispatch_inset) return OVERVIEW_HANDLED;
    world.overview_x=(uint16_t)overview_rectangle.left;
    world.overview_y=(uint16_t)overview_rectangle.top;
    session.overview_drag=1; /* 1597D */
    overview_drag.x=x;
    overview_drag.y=y;
    return OVERVIEW_HANDLED;
}

/* 181EC, an input handler with no IDA name (entry [1] of set 1AAC).
   While a destination is chosen only the inset reacts. A click outside it
   runs close_menu, and so the cancel handler 824D. 15944 handles the
   strip and the legend. The body takes the nearest site of any type
   within distance 9. */
int map_dispatch_click(int x,int y)
{
    if (!dispatch_inset) return 0;
    if (!(inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y))) return MAP_DISPATCH_CANCEL;
    int r=dispatch_overview_click(x,y);
    if (r==MAP_DISPATCH_CANCEL || r==MAP_DISPATCH_LEGEND) return r;
    if (r!=OVERVIEW_NONE) return 0;
    return map_pick(x,y);
}

/* 1AAC. The destination prompt keeps only the inset strip hover 15C03. */
int map_dispatch_hover(uint8_t *page,unsigned *pal,int x,int y)
{
    if (!page || !pal || !dispatch_inset) return 0;
    return overview_hover(page,pal,x,y);
}

static unsigned report_family, map_palette[256];
static uint8_t report_face[64000];

/* DNVGA 37B1. Each corner has ten horizontal and nine vertical pixels. */
static void report_corners(uint8_t *page,int x,int y,int w,int h)
{
    for (int i=0;i<10;++i) {
        int left=x+i, right=x+w-1-i;
        page[y*320+left]^=15;
        page[y*320+right]^=15;
        page[(y+h-1)*320+left]^=15;
        page[(y+h-1)*320+right]^=15;
        if (i) {
            int top=(y+i)*320+x, bottom=(y+h-1-i)*320+x;
            page[top]^=15;
            page[top+w-1]^=15;
            page[bottom]^=15;
            page[bottom+w-1]^=15;
        }
    }
}

static int clip_edge(int v,int end);

/* 17B0F and 17B2B. DNVGA 3602 and 3841 repeat each eight-step
   XOR pass to erase it, then switch between outlines and corners. */
const uint8_t *map_report_frame(unsigned elapsed,int closing)
{
    static uint8_t frame[320*152];
    if (elapsed>=REPORT_DURATION) return NULL;
    int tick=elapsed/REPORT_STEP_MS;
    int cx=5+(232-5-20)/2, cy=report_top+(67-20)/2;
    int dx=(cx-report_x)/8, dy=(cy-report_y)/8;
    int dw=(cx-5)/8, dh=(cy-report_top)/8;
    memcpy(frame,below_popup,sizeof frame);
    for (int i=tick&16;i<=tick;++i) {
        int step=i%8;
        if ((i>=16)!=closing) {
            if (closing) step=7-step;
            report_corners(frame,cx-step*dw,cy-step*dh,20+2*step*dw,20+2*step*dh);
        } else {
            int x=closing ? cx-(step+1)*dx : report_x+step*dx;
            int y=closing ? cy-(step+1)*dy : report_y+step*dy;
            int l=clip_edge(x,316), r=clip_edge(x+20,316);
            int t=clip_edge(y,148), b=clip_edge(y+20,148)-1;
            if (b-t<2) continue;
            for (int col=l;col<=r;++col) {
                frame[t*320+col]^=15;
                frame[b*320+col]^=15;
            }
            for (int row=t+1;row<b;++row) {
                frame[row*320+l]^=15;
                frame[row*320+r]^=15;
            }
        }
    }
    return frame;
}

/* 17AC1 select_chief_portrait_crop. Table 22B9 holds one crop per
   family; the Harkonnen sheet (12) uses the fourth entry. The 59-pixel
   face goes one pixel inside rect 18F3. */
static int select_chief_portrait_crop(uint8_t *page,unsigned *pal,unsigned id)
{
    report_family=ui.portrait_id==12 ? 3 : id%3;
    int x0=troop_crop[report_family].x, y0=troop_crop[report_family].y;
    if (x0+59>320 || y0+59>152) return 0;
    portrait_crop(page+(report_top+4)*320+10,x0,y0,pal,pal);
    return 1;
}

/* 179EE open_chief_report_panel. Put the report on the opposite half
   of the map from the marker. Only a chief with a marker moves rect 18E9
   and the inset corner 4710; otherwise both keep their last place. Then
   fall into 17A6A, here portrait_report, whose branches (the Harkonnen
   sheet, or 17A96 load_chief_inset_face) both end in 17AC1. */
static int open_chief_report_panel(uint8_t *page,unsigned *pal,unsigned id,unsigned voice,unsigned section)
{
    report_x=report_y=0;
    int marker=find_troop_sprite(id);
    if (marker>=0) {
        report_x=map_sprites[marker].left;
        report_y=map_sprites[marker].top;
        report_top=report_y<0x4c ? 0x50 : 5;
        phrase_rect.y=(uint16_t)(report_top+3);
        overview_rectangle.left=0x5c;
        overview_rectangle.top=report_y<0x4c ? 0x0e : 0x1e;
    }
    /* 17A41: the margins of rect 2244, which 18CF5 leaves to 18F28. */
    session.margin_left=0;
    session.margin_right=5;
    session.margin_top=0;
    session.margin_bottom=1;
    int y=report_top;
    if (report_x<0) report_x=0;
    if (report_x>300) report_x=300;
    if (report_y<0) report_y=0;
    open_panel_effect(page,2,&(PanelRect){5,(int16_t)(y),232,(int16_t)(y+67),245,251}); /* 17A24 */
    fill_panel(page,&(PanelRect){9,(int16_t)(y+3),70,(int16_t)(y+64),245,228});            /* 17A67 */
    memset(report_face,0,sizeof report_face);
    /* 17A9C mov 4758,si. */
    report_chief=id;
    if (!portrait_report(id,report_face,pal)) return 0;
    /* 17A45 mov DBE0,18E9. */
    report_panel=1;
    if (!select_chief_portrait_crop(page,pal,id)) return 0;
    /* 17C37 start_dialogue_voice, after 17C2D has chosen the line. 1A780
       draws its first cue at once. */
    if (voice) portrait_report_voice(voice,section);
    map_chief_step(page,pal);
    return 1;
}

/* 17B58 end_troop_contact. 1BEA, 46F4 and the range byte [4C] are
   cleared and the contact troop 46EF is taken; without one 17B70 returns.
   17B72 tests [4C], just cleared, so 11EBE always runs: during stages
   60h..63h a troop with status bit 8 advances the story to 64h. The
   chief's news is acknowledged and the interval before morale starts to
   fall is reset (11AC5). Then 17B8C stops the voice, 17B94 clears DBE0
   and 47BA, 17B9A invalidates rect 18E9, which brings back the map and
   the troops under the report, and 17B9F closes it with effect 4. The
   open inset is part of the saved map here. A NULL page draws nothing,
   for a caller that redraws everything. */
int end_troop_contact(uint8_t *page)
{
    ui.caption.flags=0;                     /* 17B58 */
    session.report_ready=0;                 /* 17B5E */
    world.out_of_range=0;                   /* 17B65 */
    unsigned t=session.contact_troop;       /* 17B6A */
    session.contact_troop=0;
    if (!t) return 1;                       /* 17B70 */
    Troop *unit=troop_at(t);
    if ((unit->status&8) && (uint8_t)(world.stage-0x60)<4)
        story_step(0x64);                   /* 17B79 11EBE */
    unit->flags&=0xf0;                      /* 17B7C */
    unit->progress&=3;
    unit->status&=0xe5;                     /* 17B81 */
    unit->last_day=(uint8_t)(world.ticks>>4); /* 17B86 11AC5 */
    portrait_stop_voice();                  /* 17B8C 1A7A5 */
    report_panel=0;                         /* 17B94 DBE0 */
    session.next_line=0;                    /* 17B97 47BA */
    report_close_remaining=0;
    PanelBounds r;
    if (!page || !report_rectangle(&r)) return 1;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=invalidate_sprite_rectangle(page,map_palette,art,size,&r); /* 17B9A 1C6AD */
    free(art);
    if (ok && inset_visible)
        for (int j=overview_rectangle.top;j<overview_rectangle.top+108;++j)
            memcpy(page+j*320+overview_rectangle.left,below_popup+j*320+overview_rectangle.left,170);
    if (ok)
        for (int y=r.top;y<r.bottom;++y)
            memcpy(below_popup+320*y+r.left,page+320*y+r.left,r.right-r.left);
    if (ok) close_panel_effect(page,4);     /* 17B9D */
    return ok;
}

/* Port: a reset without a contact troop drops the report panel that
   15AF0 would clear on leaving the map. */
void map_drop_report_panel(void)
{
    session.report_ready=0;
    if (!report_panel) return;
    portrait_stop_voice();
    report_panel=0;
    session.next_line=0;
    report_close_remaining=0;
}

/* 17BA3 open_troop_report. 17BA6 leaves the current chief in place
   while paging; otherwise 46F1 takes the troop and 179EE opens the
   panel, then 19F40. A reopened report needs its panel again after map
   invalidation. Port: a kept panel takes the new voice here. */
int map_open_troop_report(uint8_t *page,unsigned *pal,unsigned id,unsigned voice,unsigned section)
{
    if (!id || id>67 || !page || !pal) return 0;
    unsigned offset=troop_offset(&world.troops[id-1]);
    if (report_panel && report_chief==id && session.contact_troop==offset) { /* 17BA6 */
        if (voice) portrait_report_voice(voice,section);
        map_chief_step(page,pal);
        return 2;
    }
    session.moving_troop=(uint16_t)offset;                     /* 17BAD */
    memcpy(page,below_popup,sizeof below_popup);
    memcpy(pal,map_palette,sizeof map_palette);
    if (!open_chief_report_panel(page,pal,id,voice,section)) return 0; /* 17BB1 */
    /* 17BB4: off the map (46EB clear) 19F40 sets the balloon margins
       again for the report's phrase. */
    prepare_dialogue_display();
    return 1;
}

/* 188E1 with 479E at 2244: 18FD1 fills the text rectangle of a kept
   panel and the text goes at 2244. */
void map_report_phrase(uint8_t *page,int kept,const char *report)
{
    if (kept)
        for (int y=report_top+1;y<report_top+66;++y)
            memset(page+y*320+71,251,160);
    text_report(page,78,report_top+3,report);
}

/* The line that 17C02 present_troop_report chose, with captions. */
int map_chief_report(uint8_t *page,unsigned *pal,unsigned id,const char *report,unsigned voice,unsigned section)
{
    if (!report) return 0;
    int opened=map_open_troop_report(page,pal,id,voice,section);
    if (!opened) return 0;
    map_report_phrase(page,opened==2,report);
    return 1;
}

int map_report_top(void)
{
    return report_top;
}

/* 1A7C2 update_dialogue_voice, the timed callback that 1A75C adds and
   1D83E dispatches on every pass of the event loop, whatever the screen.
   On the map 19DF1 sends each new cue to the inset (19E75). 17B58 removes
   it (17B8C) along with DBE0, so a closed panel stops the mouth. The
   callback draws into the inset; this copies a changed inset to the
   panel. */
int map_chief_step(uint8_t *page,unsigned *pal)
{
    if (!report_panel || !portrait_voice_drawn()) return 0;
    int x=troop_crop[report_family].x,y=troop_crop[report_family].y;
    uint8_t *dst=page+(report_top+4)*320+10;
    for (int j=0;j<59;++j) memset(dst+j*320,228,59);
    portrait_crop(dst,x,y,pal,pal);
    return 1;
}

/* 188C7 for opcode 0E of a story scene (113A0 has set 46EB bit 6),
   which jumps to 180DF with the phrase of 113B6. The report panel and
   the face stay. 4774 is set, so 180DF plays no voice; 113B6 has
   started it. Port: the inset is not part of the saved map. */
int map_scene_march_prompt(uint8_t *page,unsigned *pal,uint16_t phrase)
{
    static uint8_t map[sizeof below_popup];
    if (!report_panel) return 0;
    memcpy(map,below_popup,sizeof map);
    int ok=march_prompt(page,pal,phrase,0);
    memcpy(below_popup,map,sizeof map);
    return ok;
}

/* 158FA close_region_overview. With 46EB bit 6 it clears the bit and
   the slot that holds 4710 (DBE0 when it does, else DBE2; DBE0 is the
   report here), 1C6AD brings back the map under 4710 while keeping the
   report panel, and 15AD9 points the cursor at the map again. */
int close_region_overview(uint8_t *page)
{
    if (!inset_visible) return 1;                       /* 158FA */
    if (!page) return 0;
    session.display_flags&=(uint8_t)~0x40;              /* 15904 */
    inset_visible=dispatch_inset=overview_open=0;
    inset_zoom.remaining=0;
    /* 15909..15917. 4722, the legend, stays: 153F1 clears it. */
    if (front_panel==&overview_rectangle) front_panel=NULL;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=invalidate_sprite_rectangle(page,map_palette,art,size,&overview_rectangle); /* 15919 */
    free(art);
    if (ok) restore_front_intersection(below_popup,page,&overview_rectangle,&damage_clip);
    set_cursor_to_map_rectangle();                      /* 1591C 15AD9 */
    return ok;
}

/* 1C551 outline_panel_rectangle with SI=18E9: the edges of the report
   panel in colour 18F1 (F5h) on the front buffer. */
int map_outline_report(uint8_t *page)
{
    PanelBounds r;
    if (!page || !report_rectangle(&r)) return 0;
    for (int x=r.left;x<r.right;++x) page[320*r.top+x]=page[320*(r.bottom-1)+x]=245;
    for (int y=r.top;y<r.bottom;++y) page[320*y+r.left]=page[320*y+r.right-1]=245;
    return 1;
}

/* 113AA, opcode 10 of a story scene on the map: 158FA, then
   1C551 outline_panel_rectangle draws rect 18E9 in colour 18F1 (F5h) on
   the front buffer. 113B6 then presents the phrase in rect 2244. */
int map_scene_report(uint8_t *page)
{
    return report_panel && close_region_overview(page) && map_outline_report(page);
}

/* 1936 and 1940, placed by 17DD9. The stored panel is also DBE2, which
   17D68 clears again; its left edge stays zero until the first open. */
static PanelBounds carried_panel, stored_panel;

/* 17DD9 position_equipment_panels, below and beside rect 18E9. The
   stored panel wraps above the report when it would reach row 70h. */
void position_equipment_panels(void)
{
    int left=5, top=report_top, right=232, bottom=report_top+67;
    /* 17DE2 mov DBE2,1940. */
    front_panel=&stored_panel;
    stored_panel.left=(uint16_t)(left+0x30);
    carried_panel.left=(uint16_t)(stored_panel.left+0x4d);
    carried_panel.right=stored_panel.right=(uint16_t)right;
    carried_panel.top=(uint16_t)(top+0x2b);
    carried_panel.bottom=(uint16_t)bottom;
    int y=bottom+1;
    if (y>=0x70) y-=0x6d;
    stored_panel.top=(uint16_t)y;
    stored_panel.bottom=(uint16_t)(y+0x28);
}

/* The panel half of 17D68, the close handler of the equipment menu:
   17D6F clears DBE2 and 17D78 invalidates rect 1940, which brings back
   the map and the troops under the stored panel. The report (DBE0) stays. */
int map_close_equipment(uint8_t *page)
{
    front_panel=NULL;
    if (!page || !stored_panel.left) return 1;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=invalidate_sprite_rectangle(page,map_palette,art,size,&stored_panel);
    free(art);
    return ok;
}

/* 17E1E draw_assigned_gear. The stacks of 4705 start at 18E9.left+80h
   and top+2Dh and end at the report's bottom edge, in ink F0h. */
static int draw_assigned_gear(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size)
{
    select_large_font();                                    /* 17E1E 1D068 */
    int y=report_top+0x2d;
    return draw_equipment_stacks(page,pal,art,size,session.assigned_gear,5+0x80,&y,report_top+67,240);
}

/* Port: 17C4F uses the ONMAP sheet without opening the stock panel. */
int draw_report_gear(uint8_t *page,unsigned *pal)
{
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=draw_assigned_gear(page,pal,art,size);
    free(art);
    return ok;
}

/* 17D0C show_equipment_inventory, on the front page (1C08E): 17B1B
   fills 1936 and 1940, 17E1E draws 4705, the carried columns are saved
   in 4C7C before the stock 46FE overwrites 4C60, and text 6Fh uses the
   row that 17E3D left in BX. */
int show_equipment_inventory(uint8_t *page,unsigned *pal)
{
    if (!page || !pal || !stored_panel.left) return 0;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    const PanelBounds *c=&carried_panel, *s=&stored_panel;
    fill_bordered_panel(page,&(PanelRect){(int16_t)c->left,(int16_t)c->top,(int16_t)c->right,(int16_t)c->bottom,245,251});
    fill_bordered_panel(page,&(PanelRect){(int16_t)s->left,(int16_t)s->top,(int16_t)s->right,(int16_t)s->bottom,25,30});
    int ok=draw_assigned_gear(page,pal,art,size);       /* 17D1B */
    memcpy(carried_columns,equipment_columns,sizeof carried_columns);
    int y=s->top+4;
    ok=ok && draw_equipment_stacks(page,pal,art,size,session.available_equipment,s->left+0x50,&y,s->bottom,0x1e19);
    free(art);
    if (!ok) return 0;
    draw_text_at(page,0x6f,s->left+8,y,0x1e19);          /* 17D4B..17D59, DBE4 from 1948 */
    return 1;
}

/* 1936 and 1940 as 17DD9 placed them, and 4C60 and 4C7C as 17D0C
   left them. */
void map_equipment_layout(PanelBounds panels[2],uint16_t columns[2][7][2])
{
    panels[0]=carried_panel;
    panels[1]=stored_panel;
    memcpy(columns[0],equipment_columns,sizeof equipment_columns);
    memcpy(columns[1],carried_columns,sizeof carried_columns);
}

/* 17CBB, the equipment command, up to 17CF1. The native report is drawn
   from scratch on the site's strategy map; play.c then runs 17CF1. */
int map_equipment(uint8_t *page,unsigned *pal,unsigned id,const char *report)
{
    if (!page || !pal || !id || id>67 || !report) return 0;
    const Site *site=site_at(world.troops[id-1].location);
    if (!site || site==&world.retired_troop_site) return 0;
    unsigned commands[5];
    if (!map_strategy(page,pal,(int)(site-world.sites)+1,0,commands) ||
        !map_chief_report(page,pal,id,report,0,0)) return 0;
    clear_previous_phrase(); /* 17C5D, including 17CDA's equipment report */
    return 1;
}

/* 17EE2 find_equipment_column. A zero start marks an empty stack; the
   range is half open. */
static int find_equipment_column(const uint16_t columns[7][2],int x)
{
    for (int i=0;i<7;++i)
        if (columns[i][0] && x>=columns[i][0] && x<columns[i][1]) return i;
    return -1;
}

/* The rectangle and column tests of 17E97 (4C7C in 1936) and 17EB8
   (4C60 in 1940). The caller checks 46F5 and changes the counts. */
int map_carried_column(int x,int y)
{
    if (!point_inside_panel_rectangle(&carried_panel,x,y)) return -1;
    return find_equipment_column(carried_columns,x);
}

int map_stored_column(int x,int y)
{
    if (!point_inside_panel_rectangle(&stored_panel,x,y)) return -1;
    return find_equipment_column(equipment_columns,x);
}

/* 16252 map_site_popup_kind, the index into the heights at 11D0. A site
   at war (1627E, which combat_balance includes) gives 1. An occupied fort
   or a site never visited (flag 10h) shows only its name (2). Otherwise
   label classes 0 and 3 give 0, class 2 gives 1 and class 1 gives 2. */
static int map_site_popup_kind(const Site *site)
{
    if (combat_balance(site_offset(site))>=0) return 1;
    if ((site->type>=40 && !(site->flags&8)) || !(site->flags&16)) return 2;
    int type=site_class(site);
    return type==0 || type==3 ? 0 : type==2 ? 1 : 2;
}

/* 15EE4 (sub_15EE4). Place rect 1668 beside the marker: fifteen pixels
   right, or 130 further left from column D2h, centred on the marker row
   and kept between rows 4 and 148. The open effect starts ten pixels
   above and left of the marker; the native panel is drawn at once.
   The same site with the same kind (46F7) is only refilled in place. A
   new kind closes the popup without effect 8 (46D8) and opens it again. */
static const PanelRect *site_panel(void)
{
    static PanelRect r;
    r=(PanelRect){(int16_t)popup.left,(int16_t)popup.top,(int16_t)(popup.left+106),
                  (int16_t)(popup.top+popup.height),248,16};
    return &r;
}

static int place_site_popup(uint8_t *page,int id,int kind)
{
    const struct marker *marker=lookup_map_marker(id);
    if (!marker) return 0;
    if (id==popup_site) {
        if (kind+1==popup_kind) {
            fill_panel(page,site_panel()); /* 15EFE */
            return 1;
        }
        session.skip_panel_close=1;                       /* 15F04 */
        close_site_popup(page);                           /* 15F09 */
    }
    popup_kind=kind+1;
    session.popup_kind=(uint8_t)popup_kind;               /* 15F12 */
    int height=world.map_popup_height[kind];
    if (height<30 || height>144) return 0;
    /* 15F65 subtracts ten, then DNVGA 38D8 adds eight. */
    popup.x=marker->x-2;
    popup.y=marker->y-2;
    int x=marker->x+15;
    if (x>=210) x-=130;
    int y=marker->y-height/2;
    if (y<4) y=4;
    if (y+height>148) y=148-height;
    popup.left=x;
    popup.top=y;
    popup.height=height;
    ui.site_popup=(PanelBounds){(uint16_t)x,(uint16_t)y,(uint16_t)(x+106),(uint16_t)(y+height)};
    open_panel_effect(page,6,site_panel()); /* 15F76 */
    return 1;
}

/* 1605C draw_site_vegetation. The small font (1D075) in ink 90h on
   the caller's paper: text 6Ch ten scanlines below BX (y+13), then
   either the 1E295 count after it and a horizontal stack of sprite 75h
   seven lower, or text 6Dh there before the site is prospected (flag
   20h). */
static int draw_site_vegetation(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                                const Site *site,int x,int y)
{
    const uint16_t colours=0x1000|0x90;
    select_small_font();                                     /* 1605C */
    draw_text_at(page,0x6c,x+4,y+23,colours);                /* 1606E */
    if (!(site->flags&32)) {                                 /* 1607A */
        draw_text_at(page,0x6d,x+10,y+30,colours);           /* 160A9 */
        return 1;
    }
    print_decimal_byte(page,site->vegetation);               /* 16083 */
    int count=site->vegetation;                              /* 1617A */
    if (!count) return 1;
    const SheetHeader *header=(const SheetHeader *)art;
    if (size<sizeof *header || (size_t)header->table+2*118>size ||
        ((const OffsetTable *)(art+header->table))->length<2*118) return 0;
    const SpriteHeader *sprite=sheet_sprite(art,size,117);
    if (!sprite) return 0;
    /* 1617A draw_horizontal_sprite_stack. */
    int step=stack_step(106-4,sprite->width_flags&4095,&count);
    for (int i=0;i<count;++i)
        if (!sprite_draw(art,size,117,page,pal,x+4+step*i,y+30)) return 0;
    return 1;
}

/* 160AC draw_map_equipment_or_battle. 160AF selects the large font and
   CL=9Ah keeps the caller's CH, the paper byte 1671 (10h). Without a
   battle (1627E), text 6Eh and the site's stock from DI+14h down to the
   popup's bottom edge 166E; during one, text 4Ch and the balance gauge,
   sprite 8Eh plus the 160F8 balance over 32. */
static int draw_map_equipment_or_battle(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,
                                        const Site *site,int x,int cursor,int bottom)
{
    const uint16_t colours=0x1000|0x9a;
    select_large_font();                                     /* 160AF */
    int balance=combat_balance(site_offset(site));          /* 160BE */
    if (balance<0) {
        draw_text_at(page,0x6e,x+4,cursor,colours);         /* 160C6 */
        cursor+=10;                                          /* 160C9 */
        return draw_equipment_stacks(page,pal,art,size,site->equipment,x+4,&cursor,bottom,colours); /* 160D3 */
    }
    draw_text_at(page,0x4c,x+4,cursor,colours);             /* 160D9 */
    return sprite_draw(art,size,0x8e+((balance+15)>>5),page,pal,x+51,cursor+6); /* 160F5 */
}

/* 1600E draw_map_site_details. The class prefix (1629D) and the name
   (162A6) come first; an occupied fort or an unvisited site stops there.
   The vegetation line is only for class 0 once the story flag 20h is set. */
static int draw_map_site_details(uint8_t *page,unsigned *pal,const uint8_t *art,size_t size,int id)
{
    const Site *site=location(id);
    int kind=map_site_popup_kind(site);
    if (!place_site_popup(page,id,kind)) return 0;
    popup_site=id;
    session.popup_site=(uint16_t)site_offset(site); /* 16016 */
    session.popup_kind=(uint8_t)(kind+1);
    int x=popup.left, y=popup.top;
    /* 1601A selects the large font; CH, the paper, is the constant
       byte 1671 (10h). 162A6 draws the raw phrases, so the town keeps
       its leading blank: the town (1D194), the separator through 2518
       and the suffix (1D19B). */
    const uint16_t paper=0x1000;
    select_large_font();
    draw_text_at(page,0x44+site_class(site),x+12,y+4,paper|0x9a);  /* 1629D */
    draw_text_at(page,site->region,x+4,y+13,paper|0x96);
    draw_character(page,site->name<3 ? ' ' : '-');
    draw_text_by_id(page,12+site->name);
    if (kind==2) return 1;
    int cursor=y+25;
    if ((world.story_flags&32) && kind==0) {
        if (!draw_site_vegetation(page,pal,art,size,site,x,y)) return 0;
        cursor+=17;
    }
    return draw_map_equipment_or_battle(page,pal,art,size,site,x,cursor,y+popup.height);
}

const uint8_t *map_unobscured_page(void)
{
    return instructions_visible ? below_popup : NULL;
}

/* 15BB0. The opening panel occupies the same foreground slot as
   the settlement popup. 1D03C finds the end of the first numeric
   field in command 226 and 1E2E3 writes three right-aligned digits.
   1D194 draws the command as it stands, leading blanks included. */
void map_instruction_panel(uint8_t *page)
{
    fill_bordered_panel(page,&(PanelRect){10,10,190,64,245,251}); /* 15BBA */
    select_large_font();                                          /* 15BBD */
    set_command_decimal3(226,world.troops_recruited);             /* 15BC0 */
    draw_text_at(page,226,10+10,10+8,0xf0);                       /* 15BD1 */
}

/* 15BB0 map_instructions. 1C08E draws on the front page only; DBE0
   takes the panel 194A (15BB6) and 17B1B fills it. Port: the popup
   sharing the slot is closed first, and the timer of 15C03 starts here. */
void map_instructions(uint8_t *page)
{
    if (!page) return;
    map_hide_popup(page);
    runtime.message_time=(uint16_t)runtime.ticks;
    instructions_visible=1;                                       /* 15BB6 */
    map_instruction_panel(page);                                  /* 15BBA..15BE5 */
}

static int clip_edge(int v,int end)
{
    return v<4 ? 4 : v>end ? end : v;
}

/* DNVGA 3961. The four corners are inverted only once. */
static void xor_outline(uint8_t *frame,int left,int top,int right,int bottom)
{
    for (int col=left;col<=right;++col) {
        frame[top*320+col]^=15;
        frame[bottom*320+col]^=15;
    }
    for (int row=top+1;row<bottom;++row) {
        frame[row*320+left]^=15;
        frame[row*320+right]^=15;
    }
}

/* 1554A, transition 6 from 4720 to the inset. Pass k of 15 spans k
   steps of the size over k steps of the offset; DNVGA 3733 clamps it to
   4..316 by 4..148 and the bottom row is one above the end. */
const uint8_t *map_inset_zoom_frame(void)
{
    static uint8_t frame[320*152];
    if (!inset_zoom.remaining) return NULL;
    int k=1+(POPUP_DURATION-inset_zoom.remaining)/POPUP_STEP_MS;
    int x=inset_zoom.x+k*inset_zoom.dl, y=inset_zoom.y+k*inset_zoom.dt;
    int left=clip_edge(x,316), right=clip_edge(x+k*inset_zoom.dw,316);
    int top=clip_edge(y,148), bottom=clip_edge(y+k*inset_zoom.dh,148)-1;
    memcpy(frame,inset_front,sizeof frame);
    if (bottom-top>=2) xor_outline(frame,left,top,right,bottom);
    return frame;
}

int map_inset_zoom_tick(unsigned elapsed_ms)
{
    if (!inset_zoom.remaining) return 0;
    inset_zoom.remaining=elapsed_ms>=inset_zoom.remaining ? 0 : inset_zoom.remaining-elapsed_ms;
    return 1;
}

/* 17B0F and 17B2B, effects 6 and 8. DNVGA 3733 XORs the outline
   twice per step. Keep it on the displayed page only. */
const uint8_t *map_popup_frame(void)
{
    static uint8_t frame[320*152];
    const uint8_t *zoom=map_inset_zoom_frame();
    if (zoom) return zoom;
    if (session.overview_drag) {
        int x=world.overview_x,y=world.overview_y;
        memcpy(frame,below_popup,sizeof frame);
        xor_outline(frame,x,y,x+169,y+107);
        return frame;
    }
    if (report_close_remaining) return map_report_frame(REPORT_DURATION-report_close_remaining,1);
    if (!popup.remaining) return NULL;
    /* 17B2B effect 8 runs from SI and DI as 1C6AD's last copy (1C51E)
       leaves them, not from rect 1668: in every case check_mappopup.py
       runs, its fifteen steps show no outline. */
    if (panel_effect==8) return effect_back;
    int step=1+(POPUP_DURATION-popup.remaining)/POPUP_STEP_MS;
    int dx=(popup.left-popup.x)/16, dy=(popup.top-popup.y)/16;
    int x=popup.x+step*dx, y=popup.y+step*dy;
    int w=step*(106/16), h=step*(popup.height/16);
    int left=clip_edge(x,316), right=clip_edge(x+w,316);
    int top=clip_edge(y,148), bottom=clip_edge(y+h,148)-1;
    memcpy(frame,effect_back,sizeof frame);
    if (bottom-top<2) return frame;
    xor_outline(frame,left,top,right,bottom);
    return frame;
}

/* 1578B. DNVGA toggles a small rectangular outline on the scale. */
static void highlight_spice(uint8_t *page,int level)
{
    if (level<0) return;
    int x=overview_rectangle.left+94+level*4,y=overview_rectangle.top+98;
    xor_outline(page,x,y,x+4,y+6);
}

/* 15C32. Redraw the whole strip only when the nearest site changes.
   Crossing the scale just reverses the command, even if a translated
   label overlaps the first tick. The last spice outline remains active. */
static int overview_hover(uint8_t *page,unsigned *pal,int x,int y)
{
    int inside=inset_visible && point_inside_panel_rectangle(&overview_rectangle,x,y);
    int site=inside ? map_pick(x,y) : 0;
    int selected=!site && inside && y>=overview_rectangle.top+98;
    int left=overview_rectangle.left+6,top=overview_rectangle.top+98;
    int changed=site!=inset_site;
    if (changed) {
        if (site) {
            if (!draw_overview_location(page,pal,site)) return 0;
        } else {
            for (int j=0;j<8;++j) memcpy(page+(top+j)*320+left,legend[j],158);
        }
        inset_site=site;
        session.legend_colour=0xfe;
        session.spice_level=-1;
    }
    if ((selected ? 0xf5 : 0xfe)!=session.legend_colour) { /* 157B7 */
        select_small_font();
        draw_text_at(page,inset_visible==2 ? 104 : 101,left,top,selected ? 0xfef5 : 0xf5fe);
        session.legend_colour=selected ? 0xf5 : 0xfe;
        changed=1;
    }
    if (!site && inset_visible==1 && inside && !selected) {
        int c=page[320*y+x];
        int level=c>=80 && c<=95 ? c-80 : -1;
        if (level!=session.spice_level) { /* 15774 */
            highlight_spice(page,session.spice_level);
            highlight_spice(page,level);
            session.spice_level=(int8_t)level;
            changed=1;
        }
    }
    if (changed)
        for (int j=0;j<8;++j)
            memcpy(below_popup+(top+j)*320+left,page+(top+j)*320+left,158);
    return changed;
}

void map_hide_popup(uint8_t *page)
{
    if (page && (popup_site || summary_troop || instructions_visible)) memcpy(page,below_popup,sizeof below_popup);
    if (popup_site || summary_troop) close_panel_effect(page,8);
    summary_troop=session.summary_record=0;
    instructions_visible=0;
    popup_site=0;
    session.popup_site=session.popup_kind=0;
    if (page && inset_visible) overview_hover(page,NULL,-1,-1);
}

/* 15BEB dismiss_map_instructions: with the panel 194A in DBE0, clear
   the slot and restore its rectangle 10,10..190,64 (1C6AD). */
int dismiss_map_instructions(uint8_t *page)
{
    if (!instructions_visible) return 0;                /* 15BEB */
    instructions_visible=0;                             /* 15BF6 */
    if (page)                                           /* 15BFC */
        for (int y=10;y<=64;++y) memcpy(page+320*y+10,below_popup+320*y+10,181);
    return 1;
}

/* 15C03 check_map_instructions_and_inset, the hover handler of 1A98.
   The instructions expire 1000 IRQ ticks after the last input. Otherwise
   only the inset strip follows the pointer; sites open on a click. It is
   the move handler of 1AAC too, over the dispatch inset. */
int check_map_instructions_and_inset(uint8_t *page,unsigned *pal,int x,int y)
{
    if (!page || !pal || session.overview_drag) return 0;
    if (instructions_visible && (uint16_t)(runtime.ticks-runtime.message_time)>=0x3e8) {
        hide_cursor();
        int changed=dismiss_map_instructions(page);
        show_cursor();
        return changed;
    }
    return (inset_visible || dispatch_inset) && overview_hover(page,pal,x,y);
}

/* 179DE dismiss_troop_summary. 179E0 takes the owner 46FA; 179EB
   restores rect 18DF through 15F9F (1C07C, DBE0, 1C6AD) and runs effect
   8 there. */
int dismiss_troop_summary(uint8_t *page)
{
    if (!summary_troop) return 0;
    summary_troop=session.summary_record=0;                  /* 179E0 */
    if (page)                                                /* 179EB */
        for (int j=0;j<popup.height;++j)
            memcpy(page+320*(popup.top+j)+popup.left,below_popup+320*(popup.top+j)+popup.left,106);
    close_panel_effect(page,8);
    return 1;
}

/* 15F91 close_site_popup. 46F8 and 46F7 are cleared and 1C6AD restores
   rect 1668 behind the closing outline (17B2B, effect 8 unless 46D8). */
int close_site_popup(uint8_t *page)
{
    if (!popup_site) return 0;
    popup_site=0;
    popup_kind=0;
    session.popup_site=session.popup_kind=0;
    if (page)
        for (int j=0;j<popup.height;++j)
            memcpy(page+320*(popup.top+j)+popup.left,below_popup+320*(popup.top+j)+popup.left,106);
    close_panel_effect(page,8);
    return 1;
}

int map_site_popup(void)
{
    return popup_site;
}

/* 17E97 and 17EB8 ignore a click inside rect 1668 (DBE0) outside the
   equipment screen. */
int map_in_site_popup(int x,int y)
{
    return popup_site && x>=popup.left && x<=popup.left+106 &&
           y>=popup.top && y<=popup.top+popup.height;
}

/* 1600E with 15EE4 opening the panel through effect 6. */
static int open_site_popup(uint8_t *page,unsigned *pal,int id)
{
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    int ok=art && draw_map_site_details(page,pal,art,size,id);
    free(art);
    if (!ok) {
        memcpy(page,below_popup,sizeof below_popup);
        popup_site=popup_kind=0;
        session.popup_site=session.popup_kind=0;
        popup.remaining=0;
        return 0;
    }
    return 1;
}

/* 15FB0 after close_region_overview and 17B36. The player's own site,
   a site seen in flight without the worm (story flag 40h) and the
   interior of a large building show only their details. Otherwise menu
   20DA offers command 89, disabled without an ornithopter at the
   player's location (46FF after 17F27), or 20E6 offers the worm (90).
   Returns 2 with the rows in commands, 1 for the details alone. */
int open_map_site_menu(uint8_t *page,unsigned *pal,int id,unsigned commands[5])
{
    if (!page || !pal || !visible(id) || !lookup_map_marker(id)) return 0;
    int table=0;
    if (site_offset(location(id))==world.location) table=0;
    else if (world.current_type==0xff) {
        if (world.story_flags&0x40) table=0x20e6;
    }
    else if (world.last_room<=2 || world.current_type<0x20) table=0x20da;
    if (table==0x20da) {
        uint8_t available[7]={0};
        const Site *here=site_at(world.location);
        if (here) economy_equipment(here,available);
        memset(commands,0,5*sizeof *commands);
        commands[0]=89 | (available[1] ? 0 : COMMAND_DISABLED);
        commands[1]=163;
        /* 15FE4..15FF4: and ah,1Fh, then or ah,40h without 46FF. */
        uint16_t ax=(uint16_t)(ui.fly_site_menu[0].text&0x1fff);
        if (!available[1]) ax|=MENU_DISABLED;
        ui.fly_site_menu[0].text=ax;
    } else if (table==0x20e6) {
        memset(commands,0,5*sizeof *commands);
        commands[0]=90;
        commands[1]=163;
    }
    if (!open_site_popup(page,pal,id)) return 0;
    return table ? 2 : 1;
}

/* 11C18 redraws the open popup after a phase change. 46F8 and 46F7
   outlive the rebuilt map, so 15EE4 refills the panel in place unless
   its kind changed, which replays the open effect. */
int redraw_site_popup(uint8_t *page,unsigned *pal,int id)
{
    if (!page || !pal || !id || !lookup_map_marker(id)) return 0;
    popup_site=id;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    int ok=art && draw_map_site_details(page,pal,art,size,id);
    free(art);
    return ok;
}

static int redraw_troops(uint8_t *page,unsigned *pal)
{
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    int ok=invalidate_sprite_rectangle(page,pal,art,size,&map_rectangle);
    free(art);
    if (ok && !popup_site && !summary_troop && !instructions_visible)
        memcpy(below_popup,page,sizeof below_popup);
    return ok;
}

unsigned map_summary_troop(void)
{
    return summary_troop;
}

int map_in_summary(int x,int y)
{
    return summary_troop && x>=popup.left && x<popup.left+106 &&
           y>=popup.top && y<popup.top+popup.height;
}

static int summary_line(uint8_t *page,int x,int y,int ink,unsigned command)
{
    char text[192];
    /* 18865. Expand substitutions before drawing each small-font row.
       The native cursor is composited separately from this work page. */
    if (!text_read(0,command,0,text,sizeof text)) return 0;
    for (char *line=text;line;) {
        char *next=strchr(line,'\n');
        if (next) *next++=0;
        text_small_on(page,x,y,(uint8_t)ink,240,line);
        line=next;
        y+=7;
    }
    return 1;
}

/* 178E9. Captives replace both the job and the skill with one line. */
static int summary_status(void)
{
    if (world.troop_order&32) return world.troop_order==34 ? 66 : 65;
    if (world.troop_order==2 || (world.troop_order&64)) return 0;
    if (world.troop_status_flags&512) return 63;
    if (!(world.troop_status_flags&256) || (world.troop_skill_flags&48)) return 64;
    if (!world.troop_order) return 61;
    if (world.troop_job==1) return 67;
    return world.troop_order==6 ? 62 : 0;
}

/* 15CE4, 178BC. The summary is available strictly inside the contact
   radius. Opening it does not start a conversation with the chief. */
int map_summary(uint8_t *page,unsigned *pal,unsigned id)
{
    if (!page || !pal || inset_visible) return 0;
    unsigned previous=summary_troop;
    map_hide_popup(page);
    if (!id || id==previous || id>67) return 0;
    const Troop *unit=&world.troops[id-1];
    const Site *site=site_at(unit->location);
    if (!site || distance_to(unit->longitude,unit->latitude)>=world.telepathy_range) return 0;
    int i=find_troop_sprite(id);
    if (i<0 || !troop_select(id)) return 0;
    world.job_text_id+=12;
    const MapSprite *marker=&map_sprites[i];
    int x=marker->left+15, y=marker->top-50;
    if (x>=210) x-=130;
    if (y<4) y=4;
    if (y>48) y=48;
    popup.x=marker->left-2;
    popup.y=marker->top-2;
    popup.left=x;
    popup.top=y;
    popup.height=100;
    summary_troop=id;
    session.summary_record=(uint16_t)troop_offset(unit); /* 178D0 */
    ui.summary_troop=(uint8_t)id;
    open_panel_effect(page,6,&(PanelRect){(int16_t)(x),(int16_t)(y),(int16_t)(x+106),(int16_t)(y+100),251,240});
    int bottom=y+100;
    x+=4;
    if (!summary_line(page,x+8,y+4,154,world.troop_order&64 ? 59 : 58)) return 0;
    char town[48],suffix[48],label[100];
    if (!text_read(0,site->region,0,town,sizeof town) ||
        !text_read(0,12+site->name,0,suffix,sizeof suffix)) return 0;
    snprintf(label,sizeof label,"%s%c%s",town,site->name<3 ? ' ' : '-',suffix);
    text_small_on(page,x,y+13,150,240,label);
    y+=23;
    if (!(world.troop_order&32)) {
        if (!summary_line(page,x,y,154,60)) return 0;
        y+=15;
        if (world.troop_order!=2) {
            unsigned group=world.troop_job>>2;
            unsigned skill=group<3 ? world.skill_text_ids[group] : world.direction_text_id;
            if (!summary_line(page,x,y,154,skill)) return 0;
            y+=10;
        }
    }
    int status=summary_status();
    if (status) {
        if (!summary_line(page,x,y,154,status)) return 0;
        y+=17;
    }
    if (!summary_line(page,x,y+4,150,110)) return 0;
    if (!(unit->gear&254)) return summary_line(page,x+12,y+17,150,105);
    uint8_t assigned[7];
    for (int j=0;j<7;++j) assigned[j]=(unit->gear>>(7-j))&1;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    y+=12;
    int ok=art && draw_equipment_stacks(page,pal,art,size,assigned,x,&y,bottom,150);
    free(art);
    return ok;
}

unsigned map_focused_troop(void)
{
    return focus_sprite>=0 ? map_sprites[focus_sprite].troop : 0;
}

/* 1E0A2 and 1E0DB. Visit the moving sprite entries in list order,
   skipping the focus ring and removed entries (flags C0h), before the
   location points. */
void map_pointer_targets(PointerSearch *s,int include_troops)
{
    if (include_troops)
        for (unsigned i=0;i<map_sprite_count;++i) {
            const MapSprite *m=&map_sprites[i];
            if (m->flags&(SPRITE_FOCUS|SPRITE_REMOVED)) continue;
            pointer_rectangle(s,m->left,m->top,m->right,m->bottom);
        }
    for (const struct marker *m=markers;m->site;++m) pointer_point(s,m->x,m->y);
}

/* 16946 find_troop_marker_at tests the most recently spawned entry
   first, inside its rectangle on all four sides, skipping the focus
   ring. */
unsigned map_troop_at(int x,int y)
{
    if (x<4 || x>=316 || y<4 || y>=148) return 0;
    if (inset_visible && x>=overview_rectangle.left && x<overview_rectangle.left+170 &&
        y>=overview_rectangle.top && y<overview_rectangle.top+108) return 0;
    for (unsigned i=map_sprite_count;i>0;--i) {
        const MapSprite *m=&map_sprites[i-1];
        if (m->left>=x || m->top>=y || x>=m->right || (m->flags&SPRITE_FOCUS) || y>=m->bottom) continue;
        const Troop *t=&world.troops[m->troop-1];
        if (t->task>=128 || (world.telepathy_range<2 && t->location!=world.location)) return 0;
        return m->troop;
    }
    return 0;
}

int map_focus_at(uint8_t *page,unsigned *pal,int x,int y)
{
    return map_focus_troop(page,pal,map_troop_at(x,y));
}

/* 186FA. The next report follows the moving sprite list, the focus
   ring included. Unsigned differences put smaller troop numbers after
   the end of the list. */
unsigned map_next_troop(unsigned after)
{
    unsigned best=0,distance=255;
    for (unsigned i=0;i<map_sprite_count;++i) {
        unsigned id=map_sprites[i].troop;
        const Troop *t=&world.troops[id-1];
        if (t->task>=128 || (world.telepathy_range<2 && t->location!=world.location)) continue;
        unsigned delta=(id-after)&255;
        if (!delta || delta>distance) continue;
        distance=delta;
        best=id;
    }
    return best;
}

/* 169A3 remove_troop_focus_ring. */
void remove_troop_focus_ring(void)
{
    int index=focus_sprite;
    focus_sprite=-1;
    if (index>=0) remove_moving_sprite(index);
}

/* 1697C add_troop_focus_ring. Only a troop with an entry gets the ring,
   and a troop at a site only while the site has a marker. The ring is
   spawned at the projected position from sequence 18FD and flagged 40h. */
static int add_troop_focus_ring(const uint8_t *art,size_t size,unsigned id)
{
    if (find_troop_sprite(id)<0) return 0;
    const Troop *t=get_troop_record(id);
    const struct marker *marker=NULL;
    const Site *site=site_at(t->location);
    if (!(t->task&64) && (!site || !(marker=lookup_map_marker((int)(site-world.sites)+1)))) return 0;
    int x,y;
    if (!project_troop_marker(t,marker,centre_lon,centre_lat,&x,&y)) return 0;
    MapSprite *m=spawn_sprite_sequence(art,size,focus_ring,x,y,id);
    if (!m) return 0;
    m->flags|=SPRITE_FOCUS;
    focus_sprite=(int)(m-map_sprites);
    return 1;
}

/* 1697C with ONMAP selected by 1C5CF's 1C13B. 17C24 of the following
   17C02 replaces both pointers when the troop is out of range; the port
   applies it here, after the ordinary ring starts. */
int map_add_focus_ring(unsigned id)
{
    if (!id || id>67) return 0;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    int ok=art && add_troop_focus_ring(art,size,id);
    free(art);
    if (!ok) return 0;
    MapSprite *ring=&map_sprites[focus_sprite];
    if (!map_troop_in_range(id)) ring->next=ring->start=distant_focus_ring;
    return 1;
}

int map_focus_troop(uint8_t *page,unsigned *pal,unsigned id)
{
    if (!page || !pal || !id || id>67 || find_troop_sprite(id)<0) return 0;
    map_hide_popup(page);
    if (map_focused_troop()==id) return 1;
    remove_troop_focus_ring();
    if (!map_add_focus_ring(id)) return 0;
    return redraw_troops(page,pal);
}

/* 16B55..16B82, one entry of tick_map_markers. Only animated entries
   step. At the end of the sequence an entry restarts, unless flag 2
   holds it on its last frame. */
static int step_map_sprite(MapSprite *m)
{
    if (!(m->flags&SPRITE_ANIMATED)) return 0;
    const uint8_t *p=m->next;
    if (!*p) {
        p=m->start;
        if (m->flags&SPRITE_ONCE) return 0;
    }
    m->sprite=p[0];
    m->next=p+3;
    step_moving_sprite(m,(int8_t)p[1],(int8_t)p[2]);
    return 1;
}

/* 16B34 tick_map_markers. Three calls in four step only the focus ring
   (4752); the fourth steps the whole list, the ring included. 1C661
   redraws each moved sprite at once; the port's screen tick presents
   them (map_tick, map_report_tick). */
static void tick_map_markers(void)
{
    MapSprite *list=map_sprites;
    unsigned n=map_sprite_count;
    if (++session.marker_phase&3) {
        if (focus_sprite<0) return;
        list=&map_sprites[focus_sprite];
        n=1;
    }
    for (unsigned i=0;i<n;++i) markers_moved|=step_map_sprite(&list[i]);
}

/* 1DA5F remove_timed_callback with si=6B34 (tick_map_markers). */
static void remove_tick_map_markers(void)
{
    remove_timed_callback(TIMED_MAP_MARKERS);
    markers_moved=0;
}

/* 15AEA..15B02, the tail of 15ADF leave_strategy_map after play.c has
   run 17B36, 46EB and 46F3: 3CBE, the marker list A5C0, the panel slots
   DBE0 and DBE2, the selected troop 1954, the draw order 2786=C827, then
   the tail jump to 1DA5F for 16B34. */
void map_leave_strategy_map(void)
{
    map_sprite_count=0;          /* 15AEA 3CBE */
    markers[0].site=0;           /* 15AED A5C0 */
    report_panel=0;              /* 15AF0 DBE0 */
    report_close_remaining=popup.remaining=0;
    inset_visible=dispatch_inset=overview_open=instructions_visible=0;
    front_panel=NULL;            /* 15AF3 DBE2 */
    ui.selected_troop=ui.summary_troop=0; /* 15AF6 word 1954 */
    draw_order=first_map_sprite; /* 15AF9 [2786]=C827 */
    reset_secondary_clip_rect(&damage_clip); /* Port: end the map renderer's clip scope. */
    reset_sprite_clip(&sprite_clip);
    sprite_release_sheet(37);
    remove_tick_map_markers();   /* 15AFF si=6B34, 15B02 jmp 1DA5F */
}

/* 15A66 installs 16B34 every 15 DOS ticks; 1D9D2 steps it (timegame.c)
   and this presents the sprites it moved. */
int map_tick(uint8_t *page,unsigned *pal,unsigned elapsed_ms)
{
    if (!page || !pal) return 0;
    /* Port: the mouse may be stationary when 15C03 becomes due. */
    int expired=0;
    if (instructions_visible && (uint16_t)(runtime.ticks-runtime.message_time)>=0x3e8)
        expired=check_map_instructions_and_inset(page,pal,-1,-1);
    if (report_close_remaining) {
        report_close_remaining=elapsed_ms>=report_close_remaining ? 0 : report_close_remaining-elapsed_ms;
        expired=1;
    }
    if (popup.remaining) {
        popup.remaining=elapsed_ms>=popup.remaining ? 0 : popup.remaining-elapsed_ms;
        expired=1;
    }
    expired|=map_inset_zoom_tick(elapsed_ms);
    if (!markers_moved || !map_sprite_count) return expired;
    markers_moved=0;
    return redraw_troops(page,pal) || expired;
}

/* 16B34 keeps the marker list running behind an open chief report or a
   story scene on the map. Keep the palette and the portrait intact while
   updating the visible map; 1C7A8 restores the front buffer inside DBE0
   and DBE2 (the 0E inset behind a report). */
int map_report_tick(uint8_t *page,unsigned elapsed_ms)
{
    if (!page || !map_sprite_count || !elapsed_ms) return 0;
    uint8_t background[320*200];
    if (!popup_site && !instructions_visible && !markers_moved) return 0;
    memcpy(background,below_popup,sizeof below_popup);
    if (!map_tick(background,map_palette,elapsed_ms)) return 0;
    save_panel_front(page);
    for (int y=4;y<148;++y) {
        int x=y>=report_top && y<report_top+67 ? 232 : 4;
        memcpy(page+320*y+x,background+320*y+x,316-x);
    }
    restore_panel_front(page);
    return 1;
}

/* 15A9A at the detail centre 197C and 197E, which a selected site does
   not move. */
int map_strategy(uint8_t *page,unsigned *pal,int selected,int overlay,unsigned commands[5])
{
    if (!visible(selected)) return 0;
    return map_strategy_at(page,pal,ui.globe_longitude,ui.globe_latitude,
                           selected,overlay,commands);
}

/* 1BC64 opens the selected coordinates even over uncharted desert.
   The rest of 15A9A redraw_dune_map: the player, the troops, the
   overview while 46EB bit 6 is set, the commands and the cursor. */
int map_strategy_at(uint8_t *page,unsigned *pal,uint16_t lon,int lat,int selected,
                    int overlay,unsigned commands[5])
{
    (void)selected; /* 1878C does not depend on the selected site. */
    if (!commands || overlay<0 || overlay>2) return 0;
    /* A report left open by a map arrow or the instructions (DBE0)
       outlive 15A9A, whose 15ABF 1C6AD restores the panel from the front
       buffer. A report keeps the palette. The port clears the page first,
       so both are kept here. */
    static unsigned report_palette[256];
    save_report_front(page);
    if (report_panel) memcpy(report_palette,pal,sizeof report_palette);
    if (!init_dune_map_frame(page,pal,lon,lat)) return 0;
    size_t size;
    uint8_t *art=archive_load("ONMAP.HSQ",&size);
    if (!art) return 0;
    if (lat< -75) lat=-75;
    if (lat>75) lat=75;
    /* 15AAA 1C13B selects ONMAP, whose 1C1AA installs its ranges unless
       DBB4 already names it; the port reinstalls them as sprite_draw does.
       15A94 draw_map_panel_controls is hud_map. It is drawn before
       1878C fills the command rows. */
    int ok=size>=2 && vga_load_palette(art+2,art+((const SheetHeader *)art)->table,pal) &&
           hud_map(page,pal) && draw_player_map_marker(page,pal,DETAIL_VIEW,&sprite_clip,lon,lat);
    if (ok) {
        /* 15AB3 save_scene_backdrop, then 3CBE=0. */
        save_view_to_backdrop(landscape,page);
        map_sprite_count=0;
        draw_visible_map_troops(art,size,lon,lat);
        restore_report_front(page);
        /* 15ABF invalidates 46E3. */
        ok=invalidate_sprite_rectangle(page,pal,art,size,&map_rectangle);
    }
    /* 15A9A falls into 15AD3 after the overview. The port redraws the
       whole map for the toggle 153F1, the refresh 15D6D and the pan 15B10
       as well, and those end at 15575 with DC58 on the inset; under the
       dispatch inset they keep 1AAC. */
    if (ok) {
        if (play_input_record()==INPUT_INSET) set_cursor_to_map_rectangle();
        else restore_map_input();
    }
    /* 153F1 opens the inset through 1541F. */
    if (overlay && !overview_open) {
        ui.overview_longitude=centre_lon;
        ui.overview_latitude=(int16_t)centre_lat;
        /* 15400 mov 4720,1E6E. */
        session.overview_zoom_from=0x1e6e;
    }
    /* 15909 close_region_overview clears the slot that holds 4710. */
    if (!overlay && front_panel==&overview_rectangle) front_panel=NULL;
    overview_open=overlay!=0;
    inset_visible=overlay;
    ok=ok && (!overlay || draw_region_overview(page,pal,art,size,ui.overview_longitude,ui.overview_latitude,overlay));
    if (ok) {
        if (report_panel) memcpy(pal,report_palette,sizeof report_palette);
        /* 1C7A2 already keeps the map under the instructions. */
        if (!instructions_visible) memcpy(below_popup,page,sizeof below_popup);
        memcpy(map_palette,pal,sizeof map_palette);
    }
    free(art);
    if (!ok) return 0;
    configure_strategy_map_commands(commands);
    return 1;
}

/* 1878C configure_strategy_map_commands fills menu 20F2 in this order.
   167 needs the ground, room 1 or 2 of a palace or fort, and an
   ornithopter available at the current location. The overview waits for
   stage 5 and the prospector row is absent until then. Below telepathy
   range 2 the contact row reads 147 and needs a resting first troop at
   the current location. Otherwise 98 needs a drawn troop marker (3CBE).
   The text words go to the table at [bp+6]..[bp+12] (row 0, 63h, is
   never written) and to COMMANDS. The tail 18816..1881C, set_command_menu
   (20F2, 0F66, FFh) and the jump to 1C13B, is play.c:play_map's, whose
   1D397 draws the rows. */
void configure_strategy_map_commands(unsigned commands[5])
{
    unsigned ax=167 | COMMAND_DISABLED;
    if (world.current_type!=0xff &&
        (world.current_type<0x20 || world.last_room<3)) {
        uint8_t available[7]={0};
        const Site *here=site_at(world.location);
        if (here) economy_equipment(here,available);
        ax=167;
        if (!available[1]) ax|=COMMAND_DISABLED;
    }
    commands[0]=99;
    commands[3]=ax;
    commands[2]=100 | COMMAND_DISABLED;
    commands[4]=0;
    if (world.stage>=5) {
        commands[2]&=~COMMAND_DISABLED;
        commands[4]=103;
    }
    if (world.telepathy_range<2) {
        commands[1]=147 | COMMAND_DISABLED;
        const Site *here=site_at(world.location);
        unsigned id=here ? here->first_troop : 0;
        if (id && id<=67 && world.troops[id-1].task<0x80)
            commands[1]&=~COMMAND_DISABLED;
    } else {
        commands[1]=98;
        if (!map_sprite_count) commands[1]|=COMMAND_DISABLED;
    }
    for (int i=1;i<5;++i) ui.strategy_menu[i].text=(uint16_t)commands[i];
}

/* Port: enhancement, map_wide.h. The detail map's sprites past 46E3 for
   the window's zoomed views. Nothing here writes game state. */
void map_wide_centre(uint16_t *lon,int *lat)
{
    *lon=centre_lon;
    *lat=centre_lat;
}

const uint8_t *map_wide_backdrop(void)
{
    return landscape;
}

/* Port: enhancement. The whole-list steps of 16B34 (3 calls in 4 step
   the focus ring alone) counted from 46F6, which wraps at 256; read
   often enough (each paint and window tick) none is missed. */
unsigned map_wide_marker_clock(void)
{
    static unsigned steps;
    static int last=-1;
    int phase=session.marker_phase;
    if (last>=0) steps+=(unsigned)(((last+(uint8_t)(phase-last))>>2)-(last>>2));
    last=phase;
    return steps;
}

/* Port: enhancement. A troop without an entry as 1C5CF would have
   spawned it and 16B34 stepped it STEPS times: its sprite and top left
   corner *X,*Y about its centre X,Y. The random first frame of 1C5CF is
   the troop's number instead, so neighbours still differ. 0 if ONMAP has
   no frame 0. */
static int wide_troop_frame(const uint8_t *frames,unsigned id,unsigned steps,int *x,int *y,
                            unsigned *sprite)
{
    static uint8_t *art;
    static size_t size;
    static int loaded;
    if (!loaded) {
        loaded=1;
        art=archive_load("ONMAP.HSQ",&size);
    }
    const SpriteHeader *h=art ? sheet_sprite(art,size,frames[0]) : NULL;
    if (!h) return 0;
    *x-=(h->width_flags&0x0fff)>>1;   /* 1C60B */
    *y-=h->height>>1;
    *sprite=frames[0];
    unsigned count=1;
    while (frames[3*count]) ++count;
    if (count<2 || !steps) return 1;
    unsigned first=id%count, whole=steps/count, rest=steps%count;
    int cx=0,cy=0;
    for (unsigned i=0;i<count;++i) cx+=(int8_t)frames[3*i+1], cy+=(int8_t)frames[3*i+2];
    *x+=(int)whole*cx;
    *y+=(int)whole*cy;
    for (unsigned i=0;i<rest;++i) {   /* 16B55: each step shows an entry and moves by it */
        const uint8_t *p=frames+3*((first+i)%count);
        *x+=(int8_t)p[1];
        *y+=(int8_t)p[2];
    }
    *sprite=frames[3*((first+steps-1)%count)];
    return 1;
}

/* Port: enhancement. The vegetation of 1633B on every ring, the sites of
   15DCE, the player of 16314, then the troops in 1C835's order: the
   entries of the moving sprite list as they stand, and 16715's troops
   without one at 1686E's position, unclipped, stepped as 16B34 steps the
   list (map_wide_marker_clock). */
void map_wide_marks(MapWideVisit *visit,void *context)
{
    enum { RINGS=98 };
    uint16_t lon=centre_lon;
    int lat0=centre_lat;
    if (!visit || !map_origin || !world_map) return;
    for (int lat=-RINGS;lat<=RINGS && abs(lat0)<=75;++lat) {
        const uint16_t *ring=latitude[abs(lat)];
        int base=(int)(map_origin-world_map)+(lat<0 ? -ring[0] : ring[0]);
        int width=2*ring[1];
        if (base<0 || !width || (size_t)(base+width+1)>=world_map_size) continue;
        int tile0=(lon*width+32768)>>16;
        for (int d=-(int)ring[1];d<(int)ring[1];++d) {
            int offset=base+((tile0+d)%width+width)%width;
            if ((world_map[offset]&0x30)!=0x10) continue;
            int pair=(world_map[offset+1]&0x30)==0x10;
            MapWideMark m={0,MAP_WIDE_CENTRED,MAP_WIDE_VEGETATION,(uint16_t)(120+pair),
                           CENTRE_X+4*d+(((width+offset)>>2)&3),
                           CENTRE_Y+4*(lat-lat0)+(offset&3)};
            visit(context,&m);
        }
    }
    for (int id=1;id<=LOCATIONS;++id) {
        const Site *p=location(id);
        if (p->region==255 && p->name==255) break;
        if ((p->flags&128) || abs(p->latitude)>98) continue;
        MapWideMark m={0,MAP_WIDE_CENTRED,MAP_WIDE_SITE,
                       (uint16_t)map_location_sprite(DETAIL_VIEW,id),0,0};
        world_to_map_screen(p->longitude,p->latitude,lon,lat0,&m.x,&m.y);
        visit(context,&m);
    }
    int px,py;
    if (get_world_position(&px,&py) && abs(py)<=98) {
        MapWideMark m={1,MAP_WIDE_BOTTOM,MAP_WIDE_PLAYER,76,0,0};
        world_to_map_screen(px,py,lon,lat0,&m.x,&m.y);
        m.x-=13;
        visit(context,&m);
    }
    MapWideMark list[MAP_SPRITES+67];
    int keys[MAP_SPRITES+67], n=0;
    unsigned stepped=map_wide_marker_clock();
    for (unsigned i=0;i<map_sprite_count && draw_order==next_map_sprite;++i) {
        const MapSprite *s=&map_sprites[i];
        if (s->flags&SPRITE_REMOVED) continue;
        list[n]=(MapWideMark){0,MAP_WIDE_CORNER,MAP_WIDE_TROOP,(uint16_t)s->sprite,s->left,s->top,
                              (uint8_t)(s->flags&SPRITE_FOCUS ? 0 : s->troop),1};
        keys[n++]=s->flags&SPRITE_FOCUS ? 0x7fffffff : s->right+s->bottom;
    }
    for (unsigned id=1;id<=67;++id) {
        const Troop *t=get_troop_record(id);
        if (find_troop_sprite(id)>=0) continue;
        int x,y;
        if (t->task&64) {
            if ((t->flags&16) || abs(t->latitude)>98) continue;
            world_to_map_screen(t->longitude,t->latitude,lon,lat0,&x,&y);
        } else {
            const Site *site=site_at(t->location);
            if (!site || site==&world.retired_troop_site || (site->flags&128) ||
                abs(site->latitude)>98) continue;
            /* 16715 walks the site's list from [di+9]. */
            unsigned k=site->first_troop, links=0;
            while (k && k<=67 && k!=id && links++<67) k=world.troops[k-1].next;
            if (k!=id) continue;
            int slot=(t->slot-1)&15;
            if (site->flags&2) slot^=8;
            world_to_map_screen(site->longitude,site->latitude,lon,lat0,&x,&y);
            x+=map_slots[slot].dx;
            y+=map_slots[slot].dy;
        }
        unsigned seq=troop_marker_animation(t);
        const uint8_t *frames=seq ? marker_sequence(seq) : NULL;
        if (!frames) continue;
        int cx=x,cy=y;
        unsigned sprite;
        if (wide_troop_frame(frames,id,stepped,&cx,&cy,&sprite))
            list[n]=(MapWideMark){0,MAP_WIDE_CORNER,MAP_WIDE_TROOP,(uint16_t)sprite,cx,cy,(uint8_t)id,0};
        else list[n]=(MapWideMark){0,MAP_WIDE_CENTRED,MAP_WIDE_TROOP,frames[0],x,y,(uint8_t)id,0};
        keys[n++]=x+y+8;  /* right plus bottom for a marker of about 8 by 8 */
    }
    /* 1C835 takes the smallest key, the later entry on a tie. */
    for (int done=0;done<n;) {
        int best=-1;
        for (int i=0;i<n;++i)
            if (keys[i]!=INT_MIN && (best<0 || keys[i]<=keys[best])) best=i;
        visit(context,&list[best]);
        keys[best]=INT_MIN;
        ++done;
    }
}

/* Port: enhancement, map_wide.h. find_nearest_map_sietch (15E6B) over
   the visible sites projected about the detail centre, not only the
   markers inside 46E3: the window's group move picks its site with it
   on the zoomed map. Nothing here writes game state. */
int map_wide_site_at(int x,int y,int limit)
{
    int best=0,distance=limit;
    for (int id=1;id<=LOCATIONS;++id) {
        const Site *p=location(id);
        if (p->region==255 && p->name==255) break;
        if (!visible(id) || p->type>=0x31) continue;
        int sx,sy;
        world_to_map_screen(p->longitude,p->latitude,centre_lon,centre_lat,&sx,&sy);
        int d=abs(sx-x)+abs(sy-y);
        if (d>=distance) continue;  /* 15EB5 keeps the first tie */
        distance=d;
        best=id;
    }
    return best;
}

/* Port: enhancement. The panels over 46E3 that keep their place on the
   window's zoomed map, in drawing order: a troop's report 18E9 (DBE0)
   and its stored equipment 1940 (DBE2), the inset 4710, the popup 1668
   beside the point its effect starts from and the instructions 194A.
   Each is left out while its effect runs, the inset while it is being
   dragged (the window shows the page below it then). */
int map_wide_panels(MapWidePanel panels[MAP_WIDE_PANELS],int *direct)
{
    int n=0;
    PanelBounds r;
    *direct=session.overview_drag!=0;
    if (report_panel && !report_close_remaining && !play_report_animating() && report_rectangle(&r)) {
        panels[n++]=(MapWidePanel){r.left,r.top,r.right,r.bottom,MAP_WIDE_REPORT,0,0};
        if (front_panel==&stored_panel && stored_panel.left && stored_panel.bottom<=152)
            panels[n++]=(MapWidePanel){stored_panel.left,stored_panel.top,stored_panel.right,
                                       stored_panel.bottom,MAP_WIDE_STORED,0,0};
    }
    if (inset_visible && !inset_zoom.remaining && !session.overview_drag)
        panels[n++]=(MapWidePanel){overview_rectangle.left,overview_rectangle.top,
                                   overview_rectangle.left+170,overview_rectangle.top+108,
                                   MAP_WIDE_INSET,0,0};
    if ((popup_site || summary_troop) && !popup.remaining && !report_close_remaining)
        panels[n++]=(MapWidePanel){popup.left,popup.top,popup.left+106,popup.top+popup.height,
                                   MAP_WIDE_POPUP,popup.x+2,popup.y+2};
    if (instructions_visible)
        panels[n++]=(MapWidePanel){10,10,191,65,MAP_WIDE_INSTRUCTIONS,0,0};
    return n;
}

/* Port: enhancement. The effect win32.c's paint shows and the page it
   XORs its outlines into: map_popup_frame on the strategy map, else a
   report's opening (map_report_frame over below_popup) or the dispatch
   inset's zoom. *OPENING is the popup's, which starts from X,Y. */
const uint8_t *map_wide_effect(const uint8_t **back,MapWidePanel *opening)
{
    *opening=(MapWidePanel){0,0,0,0,-1,0,0};
    if (!play_on_map()) {
        const uint8_t *shown=play_equipment_frame();
        if (shown) *back=below_popup;
        else if (dispatch_open() && (shown=map_inset_zoom_frame())!=NULL) *back=inset_front;
        return shown;
    }
    const uint8_t *frame=map_popup_frame();
    if (!frame) return NULL;
    if (inset_zoom.remaining) *back=inset_front;
    else if (session.overview_drag || report_close_remaining) *back=below_popup;
    else {
        *back=effect_back;
        *opening=(MapWidePanel){popup.left,popup.top,popup.left+106,popup.top+popup.height,
                                MAP_WIDE_POPUP,popup.x+2,popup.y+2};
    }
    return frame;
}

/* Port: enhancement, map_wide.h. The dispatch inset 4710 for the
   window's zoomed view of it. Nothing here writes game state. */
int map_wide_inset(int *left,int *top)
{
    *left=overview_rectangle.left;
    *top=overview_rectangle.top;
    return dispatch_inset && inset_visible && !inset_zoom.remaining && !session.overview_drag;
}

void map_wide_inset_centre(uint16_t *lon,int *lat)
{
    *lon=ui.overview_longitude;
    *lat=ui.overview_latitude;
}

/* Port: enhancement. The region under column DX off the centre of ring
   LAT as region_row reads it (the rows of 1B714 about LON), -1 off the
   ring. */
static int wide_region(const uint8_t *regions,size_t bytes,int lon,int lat,int dx)
{
    if (abs(lat)>98) return -1;
    int width=2*latitude[abs(lat)][1];
    int offset=latitude[abs(lat)][0];
    if (!width || dx<-width/2 || dx>=width-width/2) return -1;
    size_t at=(size_t)(0x62fc+(lat<0 ? -offset : offset)+((lon*width>>16)+width+dx)%width);
    return at<bytes ? regions[at] : -1;
}

/* Port: enhancement. draw_region_rows (395D) on every ring: a region's
   colour where it matches the next column and the next row, else the
   border 70h; the occupation bands rotate by row from the body's top row
   as 2497 rotates its table. The view's polar trim (clip_region_row) and
   last column belong to the 1x body and are left out. */
const uint8_t *map_wide_regions(uint16_t longitude,int latitude0,
                                int *left,int *top,int *width,int *height)
{
    enum { RINGS=98, ROWS=2*RINGS+1 };
    static uint8_t *regions, *picture, built_colours[256];
    static size_t bytes;
    static int columns, built_lon=-1, built_lat, built_overlay;
    if (!regions) {
        regions=archive_load("MAP2.HSQ",&bytes);
        if (!regions) return NULL;
    }
    if (bytes!=0xc5f9 || !latitude[0][1]) return NULL;
    if (!picture) {
        columns=2*latitude[0][1];
        picture=malloc((size_t)columns*ROWS);
        if (!picture) return NULL;
    }
    *left=-columns/2;
    *top=-RINGS-latitude0;
    *width=columns;
    *height=ROWS;
    int overlay=inset_visible==2 ? 2 : 1;
    uint8_t colours[256];
    build_region_colours(colours,overlay);
    if (built_lon==longitude && built_lat==latitude0 && built_overlay==overlay &&
        !memcmp(colours,built_colours,sizeof colours)) return picture;
    built_lon=longitude;
    built_lat=latitude0;
    built_overlay=overlay;
    memcpy(built_colours,colours,sizeof colours);
    for (int r=0;r<ROWS;++r) {
        int lat=r-RINGS, phase=((lat-(latitude0-44))%4+4)%4;
        uint8_t *out=picture+(size_t)columns*(size_t)r;
        for (int c=0;c<columns;++c) {
            int dx=c+*left, here=wide_region(regions,bytes,longitude,lat,dx);
            if (here<0) { out[c]=0; continue; }
            int next=wide_region(regions,bytes,longitude,lat,dx+1);
            int below=wide_region(regions,bytes,longitude,lat+1,dx);
            uint8_t v=0x70;
            if (here==(next<0 ? 0 : next) && here==(below<0 ? 0 : below)) {
                v=colours[here];
                if (overlay==2 && v!=0x70) {
                    int bits=2*phase;
                    if (bits) v=(uint8_t)((v<<bits)|(v>>(8-bits)));
                    v=(uint8_t)(0x71+(v&3));
                }
            }
            out[c]=v;
        }
    }
    return picture;
}

/* Port: enhancement. 1542F's marks unclipped: 15DCE's sites, 154AD's
   outline of the detail viewport, 162F2's ICONES 54 on the chief 4758
   and 1813E's route, each route leg across the seam drawn to the far
   end's image a turn away. */
void map_wide_inset_marks(MapWideVisit *visit,MapWideLineVisit *line,void *context)
{
    uint16_t lon=ui.overview_longitude;
    int lat=ui.overview_latitude;
    if (!visit || !line) return;
    for (int id=1;id<=LOCATIONS;++id) {
        const Site *p=location(id);
        if (p->region==255 && p->name==255) break;
        if ((p->flags&128) || abs(p->latitude)>98) continue;
        MapWideMark m={1,MAP_WIDE_CENTRED,MAP_WIDE_SITE,
                       (uint16_t)map_location_sprite(OVERVIEW_VIEW,id),0,0};
        world_to_map_point(OVERVIEW_VIEW,p->longitude,p->latitude,lon,lat,&m.x,&m.y);
        visit(context,&m);
    }
    if (abs(centre_lat)<=98) {
        int x0,y0;
        world_to_map_point(OVERVIEW_VIEW,centre_lon,centre_lat,lon,lat,&x0,&y0);
        int l=x0-40, r=x0+39, t=y0-20, b=y0+19;
        MapWideLine edges[4]={{l,t,r,t,251},{l,b,r,b,251},{l,t,l,b,251},{r,t,r,b,251}};
        for (int i=0;i<4;++i) line(context,&edges[i]);
    }
    unsigned id=report_chief;
    if (!id || id>67) return;
    const Troop *t=get_troop_record(id);
    const Site *at=t->task&64 ? NULL : site_at(t->location);
    int tx=t->task&64 ? t->longitude : at ? at->longitude : 0;
    int ty=t->task&64 ? t->latitude : at ? at->latitude : 999;
    if (abs(ty)<=98) {
        MapWideMark m={1,MAP_WIDE_BOTTOM,MAP_WIDE_SITE,54,0,0};
        world_to_map_point(OVERVIEW_VIEW,tx,ty,lon,lat,&m.x,&m.y);
        visit(context,&m);
    }
    t=&world.troops[id-1];
    if (abs(t->latitude)>98) return;
    int x,y;
    world_to_map_point(OVERVIEW_VIEW,t->longitude,t->latitude,lon,lat,&x,&y);
    int previous=t->longitude, previous_lat=t->latitude;
    unsigned stops=id==3 ? session.route_count : 1;
    for (unsigned i=0;i<stops && i<3;++i) {
        const Site *stop=id==3 ? site_at(session.route[i]) : site_at(t->location);
        if (!stop || stop==&world.retired_troop_site || abs(stop->latitude)>98) return;
        int x1,y1;
        world_to_map_point(OVERVIEW_VIEW,stop->longitude,stop->latitude,lon,lat,&x1,&y1);
        int diff=(int16_t)(previous-stop->longitude);
        if ((diff<0)!=(x<x1) && abs(x-x1)>=80) {
            int s=x1<x ? 1 : -1;
            MapWideLine a={x,y,x1+s*2*latitude[abs(stop->latitude)][1],y1,12};
            MapWideLine b={x-s*2*latitude[abs(previous_lat)][1],y,x1,y1,12};
            line(context,&a);
            line(context,&b);
        } else {
            MapWideLine a={x,y,x1,y1,12};
            line(context,&a);
        }
        previous=stop->longitude;
        previous_lat=stop->latitude;
        x=x1;
        y=y1;
    }
}

int map_wide_inset_pick(int x,int y,int *sx,int *sy)
{
    if (!dispatch_inset || !inset_visible) return 0;
    int id=map_pick(x,y);
    if (id<=0) return 0;
    const Site *p=location(id);
    if (abs(p->latitude)>98) return 0;
    world_to_map_point(OVERVIEW_VIEW,p->longitude,p->latitude,
                       ui.overview_longitude,ui.overview_latitude,sx,sy);
    return id;
}

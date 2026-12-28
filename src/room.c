#include "room.h"
#include "archive.h"
#include "sprite.h"
#include "state.h"
#include "timegame.h"
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 320, HEIGHT = 152 };

static int word_at(const unsigned char *p)
{
    return p[0] | (p[1] << 8);
}

static void draw_line(unsigned char *screen, const unsigned char *p, int colour)
{
    int x = word_at(p), y = word_at(p + 2);
    int ex = word_at(p + 4), ey = word_at(p + 6);
    int dx = abs(ex - x), dy = -abs(ey - y);
    int sx = x < ex ? 1 : -1, sy = y < ey ? 1 : -1;
    /* DNVGA +1B1F steps before plotting a diagonal. Axis-aligned
       lines at +1A3A and +1A86 include both endpoints. */
    int paint = !dx || !dy;
    int error = dx + dy;
    for (;;) {
        int delta = 2 * error;
        if (paint && x < WIDTH && y < HEIGHT)
            screen[y * WIDTH + x] = (unsigned char)colour;
        paint = 1;
        if (x == ex && y == ey)
            break;
        if (delta >= dy) {
            error += dy;
            x += sx;
        }
        if (delta <= dx) {
            error += dx;
            y += sy;
        }
    }
}

/* 13E13, 13E80. Each chain writes successive x coordinates, starting
   at the polygon's first row. A shallow edge records x immediately
   before y advances. Horizontal and vertical edges include an endpoint. */
typedef struct {
    int x[HEIGHT];
    int count;
} EdgeChain;

static void edge(EdgeChain *chain, int x, int y, int ex, int ey)
{
    int dx=abs(ex-x), dy=abs(ey-y);
    if (!dy || !dx) {
        if (!dy && ex<x) x=ex;
        for (int i=0; i<=dy && chain->count<HEIGHT; ++i)
            chain->x[chain->count++]=x;
        return;
    }
    int step=ex>x ? 1 : -1;
    int major=dx>dy ? dx : dy;
    int minor=dx>dy ? dy : dx;
    int error=major/2;
    for (int i=0; i<major && chain->count<HEIGHT; ++i) {
        error+=minor;
        int diagonal=error>=major;
        if (diagonal) error-=major;
        if (ey>y && (dy>=dx || diagonal))
            chain->x[chain->count++]=x;
        if (dx>dy || diagonal) x+=step;
    }
}

/* 13BE9. Bit 14 ends the first
   edge chain and bit 15 ends the second. The chains share both ends. */
const unsigned char *room_polygon(unsigned char *screen, int command,
                                    const unsigned char *p, const unsigned char *end)
{
    EdgeChain sides[2]={0};
    int side=0;
    int x0, y0, x, y, ex, ey, marker;
    if (end - p < 6)
        return NULL;
    int dx = (int8_t)p[0] * 16, dy = (int8_t)p[1] * 16;
    unsigned noise = (command & 0x3e00) != 0;
    x0 = x = ex = word_at(p + 2);
    y0 = y = ey = word_at(p + 4);
    p += 6;
    do {
        int nx, ny;
        if (end - p < 4)
            return NULL;
        marker = word_at(p);
        nx = marker & 0x3fff;
        ny = word_at(p + 2);
        p += 4;
        edge(&sides[side], x, y, nx, ny);
        x = nx;
        y = ny;
        if (!side && (marker & 0x4000)) {
            side=1;
            ex = x;
            ey = y;
            x = x0;
            y = y0;
        }
    } while (!(marker & 0x8000));
    if (!side || ey<=y0) return NULL;
    edge(&sides[1], x, y, ex, ey);
    for (int i = y0; i < ey && i < HEIGHT; ++i) {
        int row=i-y0;
        if (row>=sides[0].count || row>=sides[1].count) return NULL;
        int a=sides[0].x[row], b=sides[1].x[row];
        int first=a<b ? a : b, last=a<b ? b : a;
        if (last >= WIDTH)
            last = WIDTH - 1;
        if (first > last)
            continue;
        /* DNVGA 38E9. A 16-bit feedback register dithers the ramp.
           The low bit of the command's high byte reverses the span. */
        int shade = (command & 255) * 256 + (i - y0) * dy;
        for (int column = first; column <= last; ++column) {
            int xout = (command & 256) ? last - (column - first) : column;
            noise = (noise >> 1) ^ ((noise & 1) ? ((command & 0x3e00) | 2) : 0);
            screen[i * WIDTH + xout] = (uint8_t)(((uint16_t)shade >> 8) + (noise & 3) - 1);
            shade += dx;
        }
    }
    return p;
}

/* 13D2F. Two consecutive sprites form one standing figure. */
/* Retain the character slot separately from its costume. Several chiefs
   in the same room can share a sprite and have different troop orders. */
static uint8_t aircraft[320*200];

void room_clear_hits(void)
{
    memset(session.anchors,0xff,sizeof session.anchors);
    session.aircraft_x=session.aircraft_y=0;
}

/* 13AA9 uses the same part order and offsets for ORNY and ORNYTK. */
static int draw_aircraft(const uint8_t *art,size_t size,uint8_t *page,unsigned *palette,
                         int x,int y,int frame)
{
    int gear=frame<=15 ? 0 : frame>=20 ? 5 : frame-15;
    int wings=frame<14 ? frame : 14;
    return sprite_draw(art,size,0,page,palette,x,y)
        && sprite_draw(art,size,1,page,palette,x+6,y+30)
        && sprite_draw(art,size,2+gear,page,palette,x+4,y+50)
        && sprite_draw(art,size,8+wings,page,palette,x-81,y-3);
}

/* 13A95 get_ornithopter_origin. */
static void ornithopter_origin(int type,int *x,int *y)
{
    *x=149;
    *y=57;
    if (type>=32) {
        *x=202;
        *y=73;
    }
}

/* 14821. CL determines the sign of the horizontal component of the
   trajectory. The folded craft in the foreground remain stationary. */
static int aircraft_frame(uint8_t *screen,unsigned *palette,int type,int parked,
                          unsigned frame,int cl)
{
    size_t size;
    if (!screen || !palette || frame>32) return 0;
    uint8_t *art=archive_load("ORNYTK.HSQ",&size);
    if (!art) return 0;
    int x,y;
    ornithopter_origin(type,&x,&y);                  /* 14831 */
    if (frame>14) {                                  /* 14840 */
        int t=(int)frame-14;
        int stride=cl<0 ? -5 : 5;
        x-=stride*t;
        y-=t*t/2;
    }
    int ok=draw_aircraft(art,size,screen,palette,x,y,(int)frame);
    ornithopter_origin(type,&x,&y);                  /* 14860 */
    /* 14874 enters 13A73 at the advance and LOOP, so CX includes
       the moving aircraft. PARKED is the count after the first LOOP. */
    for (int i=0;ok && i<parked;++i) {
        x+=70;
        y+=10;
        if (x-81>=WIDTH) break;
        ok=draw_aircraft(art,size,screen,palette,x,y,0);
    }
    free(art);
    return ok;
}

int room_launch_aircraft(uint8_t *screen,unsigned *palette,int type,int parked,unsigned frame)
{
    return aircraft_frame(screen,palette,type,parked,frame,1);
}

int room_land_aircraft(uint8_t *screen,unsigned *palette,int type,int parked,unsigned frame)
{
    return aircraft_frame(screen,palette,type,parked,frame,-1);
}

/* 13A95 and 13AA9. The four folded ORNY sprites use nonzero palette
   bases. Preserve their opaque pixels for compositing. 13A5F stores
   the first craft's pick rectangle at 472D. */
int room_park_aircraft(uint8_t *screen, unsigned *palette, int type, int count)
{
    size_t size;
    uint8_t *art=archive_load("ORNY.HSQ",&size);
    if (!art) return 0;
    int x,y;
    ornithopter_origin(type,&x,&y);
    int ok=1;
    session.aircraft_x=(uint8_t)(x+12);
    session.aircraft_y=(uint8_t)(y+8);
    memset(aircraft,0,sizeof aircraft);
    while (ok && count-- > 0 && x-81<WIDTH) {
        ok=draw_aircraft(art,size,aircraft,palette,x,y,0);
        x+=70;
        y+=10;
    }
    free(art);
    if (!ok) return 0;
    for (int i=0;i<WIDTH*HEIGHT;++i)
        if (aircraft[i]) screen[i]=aircraft[i];
    return 1;
}

/* 19285. Hit rectangles use the unscaled slot anchors in character order.
   Their left and top edges are exclusive, right and bottom inclusive. */
int room_pick(int x,int y)
{
    if (world.mode!=128 || (unsigned)x>=WIDTH || (unsigned)y>=HEIGHT) return -1;
    for (int id=0;id<23;++id) {
        int left=session.anchors[id].x, top=session.anchors[id].y;
        if (x>left && x<=left+32 && y>top && y<=top+80) return id;
    }
    return -1;
}

static int draw_actor(int actor, int command, const unsigned char *p,
                      unsigned char *screen, unsigned *palette)
{
    size_t size;
    unsigned char *people = archive_load("PERS.HSQ",&size);
    int x = p[0] + ((command & 512) >> 1);
    int y = p[1], id=actor;
    /* 19123. A troop's first byte picks one of three Fremen bodies. */
    if (actor >= 14) {
        if (actor>=15 && actor<23)
            session.chief_slot=(uint8_t)(actor-15);
        int troop = actor == 14 ? session.fremen : actor<23 ? session.chiefs[session.chief_slot] : 0;
        if (troop_at(troop) != NULL && (actor == 14 || world.stage != 200))
            actor = 14 + troop_at(troop)->id % 3;
        else if (actor >= 15)
            actor = 15;
    }
    if (actor == 4 && world.stage >= 0x15 && world.stage < 0x20) {
        actor = 17;
        y += 53;
    }
    if (actor == 12 && (world.actors[12].flags & 16))
        actor = 18;
    int ok = sprite_draw_ex(people,size,2*actor,screen,palette,x,y,command,0)
          && sprite_draw_ex(people,size,2*actor+1,screen,palette,x,y,command,0);
    if (ok && (unsigned)id<23) {
        session.anchors[id].x=(uint16_t)x;
        session.anchors[id].y=p[1];
    }
    free(people);
    return ok;
}

/* 13D83 and 13DF4. Prefer the rotated slot, then the first free one. */
void room_place_actors(int actor, int slots, uint8_t *cast)
{
    if (!cast || slots<=0 || slots>255) return;
    memset(cast, 255, slots);
    if (actor == -1 || actor == ROOM_BACKDROP)
        return;
    if (actor >= 0) {
        cast[actor % slots] = (uint8_t)actor;
        return;
    }
    /* 13D95. Scripted scenes supply the actors in SAL slot order. */
    unsigned list = session.cast_list;
    if (session.scripted_scene && list>=SCENES_START && list<SCENES_END) {
        const uint8_t *p = story_scenes + (list-SCENES_START);
        int count = *p++;
        /* 13DA6 copies the cast into a 23-byte roster. A SAL
           object list may consume only its first few entries. */
        if (count<=23 && list+count<SCENES_END)
            memcpy(cast,p,count<slots ? count : slots);
        return;
    }
    /* The last roster can survive a relocation until the next redraw. */
    unsigned mask = world.present ^ world.followers;
    int extra = session.chief_count > 1 && session.chief_count <= 8 ? session.chief_count - 1 : 0;
    if (extra)
        mask |= ((1u << extra) - 1) << 16;
    for (int id = 0; id < 16 + extra; ++id) {
        if (!(mask & (1u << id))) continue;
        int slot = (id + (world.actor_slot_rotation & 15)) % slots;
        if (cast[slot] != 255) {
            slot = 0;
            while (slot < slots && cast[slot] != 255)
                ++slot;
            if (slot == slots) break;
        }
        cast[slot] = (uint8_t)id;
    }
}

/* 13B59. Object 1 consumes a character slot in descending order. */
static int draw_objects(int actor, const unsigned char *p, const unsigned char *end,
                        const unsigned char *tiles, size_t size,
                        unsigned char *screen, unsigned int *palette)
{
    if (p == end)
        return 0;
    if (actor!=ROOM_BACKDROP) room_clear_hits();
    int slots = *p++;
    uint8_t cast[255];
    room_place_actors(actor, slots, cast);
    while (end - p >= 2) {
        int command = word_at(p);
        p += 2;
        if (command == 0xffff)
            return 1;
        if ((command & 0xff00) == 0xc000) {
            if (end - p < 8)
                return 0;
            draw_line(screen, p, command & 255);
            p += 8;
        } else if (command & 0x8000) {
            p = room_polygon(screen, command, p, end);
            if (!p)
                return 0;
        } else {
            int sprite = (command & 511) - 1;
            if (end - p < 3)
                return 0;
            if (!sprite && slots > 0 && cast[--slots] != 255) {
                if (!draw_actor(cast[slots],command,p,screen,palette))
                    return 0;
                /* 13D7F reselects the room sheet even after the last
                   figure. SIET1 restores registers 225 through 232. */
                if (size<2 || word_at(tiles)<2 || (size_t)word_at(tiles)>size ||
                    !vga_load_palette(tiles+2,tiles+word_at(tiles),palette))
                    return 0;
            }
            if (sprite && !sprite_draw_ex(tiles, size, sprite, screen, palette,
                                          p[0] + ((command & 512) >> 1), p[1],
                                          command, p[2]))
                return 0;
            p += 3;
        }
    }
    return 0;
}

/* 139EC. The sietch balcony is the only view using SKY instead of SKYDN. */
int room_desert_sky(void)
{
    return world.mode!=128 || world.type!=16 || world.room!=5;
}

/* 1391D and DNVGA 09D7. Interpolate in six-bit DAC units. */
void room_fade_sky(unsigned *colors,const unsigned *target,int desert,int include_tail,unsigned remaining)
{
    if (!remaining) return;
    int start=desert ? 73 : 128;
    int count=desert ? 151 : 80;
    for (int n=0;n<count+(include_tail ? 16 : 0);++n) {
        int i=n<count ? start+n : 240+n-count;
        unsigned rgb=0;
        for (int shift=0;shift<24;shift+=8) {
            int from=(colors[i]>>(shift+2))&63;
            int to=(target[i]>>(shift+2))&63;
            unsigned v=from+(to-from)/(int)remaining;
            rgb|=((v<<2)|(v>>4))<<shift;
        }
        colors[i]=rgb;
    }
}

/* 13971 / 1398C. Eight sky tiles precede the banks of DAC registers. */
int room_sky(unsigned int *palette, int bank, int desert)
{
    size_t length, offset;
    if (bank < 8 || bank > 40) return 0;
    unsigned char *sky = archive_load(desert ? "SKYDN.HSQ" : "SKY.HSQ", &length);
    int ok = 0;
    int start = desert ? 73 : 128;
    int stored = desert ? 167 : 95;
    int count = desert ? 151 : 80;
    if (!sky)
        return 0;
    if (length >= (size_t)(4 + 2 * bank) && word_at(sky) == 2) {
        offset = 2 + word_at(sky + 2 + bank * 2);
        if (offset + 6 + 3 * stored <= length &&
            sky[offset + 4] == start && sky[offset + 5] == stored) {
            /* 1398C programs two separate DAC ranges. SKY's final
               triple crosses the bank boundary. Pad at EOF. */
            for (int i = 0; i < count + (ui.opening ? 0 : 16); ++i) {
                int slot = i < count ? start + i : 240 + i - count;
                size_t pos = offset + 6 + 3 * i;
                if (pos + 3 > length) {
                    palette[slot] = 0;
                    continue;
                }
                const unsigned char *rgb = sky + pos;
                unsigned int c = ((unsigned)rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
                palette[slot] = (c << 2) | ((c >> 4) & 0x030303);
            }
            ok = 1;
        }
    }
    free(sky);
    return ok;
}

int room_draw(int index, int actor, unsigned char *screen, unsigned int *palette)
{
    static const char *const sets[] = {
        "POR.HSQ", "POR.HSQ", "POR.HSQ", "POR.HSQ", "PROUGE.HSQ",
        "COMM.HSQ", "COMM.HSQ", "COMM.HSQ", "EQUI.HSQ", "EQUI.HSQ",
        "BALCON.HSQ", NULL, /* room 11 contains actor positions only */
        "CORR.HSQ", "CORR.HSQ", "SERRE.HSQ"
    };
    if (!screen || !palette || index < 0 || index >= 15 || !sets[index] ||
        actor < -2 || actor >= 16)
        return 0;
    if (index == 10 && !room_sky(palette, 9, 1))
        return 0;
    memset(screen, 0, WIDTH * HEIGHT);
    return room_draw_sal("PALACE.SAL", sets[index], index, actor, screen, palette);
}

int room_draw_sal(const char *layout, const char *sheet, int index, int actor,
                  unsigned char *screen, unsigned *palette)
{
    size_t length, size, start, end;
    int ok = 0;
    unsigned char *rooms = archive_load(layout, &length);
    if (!rooms)
        return 0;
    size_t table = length >= 2 ? word_at(rooms) : 0;
    if (index >= 0 && (size_t)index < table / 2 && table <= length) {
        start = word_at(rooms + index * 2);
        end = (size_t)index + 1 < table / 2 ? (size_t)word_at(rooms + index * 2 + 2) : length;
        if (start >= table && start < end && end <= length) {
            unsigned char *tiles = archive_load(sheet, &size);
            if (tiles) {
                ok = draw_objects(actor, rooms + start, rooms + end, tiles, size,
                                  screen, palette);
                free(tiles);
            }
        }
    }
    free(rooms);
    return ok;
}

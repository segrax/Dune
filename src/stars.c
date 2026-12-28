#include "stars.h"
#include "panel.h"
#include "archive.h"
#include "console.h"
#include "effects.h"
#include "hud.h"
#include "sprite.h"
#include "transition.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>

static unsigned word(const uint8_t *p)
{
    return p[0]+256u*p[1];
}

/* 1C343. The centering mask is wider than the driver pixel count. */
static int centered(const uint8_t *sheet,size_t size,unsigned id,
                    uint8_t *page,unsigned *pal,int x,int y)
{
    if (size<2) return 0;
    size_t table=word(sheet);
    if (table+id*2+2>size) return 0;
    size_t at=table+word(sheet+table+2*id);
    if (at+6>size) return 0;
    PanelBounds clip;
    reset_sprite_clip(&clip); /* 10A4A */
    return sprite_draw_clipped(sheet,size,id,page,pal,x-(word(sheet+at)&0xfff)/2,
                               y-sheet[at+2]/2,clip.left,clip.top,clip.right,clip.bottom);
}

/* 10A44 is shared by the opening slides and Duncan's shipment. */
int stars_draw(uint8_t *page,unsigned *pal,int t,int craft)
{
    if (t<0 || t>32 || craft>=30) return 0;
    size_t size;
    uint8_t *sheet=archive_load("STARS.HSQ",&size);
    if (!sheet) return 0;
    int x=-t*t/2;
    int ok=sprite_draw(sheet,size,0,page,pal,x,0) &&
           sprite_draw(sheet,size,1,page,pal,x+304,0) &&
           sprite_draw(sheet,size,2,page,pal,x+608,0) &&
           centered(sheet,size,36,page,pal,x*4+69,78) &&
           centered(sheet,size,37+t/4,page,pal,t<=20 ? t*4+242 : x*2+994,103) &&
           centered(sheet,size,3+t,page,pal,128-x/16,79);
    if (ok && craft>=0) {
        const SpritePlacement *p=&shipment_frames[craft];
        ok=sprite_draw(sheet,size,p->sprite,page,pal,p->x,p->y);
    }
    free(sheet);
    return ok;
}

/* 1C13E 2Ch: selecting STARS loads its colours into the DAC. */
int stars_palette(unsigned *pal)
{
    size_t size;
    uint8_t *sheet=archive_load("STARS.HSQ",&size);
    if (!sheet) return 0;
    int ok=size>=2 && word(sheet)<=size && vga_load_palette(sheet+2,sheet+word(sheet),pal);
    free(sheet);
    return ok;
}

/* 12608 through 12675. The untimed sentinel at 1666h restores
   the unobstructed sky immediately before the first pan frame. */
int shipment_frame(unsigned ticks,uint8_t *page,unsigned *pal)
{
    int t, craft=-1, phase=SHIP_PAN;
    if (ticks<24*12) t=23-ticks/12;
    else if ((ticks-=24*12)<200) {
        t=0;
        phase=SHIP_NARRATION;
    } else if ((ticks-=200)<30*12) {
        t=0;
        craft=ticks/12;
        /* 12653 releases the loop after drawing the record at 161E,
           index 18 in the six-byte table at 15B2. */
        phase=ticks<19*12 ? SHIP_LAUNCH : SHIP_COAST;
    } else if ((ticks-=30*12)<25*12) t=1+ticks/12;
    else return SHIP_COMPLETE;
    memset(page,0,320*152);
    return stars_draw(page,pal,t,craft) ? phase : -1;
}

typedef struct {
    uint8_t page[64000];
    unsigned palette[256];
} Shot;

enum ShotPhase {
    PREPARE, CONNECT, OPEN_DISPLAY, DISPLAY_HOLD, TO_SPACE, PAN_IN,
    NARRATE, LAUNCH, PAN_OUT, FROM_SPACE, CLOSE_DISPLAY, DISCONNECT, FINISHED
};

/* The front and back pages have to survive between timer callbacks.
   A late timer may cross several animation frames or sound cues. */
static struct {
    Shot front, back, room;
    enum ShotPhase phase;
    unsigned frame, remaining, effect, panel;
} shipment;

void shipment_return_room(const uint8_t *room, const unsigned *colors)
{
    memcpy(shipment.room.page,room,sizeof shipment.room.page);
    memcpy(shipment.room.palette,colors,sizeof shipment.room.palette);
}

int shipment_begin(const uint8_t *room, const unsigned *colors)
{
    if (!room || !colors) return 0;
    shipment_return_room(room,colors);
    shipment.back=shipment.room;
    shipment.panel=world.panel_frame;
    shipment.phase=PREPARE;
    shipment.frame=shipment.remaining=shipment.effect=0;
    return console_draw(shipment.back.page,shipment.back.palette) &&
           console_indicator(shipment.back.page,shipment.back.palette,2);
}

/* 12555 is used for both the incoming and outgoing link. */
static int display(void (*cue)(unsigned))
{
    size_t size;
    uint8_t *stars=archive_load("STARS.HSQ",&size);
    if (!stars) return 0;
    if (cue) cue(EFFECT_CONNECT);
    int ok=sprite_draw(stars,size,27,shipment.back.page,shipment.back.palette,140,39);
    free(stars);
    return ok;
}

/* 125DD..126A9. A shot is timed from the instant its first frame
   is drawn. The transition passes sample the two unmodified pages. */
static int draw_shot(void (*cue)(unsigned))
{
    Shot *back=&shipment.back;
    unsigned frame=shipment.frame;
    shipment.effect=0;
    switch (shipment.phase) {
    case PREPARE:
        return console_signal(back->page,back->palette,frame);
    case CONNECT:
        if (!frame && !console_indicator(back->page,back->palette,1)) return 0;
        return console_connect(back->page,back->palette,frame);
    case OPEN_DISPLAY:
        shipment.front=*back;
        if (!display(cue)) return 0;
        /* 125EC presents the STARS palette before the first scatter. */
        memcpy(shipment.front.palette,back->palette,sizeof back->palette);
        shipment.effect=8;
        return 1;
    case DISPLAY_HOLD:
        return 1;
    case TO_SPACE:
        shipment.front=*back;
        shipment.effect=6;
        memset(back->page,0,320*152);
        return stars_draw(back->page,back->palette,24,-1) &&
               hud_panel_animation(back->page,shipment.panel);
    case PAN_IN:
    case PAN_OUT: {
        int t=shipment.phase==PAN_IN ? 23-(int)frame : 1+(int)frame;
        memset(back->page,0,320*152);
        return stars_draw(back->page,back->palette,t,-1) &&
               hud_panel_animation(back->page,shipment.panel);
    }
    case NARRATE:
        if (cue) cue(SHIP_VOICE);
        return 1;
    case LAUNCH: {
        if (!frame) shipment.front=*back;
        if (!frame && cue) cue(EFFECT_SHIPMENT);
        if (frame==19 && cue) cue(SHIP_RELEASE);
        /* 126AC restores the saved sky under the previous sprite. */
        *back=shipment.front;
        const SpritePlacement *craft=&shipment_frames[frame];
        size_t size;
        uint8_t *stars=archive_load("STARS.HSQ",&size);
        if (!stars) return 0;
        int ok=sprite_draw(stars,size,craft->sprite,back->page,back->palette,craft->x,craft->y);
        free(stars);
        return ok;
    }
    case FROM_SPACE:
        shipment.front=*back;
        *back=shipment.room;
        shipment.effect=6;
        return display(cue);
    case CLOSE_DISPLAY:
        shipment.front=*back;
        *back=shipment.room;
        shipment.effect=8;
        return hud_panel_animation(back->page,shipment.panel);
    case DISCONNECT:
        if (!frame && cue) cue(EFFECT_DISCONNECT);
        return console_disconnect(back->page,back->palette,frame);
    case FINISHED:
        return console_draw(back->page,back->palette);
    }
    return 0;
}

int shipment_advance(unsigned ticks, int input, int speaking, uint8_t *out,
                     unsigned *palette, void (*cue)(unsigned))
{
    static const struct { unsigned frames, ticks; } timing[] = {
        {CONSOLE_SIGNAL_FRAMES,CONSOLE_FRAME_TICKS},
        {CONSOLE_CONNECT_FRAMES,CONSOLE_FRAME_TICKS},
        {1,FAST_SCATTER_MS/5}, {1,100}, {1,MOSAIC_MS/5},
        {24,12}, {1,200}, {30,12}, {25,12},
        {1,MOSAIC_MS/5}, {1,FAST_SCATTER_MS/5},
        {CONSOLE_DISCONNECT_FRAMES,CONSOLE_FRAME_TICKS}
    };
    if (!out || !palette) return -1;
    while (shipment.phase!=FINISHED) {
        enum ShotPhase phase=shipment.phase;
        if (!shipment.remaining) {
            if (!draw_shot(cue)) return -1;
            shipment.remaining=timing[phase].ticks;
        }
        if (input && (phase==DISPLAY_HOLD || phase==NARRATE))
            shipment.remaining=0;
        input=0;
        if (ticks<shipment.remaining) {
            shipment.remaining-=ticks;
            break;
        }
        ticks-=shipment.remaining;
        /* 12814 and 12633 wait for audio even when the hold was skipped. */
        if (speaking && (phase==NARRATE ||
                         (phase==PREPARE && shipment.frame+1==CONSOLE_SIGNAL_FRAMES))) {
            shipment.remaining=1;
            break;
        }
        shipment.remaining=0;
        if (++shipment.frame==timing[phase].frames) {
            shipment.frame=0;
            ++shipment.phase;
            if (shipment.phase==FINISHED && !draw_shot(cue)) return -1;
        }
    }
    memcpy(out,shipment.back.page,sizeof shipment.back.page);
    memcpy(palette,shipment.back.palette,sizeof shipment.back.palette);
    if (shipment.effect) {
        unsigned age=timing[shipment.phase].ticks-shipment.remaining;
        transition_draw(shipment.effect,age*5,0,shipment.front.page,
                        shipment.front.palette,out,palette);
    }
    return shipment.phase!=FINISHED;
}

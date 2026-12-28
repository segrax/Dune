#include "pointer.h"
#include "world.h"
#include <stdlib.h>

struct PointerSearch {
    int x,y,dx,dy;
    int best,tx,ty;
};

/* 1E16F..1E1CF. Diagonal keys minimise distance from the diagonal
   itself. A tie keeps the earlier item in the DOS scan order. */
void pointer_point(PointerSearch *s,int x,int y)
{
    int along=x-s->x,across=y-s->y,score;
    if (s->dx && s->dy) {
        along*=s->dx;
        across*=s->dy;
        if (along<6 || across<6) return;
        score=abs(along-across);
    } else {
        if (!s->dx) {
            across=along;
            along=(y-s->y)*s->dy;
        } else along*=s->dx;
        if (along<6 || abs(across)>=50) return;
        score=along+2*abs(across);
    }
    if (score>=s->best) return;
    s->best=score;
    s->tx=x;
    s->ty=y;
}

/* 1D6FE and 1E159. Exclude the current rectangle using open bounds.
   Its target lies one quarter of its height above the bottom. */
void pointer_rectangle(PointerSearch *s,int left,int top,int right,int bottom)
{
    if (s->x>left && s->x<right && s->y>top && s->y<bottom) return;
    pointer_point(s,(left+right)/2,bottom-(bottom-top)/4);
}

static void control(PointerSearch *s,const PanelControl *item)
{
    const PanelBounds *r=&item->bounds;
    if (item->flags&128) pointer_rectangle(s,r->left,r->top,r->right,r->bottom);
}

/* 1DFC1..1E11C after 1DFF5. 1DFFD walks the 24 controls of DS:1AE4
   with flag 80h; 1E068 the ten option positions of DS:28E9 while the
   active menu is 201A; with 46EB (VIEW) up, 1E0A2 the moving sprites of
   3CBE (bit 7) and 1E0DB the marker list A5C0, then 1E11C the eight
   bearings of DS:2462 for the picker (bit 0) while 4749 holds the
   player marker. The port keeps A5C0 as map.c's markers on the map
   and flight.c's in the picker. */
int pointer_target(int x,int y,int dx,int dy,int options,int view,int bearings,
                   int *tx,int *ty)
{
    static const uint8_t mixer_y[]={44,51,58,65,72,79,86,114,121,128};
    static const uint8_t compass[][2]={
        {127,57},{160,49},{193,57},{120,89},{200,89},{127,121},{160,129},{193,121}
    };
    if (!dx && !dy) return 0;                   /* 1DFE0 */
    PointerSearch s={x,y,dx,dy,0x8000,0,0};
    for (int i=0;i<24;++i) control(&s,&ui.panel_items[i]); /* 1DFFD */
    if (options)                                /* 1E068 */
        for (int i=0;i<10;++i) pointer_point(&s,190,mixer_y[i]);
    int shown=0;
    if (view&1) shown=flight_pointer_targets(&s); /* 1E0DB */
    else if (view) map_pointer_targets(&s,view&128); /* 1E0A2, 1E0DB */
    if ((view&1) && shown && bearings)          /* 1E11C */
        for (int i=0;i<8;++i) pointer_point(&s,compass[i][0],compass[i][1]);
    if (s.best==0x8000) return 0;               /* 1E03D */
    *tx=s.tx;
    *ty=s.ty;
    return 1;
}

/* 1E243. The fractional remainder is unsigned even on a reversal. */
static int scale_delta(int velocity,int ticks,uint8_t *carry)
{
    int amount=abs(velocity)*ticks+*carry;
    *carry=(uint8_t)(amount&7);
    return velocity<0 ? -(amount>>3) : amount>>3;
}

static int clamp(int x,int limit)
{
    return x<0 ? 0 : x>limit ? limit : x;
}

/* 1DF97 and 1E1D1. Acceleration tracks requested movement even
   when 1DAAF clamps the displayed coordinate at the viewport edge. */
void pointer_move(PointerMotion *m,int dx,int dy,unsigned tick,int *x,int *y)
{
    if (!dx && !dy) {
        m->horizontal=m->vertical=0;
        m->carry_x=m->carry_y=0;
        return;
    }
    int h=abs(m->horizontal);
    /* 1E1F7 tests the sign flag left by OR BL,BL, not the loaded AX. */
    uint16_t v=(uint16_t)(dy<0 ? -m->vertical : m->vertical);
    dx*=1<<((h>=4)+(h>=12)+(h>=36));
    dy*=1<<((v>=3)+(v>=10)+(v>=28));
    int ticks=(uint8_t)(tick-m->tick);
    m->tick=(uint8_t)tick;
    if (ticks>8) ticks=8;
    dx=scale_delta(dx,ticks,&m->carry_x);
    dy=scale_delta(dy,ticks,&m->carry_y);
    m->horizontal=(int16_t)(m->horizontal+dx);
    m->vertical=(int16_t)(m->vertical+dy);
    *x=clamp(*x+dx,319);
    *y=clamp(*y+dy,199);
}

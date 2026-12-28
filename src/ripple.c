#include "ripple.h"
#include "timegame.h"
#include "state.h"
#include <string.h>

/* DNVGA 276C. The back page is the still reflection. */
static uint8_t still[320*200], *front;
static unsigned events;
static int radius;

typedef struct {
    int x,y;
    unsigned quadrant;
    int erase;
} Ring;

/* 29D4 alternates quadrants on successive steps. 2823 and 2887 halve
   the distance above the horizon and leave foreground pixels alone. */
static void point(Ring *ring)
{
    unsigned q=++ring->quadrant & 3;
    int x=176 + ((q&1) ? ring->x : -ring->x);
    int y=91 + ((q&2) ? -ring->y/2 : ring->y);
    if ((unsigned)x>=320 || y<71 || y>=149) return;
    int pos=320*y+x;
    if (ring->erase) {
        for (int row=0;row<4;++row,pos+=320)
            for (int i=pos;i<pos+4;++i)
                if (front[i]&128) front[i]=still[i];
        return;
    }
    if (still[pos]>=240) return;
    for (int row=0;row<4;++row)
        for (int col=0;col<4;++col)
            if (!(front[pos+320*row+col]&128)) return;
    for (int row=0;row<4;++row)
        memset(front+pos+320*row,still[pos],4);
}

/* 28EC. The radii always have ratio 8:1. All terms in the original
   fixed-point error calculation are exact multiples of 256. */
static void ellipse(int r,int erase)
{
    Ring ring={r,0,0,erase};
    int error=2*r+2, dx=2*r-2, dy=64;
    for (;;) {
        point(&ring);
        error-=dy;
        if (error<0) {
            --ring.x;
            error+=dx;
            dx-=2;
            if (error<0) break;
        }
        dy+=128;
        ++ring.y;
    }
    dy+=128;
    do {
        point(&ring);
        --ring.x;
        error+=dx;
        if (error>=0) {
            ++ring.y;
            error-=dy;
            dy+=128;
        }
        dx-=2;
    } while (dx>=0);
    point(&ring);
}

/* 1C0B6 checks the updated radius before requesting effect 4. */
static void advance(void)
{
    if (radius>8) ellipse(radius-8,1);
    ellipse(radius,0);
    radius+=8;
    if (radius>=530) radius=8;
    events|=RIPPLE_CHANGED;
    if (radius==24) events|=RIPPLE_SOUND;
}

/* 139E6 */
void ripple_stop(void)
{
    remove_timed_callback(TIMED_POOL_RIPPLE);
    front=NULL;
    events=0;
}

int ripple_start(uint8_t *page)
{
    ripple_stop();
    /* A new timer list starts here. The preceding panel animation
       used IRQ waits without callback dispatch. */
    if (!runtime.callbacks.count) runtime.callbacks.last_tick=(uint16_t)runtime.ticks;
    if (!page || !add_timed_callback(12,TIMED_POOL_RIPPLE,advance)) return 0;
    front=page;
    memcpy(still,page,sizeof still);
    radius=8;
    return 1;
}

unsigned ripple_events(void)
{
    unsigned result=events;
    events=0;
    return result;
}

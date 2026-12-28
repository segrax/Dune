#include "zoom.h"
#include "state.h"
#include <stddef.h>

/* 1C868 reads the two idle strips or Chani's opening strip. A
   negative byte holds the preceding view for another 300 ticks. */
static const uint8_t *zoom_strip(int sequence,unsigned *length)
{
    switch (sequence) {
    case ZOOM_LONG: *length=sizeof zoom_long; return zoom_long;
    case ZOOM_SHORT: *length=sizeof zoom_short; return zoom_short;
    case ZOOM_CHANI: *length=sizeof zoom_chani; return zoom_chani;
    default: *length=0; return NULL;
    }
}

static unsigned duration(uint8_t code)
{
    return (code&128 ? 300 : 6)*5;
}

unsigned zoom_duration(int sequence)
{
    unsigned length,total=0;
    const uint8_t *strip=zoom_strip(sequence,&length);
    for (unsigned i=0;i<length && strip[i];++i)
        total+=duration(strip[i]);
    return total;
}

/* 1C8C1, DNVGA 3914. Horizontal expansion repeats the first
   column of each source group, vertical expansion the last row. */
static int expand(uint8_t *screen,const uint8_t *source,unsigned actor,
                  unsigned scale,unsigned first,unsigned end)
{
    static const uint8_t step[]={7,3,2,1,1,1,1}, span[]={8,4,3,2,3,4,8};
    unsigned index=scale-1;
    int x=zoom_center[actor].x-zoom_half[index].x;
    int y=zoom_center[actor].y-zoom_half[index].y;
    if (x<0) x=0;
    if (y<0) y=0;
    unsigned n=step[index], d=span[index];
    if (x+319*n/d>=320 || y+(end*n-1)/d>=200) return 0;
    for (unsigned row=first;row<end;++row) {
        const uint8_t *line=source+320*(y+(row*n+n-1)/d)+x;
        for (unsigned col=0;col<320;++col)
            screen[row*320+col]=line[col*n/d];
    }
    return 1;
}

int zoom_draw(uint8_t *screen,const uint8_t *source,unsigned appearance,
              int sequence,unsigned elapsed_ms)
{
    if (!screen || !source || appearance>=17 ||
        !(zoom_center[appearance].x || zoom_center[appearance].y)) return 0;
    unsigned length,scale=0;
    const uint8_t *strip=zoom_strip(sequence,&length);
    for (unsigned i=0;i<length && strip[i];++i) {
        uint8_t code=strip[i];
        if (!(code&128)) scale=code;
        if (elapsed_ms<duration(code)) {
            if (!scale || scale>7) return 0;
            /* BP=3 writes only 50 groups of three rows. All strips
               reach it from BP=4, even if polling skipped that frame. */
            if (scale==3 && !expand(screen,source,appearance,4,150,152)) return 0;
            return expand(screen,source,appearance,scale,0,scale==3 ? 150 : 152);
        }
        elapsed_ms-=duration(code);
    }
    return 0;
}

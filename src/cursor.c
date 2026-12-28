#include "cursor.h"

void cursor_aim(Cursor *cursor, int x, int y, unsigned tick)
{
    cursor->target_x=(int16_t)x;
    cursor->target_y=(int16_t)y;
    cursor->tick=(uint8_t)tick;
    cursor->remaining=100;
}

/* SAR rounds negative deltas down. For short intervals the low bit
   guarantees a one-pixel step even when the destination is adjacent. */
static int step(int delta, unsigned elapsed)
{
    if (!delta) return 0;
    if (elapsed>=24) return delta-(delta>>2);
    return (delta>>(elapsed<12 ? 2 : 1))|1;
}

/* 1D962. Tick subtraction wraps every 256 ticks, including on a stall. */
int cursor_step(Cursor *cursor, unsigned tick)
{
    unsigned elapsed=(uint8_t)(tick-cursor->tick);
    if (!cursor->remaining || elapsed<6) return 0;
    cursor->tick=(uint8_t)tick;
    --cursor->remaining;
    int dx=step(cursor->target_x-cursor->x,elapsed);
    int dy=step(cursor->target_y-cursor->y,elapsed);
    if (!dx && !dy) {
        cursor->remaining=0;
        return 0;
    }
    cursor->x+=dx;
    cursor->y+=dy;
    if (cursor->x<0) cursor->x=0;
    if (cursor->x>319) cursor->x=319;
    if (cursor->y<0) cursor->y=0;
    if (cursor->y>199) cursor->y=199;
    return 1;
}

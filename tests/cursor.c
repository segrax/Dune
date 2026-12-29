#include "cursor.h"
#include "dispatch.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    (void)argv;
    for (unsigned i=0;i<256;++i) {
        Cursor c={0};
        c.x=i;
        c.y=i%200;
        cursor_aim(&c,319-c.x,199-c.y,251);
        runtime.glide=c;
        runtime.pointer_x=(int16_t)c.x;
        runtime.pointer_y=(int16_t)c.y;
        for (unsigned j=0;j<32;++j) {
            unsigned tick=251+i+j*7;
            int moved=cursor_step(&c,tick);
            /* Run the 1D854 branch as well as the standalone interpolation.
               A held button is cleared at 1D9CA on a movement only. */
            runtime.ticks=tick;
            runtime.buttons=0x0101;
            set_pointer_input(c.x,c.y,1);
            int dx,dy;
            uint8_t change=sample_event_input(&dx,&dy);
            if (runtime.pointer_x!=c.x || runtime.pointer_y!=c.y ||
                runtime.glide.remaining!=c.remaining || runtime.glide.tick!=c.tick ||
                change!=(moved ? 4 : 1)) return 1;
            if (argc>1)
                printf("%u %u %d %d %u %u %d\n",i,tick,c.x,c.y,c.tick,c.remaining,moved);
        }
        if (c.x!=c.target_x || c.y!=c.target_y || c.remaining) return 1;
    }
    return 0;
}

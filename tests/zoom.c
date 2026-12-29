#include "archive.h"
#include "init.h"
#include "state.h"
#include "zoom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t source[64000],screen[64000];

static int sample(int trace,int sequence,unsigned actor)
{
    unsigned length=zoom_duration(sequence);
    int enabled=actor<17 && (zoom_center[actor].x || zoom_center[actor].y);
    for (unsigned t=0;t<=length;++t) {
        /* Check both sides of each frame change and the initial hold. */
        if (t%30 && t%30!=29) continue;
        if (t>30 && t<1529) continue;
        memcpy(screen,source,sizeof screen);
        int active=zoom_draw(screen,source,actor,sequence,t);
        if (active!=(enabled && t<length)) return 0;
        if (!active && memcmp(screen,source,sizeof screen)) return 0;
        if (memcmp(screen+320*152,source+320*152,320*48)) return 0;
        if (trace) {
            putchar(active);
            if (active) fwrite(screen,1,320*152,stdout);
        }
    }
    return 1;
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--dos");
#ifdef _WIN32
    if (trace && _setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    if (trace) {
        size_t size;
        uint8_t *driver=archive_load("DNVGA.HSQ",&size);
        if (!driver || size>65535) return 1;
        putchar(size&255);
        putchar((int)(size>>8));
        fwrite(driver,1,size,stdout);
        free(driver);
    }
    for (unsigned i=0;i<sizeof source;++i) source[i]=(uint8_t)(31*i+17*(i/320));
    if (zoom_duration(ZOOM_LONG)!=1590 || zoom_duration(ZOOM_SHORT)!=1560 ||
        zoom_duration(ZOOM_CHANI)!=1680) return 1;
    for (int sequence=ZOOM_LONG;sequence<=ZOOM_CHANI;++sequence)
        for (unsigned actor=0;actor<=17;++actor)
            if (!sample(trace,sequence,actor)) return 1;
    game_shutdown();
    archive_close();
    return trace && ferror(stdout);
}

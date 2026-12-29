#include "archive.h"
#include "game.h"
#include "init.h"
#include "location.h"
#include "actors.h"
#include "play.h"
#include "text.h"
#include "ripple.h"
#include "state.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    size_t size;
    uint8_t *driver=archive_load("DNVGA.HSQ",&size);
    if (!driver || size>65535) return 1;
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(driver,1,size,stdout);
    free(driver);
    for (int test=0;test<3;++test) {
        time_reset();
        ui.time_paused=1;
        if (!test) {
            int site=1;
            while (site<=70 && (world.sites[site-1].type>=32 || location_rooms(site)<4)) ++site;
            if (site>70) return 1;
            actors_relocate(4+256*world.sites[site-1].type,128+256*site);
            if (play_room()!=1) return 1;
        } else {
            for (int i=0;i<64000;++i)
                page[i]=(uint8_t)(128+(i*31+i/320)%(test==1 ? 112 : 128));
            if (test==2) for (int i=0;i<64000;i+=37) page[i]=10;
        }
        fwrite(page,1,sizeof page,stdout);
        if (test && !ripple_start(page)) return 1;
        for (int i=0;i<70;++i) {
            time_tick(11);
            if (ripple_events()) return 1;
            time_tick(1);
            putchar(ripple_events());
            fwrite(page,1,sizeof page,stdout);
        }
        if (!test) {
            actors_relocate(2+256*world.type,128+256*world.site);
            if (play_room()!=1) return 1;
        } else ripple_stop();
        time_tick(24);
        if (ripple_events()) return 1;
    }
    play_reset();
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

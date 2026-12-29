/* Emit the native bottom HUD of the map, book and globe for comparison
   with the CD panel routines at 1D792, 1D7AD, 1D7B2, 1D72B and 1D741. */
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t page[64000];
static unsigned palette[256];

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    putchar((int)(size&255));
    putchar((int)(size>>8));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    static const struct { uint16_t ticks; uint8_t companions[2], frame; } cases[]={
        {0x0000,{255,255},0}, {0x1234,{0,3},4}, {0x7ff0,{8,1},10},
        {0x2a00,{2,255},7}, {0xfff0,{5,6},1}, {0x0480,{255,4},0},
    };
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !resource("DNVGA.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN") ||
        !resource("ICONES.HSQ") || !text_language(0)) return 1;
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];++i)
        for (int layout=0;layout<3;++layout) {
            world.ticks=cases[i].ticks;
            memcpy(world.companions,cases[i].companions,2);
            world.panel_frame=cases[i].frame;
            memset(ui.companion_timer,0,sizeof ui.companion_timer);
            fwrite(&world.ticks,2,1,stdout);
            fwrite(world.companions,1,2,stdout);
            putchar(world.panel_frame);
            putchar(layout);
            memset(page,0,sizeof page);
            int ok;
            if (layout==0) ok=hud_map(page,palette);
            else if (layout==1) {
                world.book_enabled=1;
                ok=hud_draw(page,palette,10,0);
                world.book_enabled=0;
            } else ok=hud_globe(page,palette);
            if (!ok) return 1;
            fwrite(page+152*320,1,48*320,stdout);
            fwrite(ui.hud_items,sizeof(PanelControl),4,stdout);
            fwrite(&ui.active_panel,sizeof ui.active_panel,1,stdout);
        }
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

/* Emit the clock panel and its surrounding pixels from native HUD draws. */
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    put_word((unsigned)size);
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static int draw_day(unsigned day)
{
    static uint8_t page[64000];
    static unsigned palette[256];
    for (unsigned phase=0; phase<16; ++phase) {
        world.ticks=(uint16_t)(16*day+phase);
        if (!phase && !hud_draw(page,palette,15,world.room)) return 0;
        if (hud_refresh_clock(page,palette)!=1) return 0;
        put_word(world.ticks);
        for (int y=176; y<200; ++y)
            fwrite(page+320*y,1,34,stdout);
    }
    return !ferror(stdout);
}

int main(void)
{
    /* Thresholds for leading spaces, year wrap and 16-bit tick wrap. */
    static const unsigned days[]={0,8,9,98,99,258,364,365,4095};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !resource("DNVGA.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN") ||
        !resource("ICONES.HSQ")) return 1;
    for (unsigned language=0; language<7; ++language) {
        if (!text_language(language)) return 1;
        for (unsigned i=0; i<sizeof days/sizeof days[0]; ++i)
            if (!draw_day(days[i])) return 1;
    }
    /* Change just the driver clip rectangle. In the stock layout the
       two silhouettes often hide errors in top or side clipping. */
    clock_clip=(PanelBounds){10,183,26,188};
    if (!draw_day(0)) return 1;
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

#include "archive.h"
#include "hud.h"
#include "init.h"
#include "menu_motion.h"
#include "state.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 0; } } while (0)

static int trace;
static uint8_t page[64000];
static unsigned palette[256];

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    CHECK(bytes && size<=65535);
    putchar((int)size&255);
    putchar((int)size>>8);
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return 1;
}

static int sample(unsigned delay)
{
    if (delay) {
        CHECK(!menu_motion_advance(delay-1));
        CHECK(menu_motion_advance(1));
    }
    const uint8_t *view=menu_motion_frame();
    CHECK(view);
    if (trace) fwrite(view,1,48*320,stdout);
    return 1;
}

static int check(void)
{
    static const unsigned outgoing[]={1,2,0,9,163};
    static const unsigned incoming[]={20,21|COMMAND_SELECTED,22|COMMAND_DISABLED,0,0};
    CHECK(archive_open("data/DUNE.DAT") && game_init(42));
    CHECK(state_init());
    if (trace) {
        CHECK(resource("DNVGA.HSQ") && resource("DNCHAR.BIN"));
        CHECK(resource("DNCHAR2.BIN") && resource("ICONES.HSQ"));
    }
    for (unsigned lang=0;lang<7;++lang) {
        CHECK(text_language(lang));
        world.ticks=(uint16_t)(lang*299);
        CHECK(hud_draw(page,palette,15,world.room));
        hud_commands(page,outgoing);
        /* Mark each source row in one case, including blank separators. */
        if (!lang) for (int y=159;y<200;++y) page[y*320+92]=(uint8_t)y;
        if (trace) fwrite(page+320*152,1,48*320,stdout);
        menu_motion_capture(page);
        CHECK(!menu_motion_begin(page,1) && !menu_motion_frame());
        CHECK(!menu_motion_begin(page,0));
        menu_motion_capture(page);
        hud_commands(page,incoming);
        if (!lang) for (int y=159;y<200;++y) page[y*320+92]=(uint8_t)(y-128);
        if (trace) fwrite(page+320*152,1,48*320,stdout);
        CHECK(menu_motion_begin(page,0));
        CHECK(sample(0));
        CHECK(sample(MENU_SIDE_MS));
        for (int i=0;i<17;++i) CHECK(sample(MENU_PASS_MS));
        CHECK(!menu_motion_advance(MENU_SIDE_MS-1));
        CHECK(menu_motion_advance(1) && !menu_motion_frame());
        menu_motion_capture(page);
        CHECK(menu_motion_begin(page,0));
        CHECK(menu_motion_advance(MENU_MOTION_MS-1));
        CHECK(menu_motion_frame());
        CHECK(menu_motion_advance(~0u) && !menu_motion_frame());
    }
    return !ferror(stdout);
}

int main(int argc,char **argv)
{
    trace=argc==2 && !strcmp(argv[1],"--dos");
#ifdef _WIN32
    if (trace && _setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    int ok=check();
    menu_motion_cancel();
    text_close();
    game_shutdown();
    archive_close();
    return !ok;
}

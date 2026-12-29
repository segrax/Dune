#include "globe.h"
#include "archive.h"
#include "init.h"
#include "state.h"
#include "dos_fixture.h"
#include "text.h"
#include "timegame.h"
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <stdio.h>
#include <string.h>

static uint8_t page[64000], first[64000];
static unsigned palette[256];

static int resource(const char *name)
{
    size_t size;
    uint8_t *p=archive_load(name,&size);
    if (!p || size>65535) { free(p); return 0; }
    uint16_t bytes=(uint16_t)size;
    fwrite(&bytes,2,1,stdout);
    fwrite(p,1,size,stdout);
    free(p);
    return 1;
}

/* 1BE1D and 1BE57. Include days ending in 11 and 21 and column
   targets above the visible limit. */
static void write_frame(void)
{
    fwrite(page,1,sizeof page,stdout);
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
}

static int trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("DNVGA.HSQ") || !resource("FRESK.HSQ") || !resource("ICONES.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN")) return 1;
    fwrite(world_map,1,world_map_size,stdout);
    for (unsigned lang=0;lang<7;++lang) {
        char name[24];
        sprintf(name,"COMMAND%u.HSQ",lang+1);
        if (!text_language(lang) || !resource(name)) return 1;
        static const unsigned days[]={1,2,3,11,21,110,365};
        for (unsigned j=0;j<7;++j) {
            world.ticks=(uint16_t)((days[j]-1)*16);
            world.charisma=(uint8_t)(j*41);
            world.daily_production=(uint16_t)(j*19);
            world.estimated_enemy_production=(uint16_t)(j*106);
            world.spice_stockpile=(uint16_t)(400-j*31);
            world.previous_stockpile=200;
            memset(page,240,sizeof page);
            memset(palette,0,sizeof palette);
            fwrite(&world,1,sizeof world,stdout);
            if (!globe_statistics(page,palette)) return 1;
            fwrite(&world,1,sizeof world,stdout);
            write_frame();
            for (int pass=0;pass<2;++pass) {
                if (pass) {
                    ++world.ticks;
                    world.charisma/=2;
                    world.estimated_enemy_production=32;
                    world.spice_stockpile+=240;
                    fwrite(&world,1,sizeof world,stdout);
                    if (!globe_refresh_results(page)) return 1;
                    fwrite(&world,1,sizeof world,stdout);
                    write_frame();
                }
                for (int k=0;k<40;++k) {
                    if (globe_bars(page,palette,11) || globe_bars(page,palette,1)<0) return 1;
                    write_frame();
                }
            }
        }
    }
    return ferror(stdout);
}

/* 1BC64. Every point on the visible disc is a possible map centre.
   Include one complete VGA page and the full hit rectangle at seven
   further rotations, spanning the meridian seam and both poles. */
static int trace_pick(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("TABLAT.BIN") || !resource("GLOBDATA.HSQ")) return 1;
    static const struct { uint16_t lon; int lat; } views[]={
        {0,0},{1,-98},{8234,-71},{17023,-32},{32768,-1},
        {49213,1},{60122,54},{65535,98}
    };
    putchar(sizeof views/sizeof *views);
    for (unsigned i=0;i<sizeof views/sizeof *views;++i) {
        if (!globe_draw(page,palette,views[i].lon,views[i].lat)) return 1;
        fwrite(&views[i].lon,2,1,stdout);
        putchar((uint8_t)views[i].lat);
        for (int y=i ? 25 : 0;y<(i ? 134 : 200);++y)
            for (int x=i ? 96 : 0;x<(i ? 224 : 320);++x) {
                int lon,lat;
                if (!globe_point(x,y,&lon,&lat)) {
                    putchar(0);
                    continue;
                }
                if ((unsigned)lon>65535 || lat< -98 || lat>98) return 1;
                putchar(1);
                putchar(lon&255);
                putchar(lon>>8);
                putchar((uint8_t)lat);
            }
    }
    return ferror(stdout);
}

static int presented;

static void write_view(void)
{
    fwrite(page,1,320*134,stdout);
    ++presented;
}

/* The 1B98E viewport ends at y=134, above the panel animation. */
static int trace_rotation(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("DNVGA.HSQ") || !resource("TABLAT.BIN") ||
        !resource("GLOBDATA.HSQ") || !resource("FRESK.HSQ") ||
        !resource("ICONES.HSQ") || !resource("MAP.HSQ")) return 1;
    for (int i=0;i<24;++i) {
        uint16_t lon=(uint16_t)(i*12347);
        int lat=i%2 ? 32+i*2 : -32-i*2;
        world.longitude=(uint16_t)(lon+((i%5)-2)*2700);
        world.mode=(uint8_t)(lat+((i%7)-3)*4);
        /* 227D: 1BAF2 returns through 1BAF1 without the flag. */
        ui.opening=(uint8_t)(i%3==2);
        fwrite(&lon,2,1,stdout);
        putchar((uint8_t)lat);
        putchar(ui.opening);
        fwrite(&world.longitude,2,1,stdout);
        putchar(world.mode);
        if (!globe_draw(page,palette,lon,lat)) return 1;
        fwrite(page,1,320*134,stdout);
        for (int step=0;step<12;++step) {
            if (step<4) {
                if (globe_tick(page,palette,109)!=0 || globe_tick(page,palette,1)!=1) return 1;
            } else if (!globe_turn(page,palette,(step/2+i)%4)) return 1;
            fwrite(page,1,320*134,stdout);
        }
        world.longitude=(uint16_t)(lon+i*7829);
        world.mode=(uint8_t)-lat;
        fwrite(&world.longitude,2,1,stdout);
        putchar(world.mode);
        /* 1BA9E runs all of its steps at once; 1B999 shows each one. */
        presented=0;
        globe_set_present(write_view);
        if (!globe_turn(page,palette,4)) return 1;
        globe_set_present(NULL);
        if (!presented || presented>=10 || globe_tick(page,palette,1)) return 1;
    }
    return ferror(stdout);
}

/* 1B8F3 presents each opening step from globe_toggle itself. */
static int opening_frames;

static void present_opening(void)
{
    if (opening_frames) {
        fwrite(page,1,320*152,stdout);
        --opening_frames;
    }
}

static int trace_slides(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!resource("DNVGA.HSQ") || !resource("FRESK.HSQ")) return 1;
    if (!globe_results(page,palette,0,40)) return 1;
    /* Use the same pre-slide results layout but the ordinary planet. */
    if (!globe_intro(page,0,40)) return 1;
    fwrite(page,1,320*152,stdout);
    if (!globe_draw(page,palette,0,40)) return 1;
    globe_set_present(present_opening);
    opening_frames=7;
    if (!globe_toggle(page,palette,1) || opening_frames) return 1;
    globe_set_present(NULL);
    {
        fwrite(page,1,320*152,stdout);
        if (!globe_toggle(page,palette,0)) return 1;
        for (int frame=0;frame<7;++frame) {
            const uint8_t *image=globe_panel_frame();
            if (!image) return 1;
            fwrite(image,1,320*152,stdout);
            if (globe_tick(page,palette,3)<0) return 1;
        }
        if (globe_panel_frame()) return 1;
    }
    return ferror(stdout);
}

int main(int argc,char **argv)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    time_reset();
    if (argc==2 && !strcmp(argv[1],"--dos")) return trace();
    if (argc==2 && !strcmp(argv[1],"--slide")) return trace_slides();
    if (argc==2 && !strcmp(argv[1],"--rotation")) return trace_rotation();
    if (argc==2 && !strcmp(argv[1],"--pick")) return trace_pick();
    int lon=world.sites[0].longitude, lat=(int8_t)(*state_address(0x104));
    int x,y;
    int ok = globe_draw(first,palette,lon,lat) &&
        globe_point(160,79,&x,&y) && x<=lon && x>lon-256 && y==lat &&
        !globe_point(0,0,&x,&y) &&
        !globe_point(96,25,&x,&y) && !globe_point(160,134,&x,&y);
    for (int i=-98; i<=98; ++i) {
        if (!globe_draw(page,palette,i*1301,i) ||
            !globe_point(160,79,&x,&y) || y!=i) ok=0;
    }
    if (!globe_draw(page,palette,lon+65536,lat) || memcmp(page,first,64000) ||
        !globe_results(page,palette,lon,lat) || !memcmp(page,first,320*152))
        ok=0;
    int count=0;
    for (int j=0; j<200; ++j)
        for (int i=0; i<320; ++i)
            if (globe_point(i,j,&x,&y)) {
                ++count;
                if (x<0 || x>65535 || y< -98 || y>98) ok=0;
            }
    printf("Globe projected pixels %d\n",count);
    globe_close();
    text_close();
    game_shutdown();
    archive_close();
    return !ok || count<10000 || globe_point(160,79,&x,&y);
}

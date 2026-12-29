/* Emit native course cases for tools/check_course.py: 15198
   travel_vector, 1B58B flight_cell with the TABLAT rows at 4948, 1407E
   get_world_position, 1409A site_on_tile, 14AC4 clear_flight_panel_lock,
   14ACA suspend_flight_view and the 149EA/14A00 flight trail.

   The probe includes travel.c and flight.c for their static routines.
   Records start with a tag byte; 0 ends the trace. */
#include "../src/travel.c"
#include "../src/flight.c"
#include "dos_image.h"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0xc0525eu;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_ds(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
}

static void vectors(void)
{
    for (int bearing=0;bearing<256;++bearing) {
        int x,y;
        travel_vector(bearing,&x,&y);
        putchar(1);
        putchar(bearing);
        put_word((unsigned)x);
        put_word((unsigned)y);
    }
}

/* C cells count from MAP.HSQ, DOS from the DCFE origin at 62FC. */
static void cells(void)
{
    putchar(2);
    for (int i=0;i<99;++i)
        for (int j=0;j<4;++j) put_word(latitude[i][j]);
    for (int i=0;i<4000;++i) {
        int x=(int)rnd(0x10000), y=(int)rnd(197)-98;
        putchar(3);
        put_word((unsigned)x);
        put_word((unsigned)y);
        put_word((unsigned)(flight_cell(x,y)-0x62fc));
    }
}

static void positions(void)
{
    for (int i=0;i<200;++i) {
        world.longitude=(uint16_t)rnd(0x10000);
        world.mode=rnd(4) ? (uint8_t)rnd(256) : 128;
        world.site=(uint8_t)rnd(256);
        world.location=(uint16_t)(0x100+28*rnd(70));
        int x=0,y=0;
        if (!get_world_position(&x,&y)) continue;
        putchar(4);
        put_ds();
        put_word((unsigned)x);
        put_word((unsigned)y);
    }
}

/* 1409A is only reached for cells with the site bit, so the cases are
   site tiles, other cells with bit 40h and an earlier FFFF end. */
static void tiles(void)
{
    Site saved[70];
    memcpy(saved,world.sites,sizeof saved);
    for (int i=0;i<40;++i) {
        memcpy(world.sites,saved,sizeof saved);
        if (rnd(3)==0) {
            Site *end=&world.sites[rnd(70)];
            end->region=end->name=255;
        }
        for (int k=rnd(4);k;--k) world.sites[rnd(70)].tile=world.sites[rnd(70)].tile;
        putchar(5);
        put_ds();
        for (int k=0;k<40;++k) {
            int cell;
            if (rnd(2)) cell=world.sites[rnd(70)].tile;
            else do cell=(int)rnd((unsigned)world_map_size); while (!(world_map[cell]&64));
            if (!(world_map[cell]&64)) continue;
            Site *site=site_on_tile(cell);
            putchar(1);
            put_word((unsigned)cell);
            put_word(site ? 0x100+28u*(unsigned)(site-world.sites) : 0);
        }
        putchar(0);
    }
    memcpy(world.sites,saved,sizeof saved);
}

static void flags(void)
{
    for (int i=0;i<64;++i) {
        world.flight_panel_lock=(uint8_t)rnd(256);
        int op=(int)rnd(2);
        putchar(6);
        put_ds();
        putchar(op);
        if (op) suspend_flight_view();
        else clear_flight_panel_lock();
        put_ds();
    }
}

/* Each step is a clear or a record of DX, BL (the mode byte). */
static void trail(void)
{
    for (int i=0;i<1500;++i) {
        int op=i==0 || rnd(100)==0 ? 0 : 1;
        unsigned flight_map=rnd(256);
        session.flight_map=(uint8_t)flight_map;
        world.longitude=(uint16_t)rnd(0x10000);
        world.mode=(uint8_t)rnd(256);
        if (world.longitude==0x800) world.longitude=0x801;
        putchar(7);
        putchar(op);
        putchar(flight_map);
        put_word(world.longitude);
        putchar(world.mode);
        if (op) record_flight_position();
        else clear_flight_trail();
        putchar(session.flight_map);
        put_word((unsigned)trail_count);
        put_word((unsigned)trail_next);
        for (int k=0;k<TRAIL;++k) {
            put_word((unsigned)track[k].x);
            put_word((unsigned)track[k].y);
        }
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    vectors();
    cells();
    positions();
    tiles();
    flags();
    trail();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

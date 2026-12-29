/* Emit native cases for tools/check_play.py: 1456C
   destination_voice_id, 14AB8 enable_flight_updates and 1DE54
   consume_escape_key. The probe includes play.c for its static routines.
   Records start with a tag byte; 0 ends the trace. */
#include "../src/play.c"
#include "state.h"
#include "archive.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x91a7e5u;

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

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    /* 1456C: no site (DI FFxx), every site, then random name bytes. */
    for (int i=0;i<=70+400;++i) {
        int site=i<=70 ? i : 1+(int)rnd(70);
        if (i>70) {
            world.sites[site-1].region=(uint8_t)rnd(256);
            world.sites[site-1].name=(uint8_t)rnd(256);
        }
        putchar(1);
        put_word(site ? 0x100+28u*(unsigned)(site-1) : 0xffff);
        if (site) {
            putchar(world.sites[site-1].region);
            putchar(world.sites[site-1].name);
        } else {
            putchar(0);
            putchar(0);
        }
        put_word(destination_voice_id(site));
    }
    for (int i=0;i<16;++i) {
        session.flight_updates=(uint8_t)rnd(256);
        putchar(2);
        putchar(session.flight_updates);
        enable_flight_updates();
        putchar(session.flight_updates);
    }
    for (int i=0;i<64;++i) {
        runtime.scan_code=(uint8_t)(rnd(2) ? 1 : rnd(256));
        runtime.escape_key=(uint8_t)rnd(256);
        putchar(3);
        putchar(runtime.scan_code);
        putchar(runtime.escape_key);
        int escape=consume_escape_key();
        putchar(runtime.scan_code);
        putchar(runtime.escape_key);
        putchar(escape);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

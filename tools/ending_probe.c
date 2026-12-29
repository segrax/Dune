/* Emit the native ending 114C9 for check_ending.py.

   The probe includes finale.c for play_ending. It writes DNVGA.HSQ and
   every HSQ resource up to 145, the world words the pair reads and the
   starting page and 6-bit palette. play_ending then runs with no input.
   At each 1E353 step of 11566 ('S') and at the 1E387 wait after the
   roll ('R') it writes the page and the palette; then the result and
   the same at the end ('F'). */
#include "../src/play.h"
static int probe_step(void (*bp)(void),unsigned ticks);
static void probe_wait(unsigned ticks);
#define call_with_minimum_delay probe_step
#define wait_ticks probe_wait
#include "../src/finale.c"
#undef call_with_minimum_delay
#undef wait_ticks
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned steps;

static void put_state(int tag)
{
    putchar(tag);
    fwrite(page,1,64000,stdout);
    for (unsigned i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((int)((palette[i]>>shift)&63));
}

static int probe_step(void (*bp)(void),unsigned ticks)
{
    ++steps;
    put_state('S');
    return call_with_minimum_delay(bp,ticks);
}

static void probe_wait(unsigned ticks)
{
    put_state('R');
    wait_ticks(ticks);
}

static int put_resource(unsigned char *data,size_t n)
{
    uint32_t length=(uint32_t)n;
    int ok=data && fwrite(&length,4,1,stdout)==1 && fwrite(data,1,n,stdout)==n;
    free(data);
    return ok;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    size_t n;
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init()) return 1;
    time_reset();
    unsigned char *driver=archive_load("DNVGA.HSQ",&n);
    if (!put_resource(driver,n)) return 1;
    for (unsigned id=0;id<146;++id) {
        const char *name=resource_name(id);
        size_t length=name ? strlen(name) : 0;
        if (length<4 || strcmp(name+length-4,".HSQ")) continue;
        unsigned char *data=archive_load(name,&n);
        if (!data || n>0x40000) { free(data); continue; }
        putchar((int)id);
        if (!put_resource(data,n)) return 1;
    }
    putchar(255);
    world.stage=200;
    uint16_t words[3]={(uint16_t)world.ticks,(uint16_t)world.followers,world.desert_exposure};
    fwrite(words,2,3,stdout);
    /* A court page and palette for 114DA to darken. */
    for (unsigned i=0;i<64000;++i) page[i]=(uint8_t)(i*7/320+i%320);
    for (unsigned i=0;i<256;++i) {
        unsigned r=i&63, g=(i*5)&63, b=(i*11+7)&63;
        palette[i]=(r<<2|r>>4)<<16|(g<<2|g>>4)<<8|(b<<2|b>>4);
    }
    put_state('I');
    int status=play_ending();
    putchar(status==1);
    put_state('F');
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0 || steps!=0x28+0x30+0x20;
}

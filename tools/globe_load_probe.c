/* Emit native records of 1B8A7 load_globe_data (globe.c) for
   tools/check_globe_load.py. The probe includes globe.c for its
   statics. archive_load is the disk callee: each name it reads is
   logged. The stream starts with TABLAT (the latitude table) and the
   GLOBDATA the first call read. Each case is a longitude and a latitude
   away from the equator, as 197C/197E hold them, then the loads, the
   result, the 99 meridian centres and the tilt. */
#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char loads[4][16];
static unsigned load_count;
static unsigned char *globdata;
static size_t globdata_size;

static unsigned char *probe_archive_load(const char *name,size_t *size)
{
    if (load_count<4) {
        strncpy(loads[load_count],name,15);
        loads[load_count][15]=0;
    }
    ++load_count;
    unsigned char *data=archive_load(name,size);
    if (data && !strcmp(name,"GLOBDATA.HSQ") && !globdata) {
        globdata=malloc(*size);
        if (globdata) memcpy(globdata,data,*size);
        globdata_size=*size;
    }
    return data;
}

#define archive_load probe_archive_load
#include "../src/globe.c"
#undef archive_load
#include "init.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x1b8a7u;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

static void put16(unsigned value)
{
    uint16_t v=(uint16_t)value;
    fwrite(&v,2,1,stdout);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    enum { CASES=400 };
    for (int i=0; i<99; ++i)
        for (int j=0; j<4; ++j) put16(latitude[i][j]);
    for (int c=0; c<CASES; ++c) {
        int lon=c==0 ? 0 : c==1 ? 65535 : (int)rnd(65536);
        int lat=32+(int)rnd(67);
        if (rnd(2)) lat=-lat;
        load_count=0;
        int ok=load_globe_data(lon,lat);
        if (c==0) {
            if (!globdata) return 1;
            put16((unsigned)globdata_size);
            fwrite(globdata,1,globdata_size,stdout);
        }
        put16((unsigned)lon);
        put16((unsigned)lat);
        put16(load_count);
        for (unsigned i=0; i<load_count && i<4; ++i) fwrite(loads[i],1,16,stdout);
        put16((unsigned)ok);
        for (int i=0; i<99; ++i) put16((unsigned)centre[i]);
        put16((unsigned)ui.globe_tilt);
    }
    globe_close();
    free(globdata);
    game_shutdown();
    archive_close();
    return 0;
}

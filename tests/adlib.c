#include "adlib.h"
#include "archive.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned writes, active, keys;
static uint32_t ticks, checksum;
static int invalid;

static void opl(unsigned reg,unsigned value)
{
    if (reg>255 || value>255) invalid=1;
    if (reg>=0xb0 && reg<=0xb8) {
        unsigned bit=1u<<(reg-0xb0);
        if (value&32) {
            active|=bit;
            ++keys;
        } else active&=~bit;
    }
    ++writes;
    checksum=checksum*31u+(ticks<<16)+(value<<8)+reg;
}

int main(void)
{
    static const char *names[]={
        "SEKENCE","WATER","WORMSUIT","WORMINTR","WARSONG",
        "MORNING","SIETCHM","BAGDAD","ARRAKIS","CRYOMUS"
    };
    /* One aggregate per supplied track from the original driver in
       Unicorn, including the timer tick of each register write. */
    static const uint32_t expected[]={
        1061331885u,2144266037u,3985483822u,1873780914u,3693195679u,
        38274324u,2756004742u,3589988333u,61915069u,3559830457u
    };
    if (!archive_open("data/DUNE.DAT")) return 1;
    for (unsigned i=0;i<10;++i) {
        char name[24];
        size_t bytes;
        sprintf(name,"%s.HSQ",names[i]);
        uint8_t *data=archive_load(name,&bytes);
        ticks=checksum=keys=writes=active=0;
        if (!data || adlib_start(data,51,opl,1) || !adlib_start(data,bytes,opl,1))
            return 1;
        while (++ticks<200000 && adlib_tick()) {}
        printf("%s %u ticks, %u register writes\n",name,ticks,writes);
        if (invalid || !keys || checksum!=expected[i] || ticks>=200000 || adlib_tick())
            return 1;
        if (!adlib_start(data,bytes,opl,1)) return 1;
        adlib_stop();
        if (active || adlib_tick()) return 1;
        free(data);
    }
    archive_close();
    return 0;
}

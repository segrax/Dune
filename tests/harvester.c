#include "archive.h"
#include "harvester.h"
#include "init.h"
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t screen[320*200], parked[320*200], first[320*200];

static int asset(const char *name)
{
    size_t size;
    uint8_t *data=archive_load(name,&size);
    if (!data || size>65535) { free(data); return 0; }
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(data,1,size,stdout);
    free(data);
    return !ferror(stdout);
}

static int sample(unsigned distance,int active,int trace)
{
    unsigned colors[256], original[256];
    for (unsigned i=0;i<256;++i) original[i]=colors[i]=i*0x010101;
    for (unsigned i=0;i<sizeof screen;++i) screen[i]=(uint8_t)(31*i+i/320);
    memcpy(parked,screen,sizeof screen);
    if (!harvester_start(screen,colors,distance,active) ||
        !memcmp(parked,screen,sizeof screen) || memcmp(colors,original,sizeof colors)) return 0;
    memcpy(parked,screen,sizeof screen);
    if (trace) fwrite(screen,1,sizeof screen,stdout);
    if (harvester_tick(screen,79) || memcmp(parked,screen,sizeof screen)) return 0;
    if (trace) fwrite(screen,1,sizeof screen,stdout);
    for (int n=1;n<=39;++n) {
        unsigned elapsed=n==1 ? 1 : n==39 ? 320 : 80;
        if (harvester_tick(screen,elapsed)!=active) return 0;
        if (trace) fwrite(screen,1,sizeof screen,stdout);
        if (n==1) memcpy(first,screen,sizeof screen);
        if (n==37 && memcmp(first,screen,sizeof screen)) return 0;
        if (!active && memcmp(parked,screen,sizeof screen)) return 0;
    }
    harvester_close();
    return !harvester_tick(screen,80);
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--dos");
#ifdef _WIN32
    if (trace && _setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init()) return 1;
    if (trace && (!asset("DNVGA.HSQ") || !asset(resource_name(49)))) return 1;
    const unsigned distances[]={0,1,2,3,6,37};
    for (unsigned i=0;i<sizeof distances/sizeof *distances;++i) {
        unsigned distance=distances[i];
        if (!sample(distance,1,trace) || (distance && !sample(distance,0,trace))) {
            fprintf(stderr,"Harvester display failed at distance %u\n",distance);
            return 1;
        }
    }
    game_shutdown();
    archive_close();
    return trace && ferror(stdout);
}

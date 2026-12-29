#include "archive.h"
#include "globe_zoom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t backdrop[320*152], page[320*200], previous[320*152];
static int trace, failed;
static unsigned passes;

/* One IRQ 0 tick after each VGA pass: the frame DOS shows then. */
static void count_pass(void)
{
    ++passes;
}

static void check_pass(void)
{
    ++passes;
    if (!memcmp(page,backdrop,sizeof backdrop) ||
        (passes>1 && !memcmp(page,previous,sizeof previous))) failed=1;
    for (int j=320*152;j<320*200;++j) if (page[j]!=91) failed=1;
    memcpy(previous,page,sizeof previous);
    if (trace) fwrite(page,1,sizeof backdrop,stdout);
}

static void start(void)
{
    memcpy(page,backdrop,sizeof backdrop);
    memset(page+sizeof backdrop,91,sizeof page-sizeof backdrop);
    passes=0;
}

int main(int argc,char **argv)
{
    trace=argc==2 && !strcmp(argv[1],"--dos");
    static const uint8_t clicks[][2]={
        {160,79},{97,79},{223,79},{160,25},{160,133},
        {146,132},{192,35},{114,94},{202,113}
    };
    for (int y=0;y<152;++y)
        for (int x=0;x<320;++x) backdrop[320*y+x]=(uint8_t)(x+53*y);
    if (animate_globe_zoom(page,backdrop,95,79,count_pass)!=-1 ||
        animate_globe_zoom(page,backdrop,160,134,count_pass)!=-1 ||
        animate_globe_zoom(page,backdrop,224,79,count_pass)!=-1 ||
        animate_globe_zoom(page,page,160,79,count_pass)!=-1) return 1;
    if (trace) {
#ifdef _WIN32
        if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
        if (!archive_open("data/DUNE.DAT")) return 1;
        size_t size;
        uint8_t *driver=archive_load("DNVGA.HSQ",&size);
        if (!driver || size>65535) return 1;
        uint16_t length=(uint16_t)size;
        fwrite(&length,2,1,stdout);
        fwrite(driver,1,size,stdout);
        free(driver);
        archive_close();
        fwrite(backdrop,1,sizeof backdrop,stdout);
    }
    for (unsigned i=0;i<sizeof clicks/sizeof *clicks;++i) {
        int x=clicks[i][0], y=clicks[i][1];
        start();
        if (animate_globe_zoom(page,backdrop,x,y,count_pass)!=1) return 1;
        unsigned duration=passes;
        if (duration!=(y==133 ? 70u : 80u)) return 1;
        if (trace) {
            fwrite(clicks[i],1,2,stdout);
            putchar(duration);
        }
        start();
        if (animate_globe_zoom(page,backdrop,x,y,check_pass)!=1 || failed ||
            passes!=duration || memcmp(page,previous,sizeof previous)) return 1;
    }
    return ferror(stdout)!=0;
}

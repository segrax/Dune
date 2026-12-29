#include "archive.h"
#include "transition.h"
#include "book_turn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t old_page[64000], next_page[64000], page[64000];
static unsigned old_colors[256], next_colors[256], colors[256];

static unsigned rgb(unsigned i)
{
    unsigned result=0;
    for (int c=0;c<3;++c) {
        unsigned v=(i*(17+c*6)+c*13)&63;
        result=(result<<8)|(v<<2)|(v>>4);
    }
    return result;
}

static void emit(const uint8_t *pixels,const unsigned *dac)
{
    fwrite(pixels,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((dac[i]>>shift)&63);
}

int main(int argc,char **argv)
{
    int trace=argc==2 && !strcmp(argv[1],"--dos");
    for (int i=0;i<64000;++i) {
        old_page[i]=(uint8_t)(1+i%254);
        next_page[i]=(uint8_t)(254-i%254);
    }
    for (unsigned i=1;i<255;++i) {
        old_colors[i]=rgb(i);
        next_colors[i]=rgb(255-i);
    }
    old_colors[255]=next_colors[255]=0xffffff;
    if (trace) {
#ifdef _WIN32
        if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
        if (!archive_open("data/DUNE.DAT")) return 1;
        size_t size;
        uint8_t *driver=archive_load("DNVGA.HSQ",&size);
        if (!driver || size>65535) return 1;
        putchar((int)size&255);
        putchar((int)(size>>8));
        fwrite(driver,1,size,stdout);
        free(driver);
        archive_close();
        emit(old_page,old_colors);
        emit(next_page,next_colors);
    }
    static const unsigned tests[][3]={
        {0x10,0,480},{0x10,24,480},{0x36,0,7680},{0x38,0,1920},{0x3a,0,1980},
        {0x34,0,DISSOLVE_MS},{0x3c,0,SCATTER_MS},{0x08,24,FAST_SCATTER_MS},
        {0x22,0,ROLL_MS},{0x22,24,ROLL_MS},
        {0x0e,0,BOOK_FOLD_MS},{0x0e,1,BOOK_FOLD_MS}
    };
    for (unsigned i=0;i<sizeof tests/sizeof *tests;++i) {
        unsigned effect=tests[i][0], top=tests[i][1], end=tests[i][2];
        unsigned interval=(effect==0x3c || effect==0x08) ? 5 : PASS_MS;
        if (effect==0x22) interval=ROLL_STEP_MS;
        for (unsigned ms=0;ms<=end;ms+=interval) {
            memcpy(page,next_page,sizeof page);
            memcpy(colors,next_colors,sizeof colors);
            if (effect==0x0e) book_fold(ms,top,old_page,page);
            else transition_draw(effect,ms,top,old_page,old_colors,page,colors);
            if (ms==end) {
                if (memcmp(page,next_page,sizeof page) || memcmp(colors,next_colors,sizeof colors)) return 1;
            } else if (trace) emit(page,colors);
            if (effect==0x22 && ms<end) {
                unsigned rows=ms/30;
                uint8_t *view=page+top*320;
                /* The roll must hold this frame until the sixth tick. */
                memcpy(page,next_page,sizeof page);
                memcpy(colors,next_colors,sizeof colors);
                transition_draw(effect,ms+29,top,old_page,old_colors,page,colors);
                if (memcmp(view,next_page+(top+152-rows)*320,rows*320) ||
                    memcmp(view+rows*320,old_page+top*320,(152-rows)*320) ||
                    memcmp(colors,old_colors,sizeof colors)) return 1;
            }
            if (effect==0x3a && ms==975 && (memcmp(page,old_page,sizeof page) || colors[1])) return 1;
            if (effect==0x3a && ms==990 && memcmp(page,next_page,sizeof page)) return 1;
            if (effect==0x10 && !ms && (page[320*top+321] || !page[320*top+960])) return 1;
            if (effect==0x34 && ms==225 && page[63999]) return 1;
            if (effect==0x3c && !ms && (page[0]!=old_page[0] || page[1]!=next_page[1] ||
                page[32768]!=next_page[32768] || page[63999]!=old_page[63999])) return 1;
        }
    }
    return ferror(stdout)!=0;
}

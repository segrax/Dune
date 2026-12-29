/* Emit the native montage stills for check_intro_stills.py.

   The probe includes intro.c for its static row routines. It writes
   DNVGA.HSQ and the INT02..INT15 and PALAIS sheets, then for each
   still row the result, the scene frame and the 6-bit palette, drawn
   over a known frame and palette. The sprite lists of 1C21B and
   1C32F follow, each with its sheet (SUNRS 2Eh, BACK 30h) drawn over a
   known frame. */
#include "../src/intro.c"
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static const unsigned rows[]={0x737,0x73c,0x740,0x747,0x74b,0x752,0x756,
                              0x75a,0x75e,0x762,0x766,0x76a,0x9a5};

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
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    unsigned char *driver=archive_load("DNVGA.HSQ",&n);
    if (!put_resource(driver,n)) return 1;
    for (unsigned id=0x2e;id<=0x30;id+=2) {
        unsigned char *data=load_resource(id,&n);
        if (!put_resource(data,n)) return 1;
    }
    for (unsigned id=0x56;id<=0x62;++id) {
        unsigned char *data=load_resource(id,&n);
        if (!put_resource(data,n)) return 1;
    }
    for (size_t r=0;r<sizeof rows/sizeof *rows;++r) {
        for (unsigned i=0;i<sizeof frame;++i) frame[i]=(uint8_t)(i*7+r);
        for (unsigned i=0;i<256;++i) {
            unsigned v[3]={(i+r)&63,(255-i)&63,(i*3)&63}, rgb=0;
            for (int c=0;c<3;++c) rgb=rgb*256+(v[c]<<2)+(v[c]>>4);
            colors[i]=rgb;
        }
        putchar(draw(rows[r]));
        fwrite(frame,1,sizeof frame,stdout);
        for (unsigned i=0;i<256;++i)
            for (int shift=18;shift>=2;shift-=8) putchar((colors[i]>>shift)&63);
    }
    static const struct { unsigned sheet; const SpritePlacement *list; size_t count; int clipped; } lists[]={
        {0x2e,sunrise_sprites,6,0}, {0x30,paul_backdrop,3,0}, {0x30,baron_backdrop,3,0},
        {0x30,feyd_backdrop,2,0}, {0x30,feyd_foreground,6,1}
    };
    for (size_t l=0;l<sizeof lists/sizeof *lists;++l) {
        for (unsigned i=0;i<sizeof frame;++i) frame[i]=(uint8_t)(i*5+l);
        int ok=select_sprite_sheet(lists[l].sheet) &&
               (lists[l].clipped ? draw_clipped_sprite_list(lists[l].list,lists[l].count)
                                 : draw_sprite_list(lists[l].list,lists[l].count));
        putchar(ok);
        fwrite(frame,1,sizeof frame,stdout);
    }
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

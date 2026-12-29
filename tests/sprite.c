#include "archive.h"
#include "sprite.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t screen[320*200], sheet[4096];
static unsigned palette[256];
static size_t size;
static int trace;

/* Mix independent groups of transparent pixels, literals and repeated
   bytes. A partial final word has zeroes in its unused nibbles. */
static void fixture(int width,int rle,int base)
{
    uint8_t *p=sheet;
    *p++=2; *p++=0;
    *p++=2; *p++=0;
    *p++=(uint8_t)width;
    *p++=(uint8_t)((width>>8)|(rle ? 128 : 0));
    *p++=11;
    *p++=(uint8_t)base;
    for (int y=0;y<11;++y) {
        uint8_t row[320]={0};
        int bytes=base>=254 ? width : ((width+3)/4)*2;
        for (int x=0;x<width;++x) {
            int k=(x*7+y*3+x/5)%19;
            if (k>=15 || y==3) continue;
            if (base>=254) row[x]=(uint8_t)(11*k+1);
            else row[x/2]|=(uint8_t)((k+1)<<((x&1)*4));
        }
        for (int start=0;start<bytes;) {
            int n=bytes-start;
            if (n>90) n=90;
            if (rle==1 && (y==3 || (y==6 && start==0 && !(width&3))) && n>=2) {
                *p++=(uint8_t)(257-n);
                *p++=y==3 ? 0 : 0x73;
            } else {
                if (rle) *p++=(uint8_t)(n-1);
                memcpy(p,row+start,n);
                p+=n;
            }
            start+=n;
        }
    }
    size=(size_t)(p-sheet);
}

static int render(int x,int y,int left,int top,int right,int bottom,
                  int clipped,unsigned flags,unsigned base)
{
    memset(screen,0x98,sizeof screen);
    int ok=clipped ? sprite_draw_clipped(sheet,size,0,screen,palette,x,y,left,top,right,bottom)
                   : sprite_draw_ex(sheet,size,0,screen,palette,x,y,flags,base);
    if (!ok) return 0;
    if (trace) {
        uint16_t header[]={(uint16_t)size,(uint16_t)x,(uint16_t)y,(uint16_t)left,
            (uint16_t)top,(uint16_t)right,(uint16_t)bottom,(uint16_t)clipped,
            (uint16_t)flags,(uint16_t)base};
        fwrite(header,1,sizeof header,stdout);
        fwrite(sheet,1,size,stdout);
        fwrite(screen,1,sizeof screen,stdout);
    }
    return 1;
}

/* Keep samples from the full-page DOS comparison in the native suite. */
static int check_edges(void)
{
    fixture(259,0,48);
    if (!render(-256,-9,0,0,320,200,1,0,0) || screen[0]!=63) return 0;
    if (!render(0,0,0,0,320,200,0,0x400,0) ||
        screen[0]!=49 || screen[1]!=56 || screen[2]!=0x98) return 0;
    fixture(308,0,48);
    if (!render(0,0,0,0,320,200,0,0x2000,0) || screen[10*320+256]!=49) return 0;
    fixture(32,0,255);
    if (!render(0,0,0,0,320,200,0,0x6000,0) || screen[0]!=1) return 0;
    /* An extreme signed skip must never dereference pre-sprite data. */
    fixture(308,0,48);
    return render(-305,0,0,0,320,200,1,0,0) && screen[0]==0x98;
}

static int check_lookup(void)
{
    unsigned char data[] = {4,0,255,255, 4,0,10,0, 1,0,1,16,2,0, 1,0,1,32,3,0};
    const unsigned char *end;
    if (sprite_lookup(data,sizeof data,0,&end)!=data+8 || end!=data+14 ||
        sprite_lookup(data,sizeof data,1,&end)!=data+14 || end!=data+sizeof data ||
        sprite_lookup(data,sizeof data,-1,NULL) || sprite_lookup(data,sizeof data,2,NULL) ||
        sprite_lookup(data,5,0,NULL) || sprite_lookup(data,17,1,NULL))
        return 0;
    data[6]=7;
    return !sprite_lookup(data,sizeof data,0,NULL);
}

static int check_palette(void)
{
    unsigned colours[256] = {0x123456};
    const unsigned char key[] = {0,1,63,0,0, 255,1,0,63,0, 255,255};
    unsigned char bank[2 + 256*3 + 2] = {0};
    const unsigned char overflow[] = {255,2,0,0,0,0,0,0,255,255};
    if (!vga_load_palette(key,key+sizeof key,colours) ||
        colours[0]!=0x123456 || colours[255]!=0x00ff00)
        return 0;
    bank[2]=63;
    bank[sizeof bank-3]=63;
    bank[sizeof bank-2]=bank[sizeof bank-1]=255;
    return vga_load_palette(bank,bank+sizeof bank,colours) &&
           colours[0]==0xff0000 && colours[255]==0x0000ff &&
           !vga_load_palette(bank,bank+sizeof bank-1,colours) &&
           !vga_load_palette(overflow,overflow+sizeof overflow,colours);
}

int main(int argc,char **argv)
{
    trace=argc==2 && !strcmp(argv[1],"--dos");
    if (!trace && (!check_lookup() || !check_palette() || !check_edges())) return 1;
    if (trace) {
#ifdef _WIN32
        if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
        if (!archive_open("data/DUNE.DAT")) return 1;
        unsigned char *driver=archive_load("DNVGA.HSQ",&size);
        if (!driver) return 1;
        uint32_t n=(uint32_t)size;
        fwrite(&n,1,sizeof n,stdout);
        fwrite(driver,1,n,stdout);
        free(driver);
        archive_close();
    }
    const int widths[]={7,12,17,18,19,20,47,96,259,308};
    for (int rle=0;rle<=1;++rle) {
        for (unsigned w=0;w<sizeof widths/sizeof *widths;++w) {
            int width=widths[w];
            fixture(width,rle,48);
            for (int i=-1;i<=6;++i) {
                for (int j=-1;j<=6;++j) {
                    if (width-i-j<=0) continue;
                    if (!render(6,31,6+i,33,6+width-j,39,1,0,0)) return 1;
                }
            }
            if (!render(-width+3,-9,0,0,320,200,1,0,0) ||
                !render(319,-9,0,0,320,200,1,0,0) ||
                !render(-width+6,-9,0,0,3,200,1,0,0) ||
                !render(319,199,0,0,320,200,1,0,0) ||
                !render(-width,3,0,0,320,200,1,0,0) ||
                !render(12,-11,0,0,320,200,1,0,0)) return 1;
            if (!render(319,20,0,0,320,200,0,0,0)) return 1;
            for (unsigned flags=0;flags<0x8000;flags+=0x400)
                if (!render(6,20,0,0,320,200,0,flags,flags&0x800 ? 16 : 0)) return 1;
        }
        for (int base=254;base<=255;++base) {
            for (unsigned flags=0;flags<0x8000u;flags+=0x400) {
                /* 1C2A1 expects packed RLE row lengths for scaled draws. */
                int packed=rle && (flags&0x1c00);
                /* DNVGA E9B/F2A tests zero instead of sign for mirrored
                   bytes. Only literal runs terminate for this fixture. */
                int mirror_bytes=rle && !packed && (flags&0x4000);
                fixture(32,mirror_bytes ? 2 : rle,packed ? 48 : base);
                if (!render(6,20,0,0,320,200,0,flags,packed ? base : 0)) return 1;
            }
        }
    }
    return ferror(stdout);
}

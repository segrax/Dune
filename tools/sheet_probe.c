/* Emit native records of 1C13E sprite_select_sheet and 1C1AA
   apply_sheet_palette (sprite.c) for tools/check_sheet.py.

   The probe includes sprite.c for its statics. archive_load is the disk
   callee: it returns a generated sheet for each of eight resource ids
   (palette blocks including 0100h, or none, before the table) and logs
   the id. Each session starts with no sheet resident and 2784 and DBB4
   at FFh. Before each call the probe may set DBB4 to another sheet (as
   13978 and 1C9A4 do) and picks the CE7A ticks. Each record carries
   2784, DBB4, the eight resident offsets, sizes and DA8C stamps and
   the 6-bit DAC before and after the call, the loads and the result. */
#define archive_load probe_archive_load
#include "../src/sprite.c"
#undef archive_load
#include "world.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { POOL=8 };

static uint32_t seed=0x1c13eu;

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

static unsigned char sheets[POOL][1024];
static size_t sheet_sizes[POOL];
static unsigned loads[POOL*2], load_count;

/* Palette blocks, FFFFh, then a short table. */
static void generate(unsigned id)
{
    unsigned char *p=sheets[id], *q=p+2;
    if (id%4) {
        for (unsigned n=1+rnd(4);n--;) {
            if (!rnd(4)) {
                *q++=0; *q++=1;
                for (int k=0;k<3;++k) *q++=(unsigned char)rnd(64);
                continue;
            }
            unsigned count=1+rnd(24), first=rnd(257-count);
            *q++=(unsigned char)first; *q++=(unsigned char)count;
            for (unsigned k=0;k<3*count;++k) *q++=(unsigned char)rnd(64);
        }
        *q++=0xff; *q++=0xff;
    }
    unsigned table=(unsigned)(q-p);
    p[0]=(unsigned char)table; p[1]=(unsigned char)(table>>8);
    for (unsigned k=0;k<16;++k) *q++=(unsigned char)rnd(256);
    sheet_sizes[id]=(size_t)(q-p);
}

unsigned char *probe_archive_load(const char *name,size_t *size)
{
    unsigned id;
    for (id=0;id<POOL && resource_files[id].name!=name;++id) ;
    if (id>=POOL) return NULL;
    loads[load_count++]=id;
    unsigned char *copy=malloc(sheet_sizes[id]);
    if (copy) memcpy(copy,sheets[id],sheet_sizes[id]);
    *size=sheet_sizes[id];
    return copy;
}

static unsigned pal[256];

static void emit_state(void)
{
    put_word((unsigned)selected);
    putchar(palette_sheet&255);
    for (unsigned id=0;id<POOL;++id) {
        put_word(resident[id].data ? resident[id].offset : 0);
        put_word((unsigned)resident[id].size);
        put_word(resident[id].last_used);
    }
    for (unsigned i=0;i<256;++i) {
        putchar(pal[i]>>18&63);
        putchar(pal[i]>>10&63);
        putchar(pal[i]>>2&63);
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    for (unsigned round=0;round<40;++round) {
        for (unsigned id=0;id<POOL;++id) {
            sprite_release_sheet((int)id);
            generate(id);
        }
        selected=-1;
        palette_sheet=-1;
        palette_target=pal;
        for (unsigned i=0;i<256;++i) {
            unsigned c=rnd(64)<<16|rnd(64)<<8|rnd(64);
            pal[i]=c<<2|(c>>4&0x030303u);
        }
        putchar(1);
        for (unsigned id=0;id<POOL;++id) {
            put_word((unsigned)sheet_sizes[id]);
            fwrite(sheets[id],1,sheet_sizes[id],stdout);
        }
        for (unsigned call=0;call<30;++call) {
            int id=rnd(8) ? (int)rnd(POOL) : -1-(int)rnd(3);
            if (!rnd(6)) palette_sheet=rnd(3) ? (int)rnd(POOL) : -1;
            runtime.ticks=(uint32_t)rnd(65536)<<16|rnd(65536);
            putchar(2);
            put_word((unsigned)id);
            put_word((unsigned)(runtime.ticks>>8));
            emit_state();
            load_count=0;
            size_t length=0;
            const unsigned char *data=sprite_select_sheet(id,&length,pal);
            emit_state();
            putchar((int)load_count);
            for (unsigned k=0;k<load_count;++k) putchar((int)loads[k]);
            putchar(data!=NULL);
            putchar(data && selected>=0 && data==resident[selected].data &&
                    length==resident[selected].size);
        }
    }
    putchar(0);
    for (unsigned id=0;id<POOL;++id) sprite_release_sheet((int)id);
    return ferror(stdout);
}

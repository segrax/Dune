/* Direct calls for check_startcall.py: the start-up routines 1E4AD and
   1E56B (init.c:parse_command_line), 10098 (relocate_offset_table),
   100D1 (load_core_tables through game_init) and 1CE6C (state.c's
   movie_flags masks). Records on stdout:
     'C' len tail[len], then 2942..2944, the nine words 39A9..39BA and
         the save path with its length (zero without WRI);
     'R' base count, bytes[count], relocated bytes[count];
     'T' the TABLAT, DIALOGUE and CONDIT bytes (each a 32-bit size and
         the data), the MAP size, then latitude, reciprocal and the
         dialogue and condition entry offsets as words;
     'M' 2943 and 39A9, then movie_flags for the 37 descriptors. */
#include "archive.h"
#include "init.h"
#include "state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x2468ace1;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

static void put(const void *p,size_t n) { fwrite(p,1,n,stdout); }
static void put16(unsigned v) { uint8_t b[2]={(uint8_t)v,(uint8_t)(v>>8)}; put(b,2); }
static void put32(uint32_t v) { put16(v&0xffff); put16(v>>16); }

static const char *const names[]={"386","MON","FRA","GER","ENG","ITA","SPA","DUT","NOM",
    "JOY","SAF","VSF","XMS","EMS","EM4","HIM","ADL","ADP","ADG","MID","SDB","SBP","WRI",
    "WRX","AD","X","JO","XMZ"};
static const char glyphs[]="0123456789ABCDEFabcdef:;<=>?@GZgz,./\\ -_\t";

/* A random switch: a name in any case, then hex words, separators or a path. */
static size_t make_switch(char *p)
{
    const char *name=names[rnd(sizeof names/sizeof *names)];
    size_t n=0;
    for (size_t i=0;name[i];++i) p[n++]=rnd(3) ? name[i] : (char)(name[i]|0x20);
    unsigned extra=rnd(4)==0 ? 0 : rnd(!strcmp(name,"WRI") ? 140 : 24);
    for (unsigned i=0;i<extra;++i) {
        char c=glyphs[rnd(sizeof glyphs-1)];
        if (c==' ' && rnd(2)) c='5';
        p[n++]=c;
    }
    return n;
}

static void command_lines(void)
{
    for (unsigned k=0;k<1500;++k) {
        char tail[200];
        size_t n=0;
        unsigned count=rnd(5);
        while (rnd(3)==0 && n<4) tail[n++]=' ';
        for (unsigned i=0;i<count && n<120;++i) {
            n+=make_switch(tail+n);
            unsigned gap=rnd(3);
            for (unsigned g=0;g<gap && n<126;++g) tail[n++]=rnd(8) ? ' ' : (char)(rnd(2) ? '\t' : 0x1b);
        }
        if (n>127) n=127;
        if (k%50==7) n=rnd(4);                         /* short tails */
        tail[n]=0;
        /* A zero byte ends the native string, as no PSP tail holds one. */
        for (size_t i=0;i<n;++i) if (!tail[i]) tail[i]='0';
        memset(&launch_options,0,sizeof launch_options);
        parse_command_line(tail);
        const LaunchOptions *o=&launch_options;
        put("C",1);
        uint8_t len=(uint8_t)n;
        put(&len,1);
        put(tail,n);
        put(&o->system,1);
        put(&o->audio,1);
        put(&o->drivers,1);
        put16(o->xms);
        for (int i=0;i<4;++i) put16(o->joystick[i]);
        put16(o->music_port);
        for (int i=0;i<3;++i) put16(o->sound[i]);
        uint8_t path=(uint8_t)strlen(o->saves);
        put(&path,1);
        put(o->saves,path);
    }
}

static void relocations(void)
{
    for (unsigned k=0;k<400;++k) {
        uint8_t data[512];
        unsigned words=1+rnd(200), base=rnd(0x10000)&~1u;
        unsigned length=2*words+rnd(40);
        for (unsigned i=0;i<length;++i) data[i]=(uint8_t)rnd(256);
        data[0]=(uint8_t)(2*words);
        data[1]=(uint8_t)(2*words>>8);
        if (base+length>0x10000) base=0x10000-length&~1u;
        put("R",1);
        put16(base);
        put16(length);
        put(data,length);
        if (!relocate_offset_table(data,length,(uint16_t)base)) return;
        put(data,length);
    }
}

static void blob(unsigned index,int hsq)
{
    size_t size=0;
    uint8_t *data=hsq ? load_hsq_via_scratch(index,&size) : load_resource(index,&size);
    put32((uint32_t)size);
    put(data,size);
    free(data);
}

static void core_tables(void)
{
    put("T",1);
    blob(0xba,0);
    blob(0xbd,1);
    blob(0xbc,0);
    put32((uint32_t)world_map_size);
    put16((unsigned)(map_origin-world_map));
    for (int i=0;i<99;++i) for (int j=0;j<4;++j) put16(latitude[i][j]);
    for (int i=0;i<99;++i) put16(reciprocal[i]);
    put16((unsigned)dialogue.count);
    for (size_t i=0;i<dialogue.count;++i) put16((unsigned)(dialogue.entries[i]-dialogue.bytes));
    put16((unsigned)conditions.count);
    for (size_t i=0;i<conditions.count;++i) put16((unsigned)(conditions.entries[i]-conditions.bytes));
}

static void movie_masks(void)
{
    static const uint16_t sizes[]={0,1,349,350,351,0x800,0xffff};
    for (unsigned k=0;k<256;++k) {
        uint8_t flags=(uint8_t)(rnd(2) ? k : rnd(256));
        uint16_t xms=sizes[rnd(sizeof sizes/sizeof *sizes)];
        if (rnd(4)==0) xms=(uint16_t)rnd(0x10000);
        ui.audio_flags=flags;
        launch_options.xms=xms;
        put("M",1);
        put(&flags,1);
        put16(xms);
        for (unsigned id=0;id<37;++id) {
            uint8_t f=(uint8_t)movie_flags(id);
            put(&f,1);
        }
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    core_tables();
    command_lines();
    relocations();
    movie_masks();
    return 0;
}

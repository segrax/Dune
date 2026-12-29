/* Emit the native credit pictures and a story scene for
   check_cutscene.py.

   The probe includes finale.c for its static routines and writes the
   same trace as cutscene_probe.c: DNVGA.HSQ, the four SAL layouts,
   every HSQ resource up to 145, the row count and CS:IP of every row,
   the starting state (random words, world, Session, timer list and
   pause count), and after each picture of the 165Ah list the result,
   the page, the 6-bit palette and the state. The page, palette and
   portrait state carry from one picture to the next, as in the
   credits. It then starts the first story scene (11771) and writes
   the state after the start and the page, palette and state after
   each of TICKS timer ticks. */
#include "../src/finale.c"
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Picture callbacks of the 165Ah list except the book movie and the
   landscape. */
static const unsigned rows[]={0x15b7,0x095d,0x15c9,0x15d4,0x15df,0x15ea,0x15f5,
                              0x1603,0x1617,0x1625,0x1630,0x163e,0x164c,0x09ad};

/* 1176B toggles 4775 every 64h ticks; run it through five periods. */
enum { TICKS=520 };

static int put_resource(unsigned char *data,size_t n)
{
    uint32_t length=(uint32_t)n;
    int ok=data && fwrite(&length,4,1,stdout)==1 && fwrite(data,1,n,stdout)==n;
    free(data);
    return ok;
}

static void put_frame(void)
{
    fwrite(page,1,sizeof page,stdout);
    for (unsigned i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((palette[i]>>shift)&63);
}

static void put_state(void)
{
    uint16_t seeds[2]={random_masked_state(),random_word_state()};
    fwrite(seeds,sizeof seeds,1,stdout);
    fwrite(&world,sizeof world,1,stdout);
    fwrite(&session,sizeof session,1,stdout);
    fwrite(&runtime.callbacks,sizeof runtime.callbacks,1,stdout);
    putchar(ui.time_paused);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    static const char *const files[]={"DNVGA.HSQ","PALACE.SAL","SIET.SAL","HARK.SAL","VILG.SAL"};
    size_t n;
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    for (size_t i=0;i<sizeof files/sizeof *files;++i) {
        unsigned char *data=archive_load(files[i],&n);
        if (!put_resource(data,n)) return 1;
    }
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
    uint16_t count=sizeof rows/sizeof *rows;
    fwrite(&count,2,1,stdout);
    for (size_t r=0;r<count;++r) {
        uint32_t address=0x10000+rows[r];
        fwrite(&address,4,1,stdout);
    }
    ui.opening=0;
    memset(page,0,sizeof page);
    memset(palette,0,sizeof palette);
    put_state();
    for (size_t r=0;r<count;++r) {
        putchar(credit_picture(rows[r]));
        put_frame();
        put_state();
    }
    putchar('S');
    uint16_t header[3]={SCENES_START,TICKS,(uint16_t)runtime.ticks};
    fwrite(header,sizeof header,1,stdout);
    putchar(start_story_scene(SCENES_START));
    put_state();
    for (unsigned t=0;t<TICKS;++t) {
        ++runtime.ticks;
        dispatch_timed_callbacks();
        /* The host consumes the 99BE ticks when the page is free. */
        if (portrait_step(0,page,palette)<0) return 1;
        put_frame();
        put_state();
    }
    portrait_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

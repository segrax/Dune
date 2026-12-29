/* Emit the native montage rows that draw rooms and faces for
   check_cutscene.py.

   The probe includes intro.c for its static row routines. It writes
   DNVGA.HSQ, the four SAL layouts and every HSQ resource up to 145,
   then the row count and CS:IP of every row and the starting state:
   both random words, the world, Session, the timer list (DC66) and
   the pause count (2788). For each row in montage order it writes the
   result, the scene frame, the 6-bit palette and the state again. The
   frame, palette and portrait state carry from one row to the next,
   as in the montage. */
#include "../src/intro.c"
#include "init.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* 10978 with DX set by its caller. */
static int intro_palace_room_3(void)
{
    return draw_intro_palace_room(0x2003);
}

static const unsigned rows[]={0x77c,0x788,0x7c6,0x7e0,0x7a3,0x7ee,0x886,
                              0x972,0x978,0x98a,0x771,0x995,0x9ad};

static int put_resource(unsigned char *data,size_t n)
{
    uint32_t length=(uint32_t)n;
    int ok=data && fwrite(&length,4,1,stdout)==1 && fwrite(data,1,n,stdout)==n;
    free(data);
    return ok;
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
    put_state();
    for (size_t r=0;r<sizeof rows/sizeof *rows;++r) {
        int ok=rows[r]==0x978 ? draw_to_back_buffer(intro_palace_room_3) : draw(rows[r]);
        putchar(ok);
        fwrite(frame,1,sizeof frame,stdout);
        for (unsigned i=0;i<256;++i)
            for (int shift=18;shift>=2;shift-=8) putchar((colors[i]>>shift)&63);
        put_state();
    }
    portrait_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

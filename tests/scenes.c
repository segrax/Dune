#include "archive.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include "game.h"
#include "intro.h"
#include "portrait.h"
#include "visions.h"
#include "play.h"
#include "timegame.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* The opening's films (1061C through 109EF) decode to their last
   frame; check_montage compares their timing and pages with 10580. */
static const struct { unsigned id; int frames; } films[]={
    {0x15,189},{0x16,101},{0x17,4},{0x18,64},{0x19,1319},{0x0f,137},{0x14,3324}
};

static unsigned hash_page(void)
{
    unsigned hash = 2166136261u;
    for (int p = 0; p < 64000; ++p)
        hash = (hash ^ palette[page[p]]) * 16777619u;
    return hash;
}

static int check_frame(const char *name,int shown,int dump)
{
    unsigned hash=hash_page();
    printf("%s frame %d %08x\n",name,shown,hash);
    if (dump) {
        char path[80];
        sprintf(path,"build/frame-%s-%d.ppm",name,shown);
        FILE *out = fopen(path,"wb");
        if (!out) return 0;
        fprintf(out,"P6\n320 200\n255\n");
        for (int p = 0; p < 64000; ++p) {
            unsigned c = palette[page[p]];
            fputc(c>>16,out);
            fputc(c>>8,out);
            fputc(c,out);
        }
        fclose(out);
    }
    return hash != 0;
}

static int check_films(int dump)
{
    for (size_t i=0;i<sizeof films/sizeof *films;++i) {
        const char *name=movie_name(films[i].id);
        memset(page,0,sizeof page);
        if (!name || !movie_open_id(&movie,films[i].id,palette)) return 0;
        int result;
        while ((result=movie_next(&movie,page,palette))>0)
            if (films[i].id==0x0f && movie.shown==86 &&
                (!check_frame(name,86,dump) || hash_page()!=0x97787369u)) return 0;
        if (result<0 || movie.shown<films[i].frames ||
            (films[i].id!=0x19 && movie.shown!=films[i].frames) ||
            !check_frame(name,movie.shown,dump)) {
            fprintf(stderr,"%s ends at frame %d\n",name,movie.shown);
            return 0;
        }
        movie_close(&movie);
    }
    return 1;
}

/* The opening and the Book share the HNM, but the Book callback runs
   immediately. Record the two sides of each deadline for 10A16. */
/* 109F5 starts the credits clock inside 1B016's turn, whose 1C108
   waits then count on it. The trace's clock starts after the turn. */
static unsigned credits_backlog;

static void credits_tick(void)
{
    time_interrupt(1,1);
    if (visions_clip()==20) ++credits_backlog;
}

static int credit_trace(void)
{
    static unsigned char screen[64000];
    static unsigned colors[256];
    Movie film={0};
    runtime.ticks=65000;
    if (!movie_start(&film,20,screen,colors)) return 1;
    runtime.ticks+=396;
    for (unsigned at=396;!movie_finished(&film);++at,++runtime.ticks) {
        int before=film.frame;
        if (movie_update(&film,screen,colors)<0 || at>200000) return 1;
        if (film.frame!=before) printf("1 %u %d 0 1\n",at,before+1);
    }
    movie_close(&film);
    dialogue_bootstrap();
    if (visions_begin()!=1) return 1;
    static const PlayWaits credits_waits={credits_tick};
    play_set_waits(&credits_waits);
    for (int n=0;n<81 && visions_clip()!=20;++n)
        if (next_book_page()!=1) return 1;
    play_set_waits(NULL);
    if (visions_clip()!=20 || movie.shown!=1) return 1;
    runtime.ticks-=credits_backlog;
    for (unsigned at=35;movie.data;at+=35) {
        int before=movie.shown;
        if (visions_tick(34)!=1) return 1;
        int early=movie.shown!=before;
        if (visions_tick(1)<0) return 1;
        printf("0 %u %d %d %d\n",at/5,before+1,early,movie.shown!=before);
    }
    visions_close();
    return 0;
}

/* 1CF1B checks the subtitle list once per displayed frame. */
static int caption_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)<0) return 1;
#endif
    for (int id=1;id<=7;++id) {
        size_t size;
        char name[16];
        sprintf(name,"IRUL%d.HSQ",id);
        uint8_t *sheet=archive_load(name,&size);
        if (!sheet || size>65535) return 1;
        putchar(size&255);
        putchar((int)(size>>8));
        fwrite(sheet,1,size,stdout);
        free(sheet);
        if (!intro_captions_begin((unsigned)(id-1))) return 1;
        if (id==1) {
            memset(page,0,sizeof page);
            if (!movie_open_id(&movie,0x19,palette)) return 1;
        }
        for (int f=1;f<=1319;++f) {
            const unsigned char *strip=intro_caption_at(f);
            if (!strip) return 1;
            fwrite(strip+190*320,1,10*320,stdout);
            if (id==1 && f<=125 && movie_next(&movie,page,palette)!=1) return 1;
            if (id==1 && f==125) {
                fwrite(page,1,190*320,stdout);
                fwrite(strip+190*320,1,10*320,stdout);
                movie_close(&movie);
            }
        }
        intro_close();
    }
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    int dump = argc > 1 && !strcmp(argv[1],"--dump");
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init()) return 1;
    if (argc==2 && !strcmp(argv[1],"--captions")) return caption_trace();
    if (argc==2 && !strcmp(argv[1],"--credits")) return credit_trace();
    if (!check_films(dump)) return 1;
    for (int i = PALACE; i < 100; ++i) {
        if (!scene_open(i)) {
            printf("Failed loading %d %s\n",i,scene_name());
            return 1;
        }
        if (i>PALACE && scene_index()==PALACE) break;
        if (!check_frame(scene_name(),0,dump)) return 1;
        if (playing()) {
            if (!portrait_open(world.room==4,world.room==4,1,0,page,palette)) return 1;
            for (unsigned ms=0; ms<5000; ms+=20)
                if (portrait_step(ms,page,palette)<0) return 1;
            if (!check_frame(scene_name(),5000,dump)) return 1;
            portrait_close();
        }
    }
    scene_close();
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

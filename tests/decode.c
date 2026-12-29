#include "archive.h"
#include "init.h"
#include "state.h"
#include "hnm.h"
#include "sprite.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned char screen[64000];
static unsigned palette[256];

/* The DOS comparison consumes a page and a full DAC after every block.
   Start with distinct nonzero data to expose transparent writes. */
static int trace_film(unsigned id)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)<0) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    size_t size;
    uint8_t *driver=archive_load("DNVGA.HSQ",&size);
    if (!driver || size>65535) return 1;
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(driver,1,size,stdout);
    free(driver);
    Movie movie={0};
    for (unsigned i=0;i<64000;++i) screen[i]=(uint8_t)i;
    for (unsigned i=0;i<256;++i) palette[i]=(i<<16)|((255-i)<<8)|i;
    if (!movie_open_id(&movie,id,palette)) return 1;
    uint32_t length=(uint32_t)movie.size;
    fwrite(&length,sizeof length,1,stdout);
    fwrite(movie.data,1,length,stdout);
    int result;
    int shown=0;
    /* 1CB61 requeues a looping film after its last block. The trace
       ends where DBE8 starts over. */
    while ((result=movie_next(&movie,screen,palette))>0) {
        if (movie.shown<=shown) {
            result=0;
            break;
        }
        shown=movie.shown;
        fwrite(screen,1,sizeof screen,stdout);
        uint8_t dac[768];
        for (int i=0;i<256;++i)
            for (int j=0;j<3;++j) dac[3*i+j]=(uint8_t)(palette[i]>>(18-8*j))&63;
        fwrite(dac,1,sizeof dac,stdout);
    }
    movie_close(&movie);
    game_shutdown();
    archive_close();
    return result || ferror(stdout);
}

int main(int argc,char **argv)
{
    static const char *names[] = {
        "CRYO","CRYO2","VIRGIN","PRESENT","IRULAN","TITLE","MTG1",
        "MTG2","MTG3","PLANT","VER","DFL2","PALACE","SIET",
        "MNT1","MNT2","MNT3","MNT4","FORT","DEAD","DEAD2",
        "DEAD3","AABBBBB","CREDITS","SEQA","SEQB","SEQD","SEQG",
        "SEQI","SEQJ","SEQK","SEQL","SEQM","SEQN","SEQP",
        "SEQQ","SEQR"};
    static const int count[] = {
        101,4,189,64,1319,137,335,506,360,30,54,1200,
        158,131,180,190,196,124,39,25,25,6,3324,3324,
        689,625,214,590,374,611,924,549,556,1081,78,117,
        141};
    if (argc==3 && !strcmp(argv[1],"--dos")) return trace_film((unsigned)atoi(argv[2]));
    Movie movie = {0};
    int errors = 0;
    if (!archive_open("data/DUNE.DAT"))
        return 1;
    for (int i = 0; i < (int)(sizeof names/sizeof *names); ++i) {
        char name[32];
        int result;
        sprintf(name,"%s.HNM", names[i]);
        if (!movie_open(&movie,name,palette)) {
            printf("Cannot open %s\n",name);
            ++errors;
            continue;
        }
        if (!strcmp(names[i],"IRULAN")) {
            size_t length;
            unsigned char *voice = movie_voice(&movie,&length);
            printf("Voice %zu\n",length);
            if (!voice || length != 1212234)
                ++errors;
            free(voice);
        }
        memset(screen,0,sizeof screen);
        /* 1CB61 requeues DFL2 and MNT1..4 (descriptor bit 0) past
           their last frame; DBE8 then restarts at one. */
        int loops = i >= 11 && i != 12 && i != 13 && i <= 17;
        while ((result = movie_next(&movie,screen,palette)) > 0 &&
               !(loops && movie.shown == count[i])) {}
        printf("%s %d frames result %d\n", name, movie.shown,result);
        if (loops ? result != 1 || movie.shown != count[i] ||
                    movie_next(&movie,screen,palette) != 1 || movie.shown != 1 :
            result || movie.shown != count[i])
            ++errors;
    }
    movie_close(&movie);
    archive_close();
    return errors != 0;
}

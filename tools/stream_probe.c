/* Emit native HNM streaming state for check_stream.py.

   The probe includes hnm.c for its static input ring. For each movie
   ID named on the command line it opens the film as 1CA1B does, sets
   the next film DC02, optionally schedules a transition as 1CE4B does
   and calls
   movie_next for up to the requested number of frames. After
   every call it writes the result, the ring cursors that mirror DS
   DBE7..DC20, movie_finished, the page and the six-bit DAC. A final record holds the
   PCM that movie_voice assembles from the SD chunks, then the frame and
   stream left by movie_close. */
#include "../src/hnm.c"
#include "init.h"
#include "state.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned char screen[64000];
static unsigned palette[256];

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_long(size_t value)
{
    put_word((unsigned)(value&0xffff));
    put_word((unsigned)(value>>16&0xffff));
}

/* DBE7 status, DBE8 frame, DBEA ahead, DBEC loop, DBEE change,
   DBF6 loop position, DBFA loop length, DC04 position, DC08 remaining,
   DC0C write, DC10 read, DC18 limit, DC1A buffered, DC20 pending. */
static void put_state(const Movie *m)
{
    const MovieInput *in=m->input;
    putchar(in ? (int)(in->status&3) : 3);
    put_word(m->frame);
    if (!in) {
        for (int i=0;i<32;++i) putchar(0);
        return;
    }
    put_word(in->ahead);
    put_word(in->loop_after);
    put_word(in->change_after);
    put_long(in->base+in->loop_position);
    put_long(in->loop_length);
    put_long(in->base+in->position);
    put_long(in->remaining);
    put_word(in->write);
    put_word(in->read);
    put_word(in->limit);
    put_word(in->buffered);
    put_word(in->pending);
}

static void put_page(void)
{
    unsigned char dac[768];
    fwrite(screen,1,sizeof screen,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    for (int a=1;a+3<argc;a+=4) {
        unsigned id=(unsigned)atoi(argv[a]), frames=(unsigned)atoi(argv[a+1]);
        unsigned change=(unsigned)atoi(argv[a+2]), next=(unsigned)atoi(argv[a+3]);
        Movie movie={0};
        for (unsigned i=0;i<sizeof screen;++i) screen[i]=(unsigned char)i;
        for (unsigned i=0;i<256;++i) palette[i]=(i<<16)|((255-i)<<8)|i;
        if (!movie_open_id(&movie,id,palette)) return 2;
        runtime.films.next=(uint16_t)next;
        if (change) movie_schedule_transition(&movie,change,next);
        for (unsigned f=0;f<frames;++f) {
            int result=movie_next(&movie,screen,palette);
            putchar(result&255);
            put_state(&movie);
            putchar(movie_finished(&movie));
            put_page();
            if (result<=0 || movie_finished(&movie)) break;
        }
        size_t length;
        unsigned char *pcm=movie_voice(&movie,&length);
        put_long(pcm ? length : 0);
        if (pcm) fwrite(pcm,1,length,stdout);
        free(pcm);
        movie_close(&movie);
        put_word((unsigned)movie.frame);
        putchar(movie.input!=NULL);
    }
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

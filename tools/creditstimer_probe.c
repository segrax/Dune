/* Emit the native Book credits timer for check_creditstimer.py.

   The probe includes visions.c for its statics. Each case is a random
   DC66 list (count 0..20, handlers drawn partly from 0A16), 227D and
   3810, then the list after start_book_credits (109F5) with the film
   it opened, and after stop_credits_timer (10A3E). */
#include "../src/visions.c"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { CASES=400 };

static uint32_t seed;

static unsigned next(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

static void list(void)
{
    fwrite(&runtime.callbacks,1,sizeof runtime.callbacks,stdout);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (argc!=2 || !archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    seed=(uint32_t)atoi(argv[1]);
    for (int n=0;n<CASES;++n) {
        TimedCallbacks *t=&runtime.callbacks;
        uint8_t *bytes=(uint8_t *)t;
        for (size_t i=0;i<sizeof *t;++i) bytes[i]=(uint8_t)next(256);
        t->frame=0;
        t->count=(uint16_t)(n<21 ? n : next(21));
        for (unsigned i=0;i<20;++i)
            if (next(4)==0) t->entries[i].handler=TIMED_CREDITS_MOVIE;
        ui.opening=(uint8_t)next(2);
        ui.music_mode=(uint8_t)next(256);
        list();
        putchar(ui.opening);
        putchar(ui.music_mode);
        int started=start_book_credits();
        putchar(started==1 && running && clip==20 && movie.data && movie.shown==1);
        list();
        stop_credits_timer();
        putchar(!running && !movie.data);
        list();
    }
    putchar(255);
    game_shutdown();
    text_close();
    archive_close();
    return 0;
}

/* Emit native destination picker openings for tools/check_picker.py.

   Each case is the op (1 the 1F0E exit 142E9, 2 the call of the worm
   142D1, 3 the map's 142D9, 4 the click 1450E in the picker that
   play_destination opens, its X and Y bytes following the first state),
   then the state before and after the
   native function: DS 0000..3CBB, the session 46D6..485D and its tail
   485E..487F, the page and the six-bit DAC. The party stands outside a
   site with the room drawn by play_room; op 3 first opens the map as
   1186E does. Each op 4 is followed by op 5: 11CA set, the state, then
   resume_flight_view (14ABE), the state after and the film stream
   words; then three op 6: 11CA clear, the state, update_flight_view
   with the step due (14F0C) and the state after. The probe includes play.c and flight.c for their statics. */
#include "../src/play.c"
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4459) /* flight.c's palette parameters */
#endif
#include "../src/flight.c"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    fwrite(&session_tail,1,sizeof session_tail,stdout);
    fwrite(page,1,sizeof page,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
}

/* Op 5 after a departure: 14ABE resume_flight_view with 11CA set, then
   the stream state DC00, DC02, DBE8, DBEA and the end flag. */
static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static int resume(void)
{
    world.flight_panel_lock=1;
    putchar(5);
    put_state();
    if (resume_flight_view()!=1) return 0;
    put_state();
    put_word(runtime.films.current);
    put_word(runtime.films.next);
    put_word(film.frame);
    put_word(movie_queued(&film));
    putchar(movie_finished(&film));
    return 1;
}

/* Op 6 after the resume: 14F0C update_flight_view with the step due
   (4729 0300h ticks back) and 11CA clear, the state before and after. */
static int step(void)
{
    world.flight_panel_lock=0;
    session.last_flight_step=(uint16_t)(runtime.ticks-0x300);
    putchar(6);
    put_state();
    if (update_flight_view()<0) return 0;
    put_state();
    return 1;
}

static int run(int op)
{
    return op==1 ? play_destination() : op==2 ? play_worm() : take_ornithopter();
}

/* Op 4: the click at a visible site in the picker play_destination
   opened, the n-th from the top left that is not the party's site. */
static int find_site(unsigned n,int *x,int *y)
{
    int seen[71]={0};
    for (*y=45;*y<134;++*y)
        for (*x=81;*x<241;++*x) {
            int id=flight_pick(*x,*y);
            if (id<1 || id>70 || id==world.site || seen[id]) continue;
            seen[id]=1;
            if (!n--) return 1;
        }
    return 0;
}

/* 1450E to the end of 14703: the nine flashes, then the launch, whose
   poses play_flight_tick steps one IRQ tick at a time. */
static int depart(int x,int y)
{
    if (play_choose_destination(x,y)!=1) return 0;
    for (unsigned n=0;n<800 && lifting;++n) {
        ++runtime.ticks;
        if (play_flight_tick(5)<0) return 0;
    }
    return !lifting;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    static const struct { unsigned dx, bx; } places[]={
        {0x2001,0x180},{0x2004,0x180},{0x0102,0xc80},{0x3002,0x280}};
    for (int op=1;op<=4;++op)
        for (size_t i=0;i<4*sizeof places/sizeof *places;++i) {
            /* Each case starts from the load image. */
            play_reset();
            if (!state_init()) return 5;
            play_new();
            world.ticks=(uint16_t)(world.ticks+5*(i/4)); /* other skies */
            actors_relocate(places[i%4].dx,places[i%4].bx);
            if (play_room()!=1) return 2;
            if (op!=2 && !travel_available()) continue;
            if (op==3) {
                world.current_view=(uint8_t)-world.current_view; /* 1186E */
                if (!enter_dune_map(0)) return 4;
            }
            putchar(op);
            put_state();
            if (op==4) {
                int x,y;
                if (play_destination()!=1 ||
                    (!find_site((unsigned)i/4,&x,&y) && !find_site(0,&x,&y))) return 6;
                putchar(x&255);
                putchar(y&255);
                if (!depart(x,y)) return 7;
                put_state();
                if (!resume()) return 8;
                for (int n=0;n<3;++n)
                    if (!step()) return 9;
                continue;
            } else if (run(op)!=1) return 3;
            put_state();
        }
    putchar(0);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

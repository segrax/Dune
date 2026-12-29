/* Emit native flight companion openings for tools/check_cabin.py.

   Each case is the travel type (1 ornithopter, 2 worm), the actor and
   the D824 seed of the 1994F idle strip, then the state before and
   after show_flight_companion: DS 0000..3CBB, the session 46D6..485D
   and its tail 485E..487F, the page and the six-bit DAC, then the seed
   after. The party leaves the palace through the picker, or walks into
   the desert for the worm, and cruises once the lift is over. The
   probe includes play.c for its statics. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include "../tests/picker.h"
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

static int depart(int worm,unsigned skies)
{
    play_reset();
    if (!state_init()) return 0;
    play_new();
    world.ticks=(uint16_t)(world.ticks+5*skies);
    actors_relocate(0x2001,0x180);
    int x,y;
    if (play_room()!=1 || (worm && play_move(2)!=1)) return 0;
    if (worm) world.stage=79;
    if ((worm ? play_worm() : play_destination())!=1 ||
        !find_destination(13,&x,&y,play_pan) || play_choose_destination(x,y)!=1)
        return 0;
    for (unsigned n=0;n<800 && lifting;++n) {
        ++runtime.ticks;
        if (play_flight_tick(5)<0) return 0;
    }
    return (world.flight&3)==(worm ? 2 : 1);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    static const unsigned actors[]={1,2,3,5,8};
    for (int worm=0;worm<2;++worm)
        for (unsigned i=0;i<2*sizeof actors/sizeof *actors;++i) {
            if (!depart(worm,i&1)) return 2+worm;
            unsigned actor=actors[i>>1];
            putchar(worm ? 2 : 1);
            putchar((int)actor);
            uint16_t seed=random_masked_state();
            fwrite(&seed,1,sizeof seed,stdout);
            put_state();
            if (!show_flight_companion(actor)) return 4;
            put_state();
            seed=random_masked_state();
            fwrite(&seed,1,sizeof seed,stdout);
        }
    putchar(0);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

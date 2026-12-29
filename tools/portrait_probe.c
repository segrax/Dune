/* Emit the merchant's raised price panels for check_portrait.py.
   Each scenario queues a gesture row, plays the silent idle timer, lowers
   the panel at 19B49 and finally aligns to the eight-frame boundary. */
#include "archive.h"
#include "init.h"
#include "portrait.h"
#include "state.h"
#include "world.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { TICKS=160 };

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar((value>>8)&255);
}

int main(void)
{
    static uint8_t frame[64000];
    static unsigned colors[256];
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 2;
    const char *files[]={"DNVGA.HSQ","SMUG.HSQ"};
    for (unsigned i=0;i<2;++i) {
        size_t size;
        uint8_t *file=archive_load(files[i],&size);
        if (!file) return 3;
        uint32_t length=(uint32_t)size;
        fwrite(&length,4,1,stdout);
        fwrite(file,1,size,stdout);
        free(file);
    }
    /* Price rows (command 57) with three and one digits. The debt row
       (command 56) is excluded: see open_face. */
    static const struct { uint8_t row, variant, price; } cases[]={{5,2,207},{10,5,9},{7,0,40}};
    putchar((int)(sizeof cases/sizeof *cases));
    for (unsigned r=0;r<sizeof cases/sizeof *cases;++r) {
        unsigned row=cases[r].row;
        if (!game_init(42)) return 4;
        world.sites[0].region=(uint8_t)(2*cases[r].variant);
        world.location=(uint16_t)site_offset(&world.sites[0]);
        world.trade_price=cases[r].price;
        world.smuggler_debt=0;
        session.action=0;
        portrait_action(gestures[row].phrase);
        if (session.action_detail!=row) return 5;
        memset(frame,0,sizeof frame);
        if (!portrait_open(13,-1,0,0,frame,colors)) return 6;
        putchar(row);
        putchar(cases[r].variant);
        put_word(gestures[row].phrase);
        put_word(world.trade_price);
        put_word(world.smuggler_debt);
        for (unsigned tick=1;tick<=TICKS;++tick) {
            if (portrait_step(tick*80,frame,colors)<0) return 7;
            put_word(random_masked_state());
            put_word(session.action);
            fwrite(frame,1,320*152,stdout);
        }
        /* One frame per call at the 12-tick spacing of 19B6E. */
        for (unsigned k=0;;++k) {
            int more=portrait_finish_action(k*60,frame,colors);
            putchar(1);
            fwrite(frame,1,320*152,stdout);
            if (!more) break;
            if (k>64) return 8;
        }
        putchar(0);
        put_word(session.action);
        /* Continue the idle timer for a few ticks, then align. */
        for (unsigned tick=1;tick<=5;++tick)
            if (portrait_step((TICKS+tick)*80,frame,colors)<0) return 9;
        if (!portrait_align(frame)) return 10;
        put_word(random_masked_state());
        fwrite(frame,1,320*152,stdout);
        portrait_close();
    }
    archive_close();
    return ferror(stdout);
}

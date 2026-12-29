/* Emit the native flight film stream for check_flight_stream.py.

   The probe includes flight.c for its static film. Each scenario on
   the command line is four arguments: the kind (c cruise, s SIET or
   p PALACE approach), the base film 487E, the cruise IRQs and a comma
   list of events <irq><op>[value]: T sets the terrain that 14EC6
   sees after each IRQ, R restarts the film as 150A5 does and M resumes
   it as 137F4 does. The cruise opens the film at frame zero as 137FF
   does and advances one frame per IRQ through advance_film; an
   approach then calls flight_approach once per IRQ until it ends.

   After every IRQ a record holds tag 1, DC00, DC02, DBE8, DBEA,
   movie_finished, 4728 and the CRC-32 of the DBD6 page. A scenario
   ends with tag 0 and 46E0. */
#include "../src/flight.c"
#include "init.h"
#include "state.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned view_palette[256];

static uint32_t crc32(const uint8_t *p,size_t n)
{
    uint32_t crc=0xffffffffu;
    while (n--) {
        crc^=*p++;
        for (int k=0;k<8;++k) crc=crc>>1^(0xedb88320u&(0u-(crc&1)));
    }
    return ~crc;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_irq(void)
{
    uint32_t crc=crc32(back,sizeof back);
    putchar(1);
    put_word(runtime.films.current);
    put_word(runtime.films.next);
    put_word(film.frame);
    put_word(movie_queued(&film));
    putchar(movie_finished(&film));
    putchar(session.flight_map);
    put_word(crc&0xffff);
    put_word(crc>>16);
}

/* The event list entry for this IRQ, if any. */
static const char *event(const char *list,unsigned irq,char *op,unsigned *value)
{
    while (list && *list) {
        char *end;
        unsigned at=(unsigned)strtoul(list,&end,10);
        *op=*end;
        *value=(unsigned)strtoul(end+1,&end,10);
        list=*end==',' ? end+1 : end;
        if (at==irq) return list;
    }
    return NULL;
}

static int scenario(char kind,unsigned base,unsigned irqs,const char *events)
{
    close_flight_film();
    reset_flight_view();
    memset(back,0,sizeof back);
    route=1;
    session_tail.flight_film=(uint16_t)base;
    session.flight_map=0;
    session.room_state=5;
    world.current_type=kind=='p' ? 32 : kind=='f' ? 40 : 1;     /* 5E4F: 7, 9 */
    unsigned terrain=0, frame=0;
    if (advance_film(frame)<=0) return 0;                  /* 137FF */
    for (unsigned irq=1;irq<=irqs;++irq) {
        if (advance_film(++frame)<=0) return 0;            /* 14F0C */
        put_irq();
        char op;
        unsigned value;
        for (const char *at=events;(at=event(at,irq,&op,&value))!=NULL;) {
            if (op=='T') terrain=value;
            if (op=='R') flight_restart_film(frame*flight_frame_ms());  /* 150A5 */
            if (op=='M') {                                 /* 137F4 */
                flight_resume();
                flight_restart_film(frame*flight_frame_ms());
            }
        }
        flight_next_clip(terrain);
    }
    if (kind!='c') {
        int result;
        do {
            result=flight_approach(page,view_palette,++frame*FLIGHT_FRAME_MS); /* 1488A */
            if (result<0) return 0;
            put_irq();
        } while (result);
    }
    putchar(0);
    putchar(session.room_state);
    return 1;
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    flight_preload();                                      /* 147CE 1CE53 */
    for (int a=1;a+3<argc;a+=4)
        if (!scenario(argv[a][0],(unsigned)atoi(argv[a+1]),(unsigned)atoi(argv[a+2]),argv[a+3]))
            return 2;
    flight_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

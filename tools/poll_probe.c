/* Emit native cases for tools/check_poll.py: 12B2A
   poll_location_messages and 12AD8 local_message where DOS takes no
   action, in the palace communications room (site 1, room 8). Each case
   (a case byte, 0 ending the trace) enters the room through
   initial_game_view from a new game, then sets a gate (46D9, 4774, 11C9
   or FB), the stage, the oldest location message (event, speaker and
   site), the count 1190, the room's speakers 12, an attack 2B and the
   age CE7A-DC5A: below 50 ticks, or a speaker 12AD8 finds away with the
   age in 12B8F's quiet windows 96h..F9h and 15Eh..1C1h. Then 12 cases
   each of 12BA1 (stage 14h), the 12B90 signal windows and the 12B63
   local report, which runs through play_notification so that the line
   and 13542's 193DF follow, and 12 of 12BD2, a speaker away with the age
   from 1C2h and no attack, also through
   play_notification: 12C92, the line, the 0BB8-tick wait on the IRQ
   clock (the hook runs time_interrupt) and 1189A(6). The trace is the case byte, the states
   (DS:0000..3CBB, the session and its tail 46D6..487F, the page and the
   DAC) before and after initial_game_view, the state, the random states
   D824..D829, CE7A, DC5A and the dialogue script before message_poll,
   and the same after it. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "console.h"
#include "init.h"
#include "intro.h"
#include "transmission.h"
#include "messages.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { ACTING=12, CASES=120+4*ACTING };

static uint8_t held[4*(0x3cbc+sizeof(Session)+sizeof(SessionTail)+64000+768)+2*(10+sizeof script_data)];
static size_t used;

static void put(const void *data,size_t n)
{
    memcpy(held+used,data,n);
    used+=n;
}

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    put(ds,sizeof ds);
    put(&session,sizeof session);
    put(&session_tail,sizeof session_tail);
    put(page,64000);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    put(dac,sizeof dac);
}

/* The random states D824, D826 and D828, CE7A and DC5A, then the
   dialogue script at DS:AA76. */
static void put_seeds(void)
{
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state(),
        (uint16_t)runtime.ticks,runtime.message_time};
    put(words,sizeof words);
    put(script_data,sizeof script_data);
}

/* No window: wait_irq's guard advances CE7A one tick per wait, except
   in 12BD2, where the IRQ also counts down the phase (46DB). */
static int irq;

static void tick(void)
{
    if (irq) time_interrupt(1,1);
}

static int start(void)
{
    static World initial;
    static uint8_t script[sizeof script_data];
    static int saved;
    if (!saved) { initial=world; memcpy(script,script_data,sizeof script); saved=1; }
    else { world=initial; memcpy(script_data,script,sizeof script); }
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=0x100;
    return 1;
}

static uint32_t seed=12345;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>16)%n;
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    play_set_waits(&hooks);
    static Interface initial_ui;
    initial_ui=ui;
    for (unsigned c=0;c<CASES;++c) {
        ui=initial_ui;
        runtime.pointer_x=runtime.pointer_y=0;
        if (!start()) return 2;
        set_start_location((unsigned)world.sites[0].type<<8|8u,1u<<8|128u);
        world.last_site=world.location;
        world.current_view=0xff;
        used=0;
        put_state();
        if (!initial_game_view()) return 3;
        put_state();
        unsigned kind=c<120 ? c%6 : 6+(c-120)/ACTING;
        unsigned actor=rnd(16), event=1+rnd(14);
        uint16_t site=rnd(2) ? world.location : (uint16_t)(0x100+0x1c*rnd(70));
        world.stage=(uint8_t)(21+rnd(179));
        world.location_message_count=(uint8_t)(1+rnd(10));
        world.location_message_flag=1;
        for (unsigned i=0;i<world.location_message_count;++i) {
            uint8_t *p=world.location_messages+4*i;
            p[0]=(uint8_t)(i ? 1+rnd(14) : event);
            p[1]=(uint8_t)(i ? rnd(16) : actor);
            p[2]=(uint8_t)(i ? 0 : site);
            p[3]=(uint8_t)(i ? 0 : site>>8);
        }
        world.present=(uint16_t)(rnd(65536)&~(1u<<actor));
        world.battle=0;
        unsigned age=rnd(2) ? 150+rnd(100) : 350+rnd(100), gate;
        switch (kind) {
        case 0: session.defeat=(uint8_t)(1+rnd(255)); age=rnd(2000); break;
        case 1: session.scripted_scene=(uint8_t)(1+rnd(255)); age=rnd(2000); break;
        case 2: world.flight=(uint8_t)(1+rnd(255)); age=rnd(2000); break;
        case 3:
            if (rnd(2)) world.stage=(uint8_t)rnd(20);
            else world.location_message_count=0;
            world.present|=(uint16_t)(1u<<actor);
            age=rnd(2000);
            break;
        case 4: age=rnd(50); world.present|=(uint16_t)(rnd(2)<<actor); break;
        case 6:
            /* 12BA1: stage 14h; 11071 queues event 1 as the only record, and
               the 12B2A of 12BC4 then sees the age less 3B6h. */
            world.stage=20;
            gate=rnd(8);
            world.followers=gate==0 ? (uint16_t)(1+rnd(65535)) : 0;
            world.current_type=(uint8_t)(gate==1 ? rnd(255) : 255);
            world.present=0;
            world.location_message_count=0;
            /* 12BC7 polls until EA is FFh, as a line's end leaves it; from
               a new game's 0 the loop runs until the event 1 report. */
            world.contact_mode=255;
            age=gate==2 ? rnd(1000) : 1100+rnd(100);
            break;
        case 7:
            /* 12B90: the speaker is away, no attack, the age in a signal
               window 32h..95h or FAh..15Dh. */
            age=rnd(2) ? 50+rnd(100) : 250+rnd(100);
            break;
        case 8:
            /* 12B63: the speaker is here, a chief for this site. */
            world.present|=(uint16_t)(1u<<actor);
            if (actor==15) {
                world.location_messages[2]=(uint8_t)world.location;
                world.location_messages[3]=(uint8_t)(world.location>>8);
            }
            age=50+rnd(2000);
            break;
        case 9:
            /* 12BD2: the speaker is away, the age from 1C2h. */
            age=450+rnd(2000);
            break;
        default:
            /* A chief reporting on another site is away though present. */
            if (rnd(2)) {
                world.location_messages[1]=15;
                world.present|=1u<<15;
                if (site==world.location) world.location_messages[2]^=0x1c;
            }
            break;
        }
        runtime.ticks=(uint16_t)rnd(65536);
        runtime.message_time=(uint16_t)(runtime.ticks-age);
        put_state();
        put_seeds();
        DialogueLine said;
        irq=kind==9;
        int result=kind>=8 ? play_notification() : message_poll(&said);
        irq=0;
        if (result<0 || (result && kind<8)) return 4;
        put_state();
        put_seeds();
        message_finish();
        session.defeat=session.scripted_scene=0;
        world.flight=0;
        putchar((int)c+1);
        fwrite(held,1,used,stdout);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

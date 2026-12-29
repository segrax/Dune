/* Emit native cases for tools/check_toggle.py: 11860 initial_game_view
   and 10FC5 play_fight from a new game at a site. Each case is the op,
   the state before (DS:0000..3CBB, DS:46D6..4725 from the session, the
   page and the DAC) and after the call. Op 11 enters room 1 of the site
   (FB FFh, as play_new leaves it), op 12 the map (FB 1), op 13 room 1
   from the map that enter_dune_map opened, with the state on the map
   between. Op 14 is 10FC5 in room 1, the random states following the
   state before and after. Ops 15 and 16 are described in main; op 16's
   states are followed by session 4726..47CD and the random states. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include "intro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    fwrite(&session,1,0x50,stdout);
    fwrite(page,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
}

/* Session bytes 4726..47CD for op 15, past put_state's. */
static void put_entry(void)
{
    fwrite((const uint8_t *)&session+0x50,1,0xa8,stdout);
}

/* The random states D824, D826 and D828. */
static void put_seeds(void)
{
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state()};
    fwrite(words,1,sizeof words,stdout);
}

/* The phase clock stands still, as check_toggle.py runs DOS without
   IRQ 0, except for op 16, where each wait is one IRQ 0 (1EF84). */
static int irq_clock;

static void tick(void)
{
    if (irq_clock) time_interrupt(1,1);
}

static int start(unsigned site)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=(uint16_t)(0x100+28*(site-1));
    return 1;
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
    static const unsigned sites[]={1,5,12,26,48,70};
    for (int op=11;op<=14;++op)
        for (size_t i=0;i<sizeof sites/sizeof sites[0];++i) {
            if (!start(sites[i])) return 2;
            /* The room cases stand in room 1 of the site. */
            if (op!=12) set_start_location((unsigned)world.sites[sites[i]-1].type<<8|1u,
                                           sites[i]<<8|128u);
            world.last_site=world.location; /* 1150, as on arrival */
            world.current_view=op==12 ? 1 : 0xff;
            if (op==14) { /* 10FC5: a held fight (site flag 2), a refreshed one, none */
                world.current_view=1;
                if (i%3==0) world.sites[sites[i]-1].flags|=2;
                world.battle=(uint8_t)(i%3!=2);
            }
            putchar(op);
            put_state();
            if (op==14) put_seeds();
            if (op==13) {
                if (!enter_dune_map(0)) return 3;
                put_state();
            }
            if (op==14 ? !play_fight() : !initial_game_view()) return 4;
            put_state();
            if (op==14) put_seeds();
        }
    /* Op 15 is 12DB1 enter_location from room 1 after initial_game_view:
       as left, with another sky (46E0), a step without the sun (4735
       sign, count 21), a pending reaction (47A7), a fight (2B) and
       a step into the desert (8 FFh), alone and with actor 4. */
    for (unsigned variant=0;variant<7;++variant)
        for (size_t i=0;i<2;++i) {
            unsigned site=sites[2*i];
            if (!start(site)) return 2;
            set_start_location((unsigned)world.sites[site-1].type<<8|1u,site<<8|128u);
            world.last_site=world.location;
            world.current_view=0xff;
            if (!initial_game_view()) return 4;
            if (variant==1) session.room_state^=1;
            if (variant==2) session.journey_count=128|21;
            if (variant==3) session.reaction=1;
            if (variant==4) world.battle=1;
            if (variant>=5) { /* a walk east, the site out of sight: the
                                 machine's MAP has no site bits */
                const Site *s=&world.sites[site-1];
                actors_relocate(s->longitude+8u,(uint8_t)s->latitude|0x4000u);
                travel_harvesters();            /* the step's 14E12 */
                if (variant==6) { /* actor 4 met there: 12E94's face */
                    Actor *a=&world.actors[4];
                    a->room=world.room; a->type=world.type;
                    a->mode=world.mode; a->site=world.site;
                    a->flags&=(uint8_t)~0x40;
                }
            }
            putchar(15);
            put_state();
            put_entry();
            if (!enter_location()) return 5;
            put_state();
            put_entry();
        }
    /* Op 16 is 12E52 finish_location_entry called directly after op 15's
       entry, with IRQ 0: in room 1 (117E6), with a scene (4774), in the
       desert alone and with actor 4's face (12E94 1978E), with a pending
       reaction 135AD clears, with 47A6 clear and nobody to react (135C8,
       136EE), and at a sun step (4735 94h, 13723's 100h-tick hold, 137AA
       12DB1) alone and with actor 4 there. */
    for (unsigned variant=0;variant<8;++variant)
        for (size_t i=0;i<2;++i) {
            unsigned site=sites[2*i];
            if (!start(site)) return 2;
            set_start_location((unsigned)world.sites[site-1].type<<8|1u,site<<8|128u);
            world.last_site=world.location;
            world.current_view=0xff;
            if (!initial_game_view()) return 4;
            if (variant>=2) {
                const Site *s=&world.sites[site-1];
                actors_relocate(s->longitude+8u,(uint8_t)s->latitude|0x4000u);
                travel_harvesters();
            }
            session.scripted_scene=0;                   /* play_new keeps variant 1's */
            if (!enter_location()) return 5;
            session.skip_reactions=0xff;                /* as 12DBA leaves it */
            if (variant==1) session.scripted_scene=1;
            if (variant==3 || variant==4 || variant==7) {
                Actor *a=&world.actors[4];
                a->room=world.room; a->type=world.type;
                a->mode=world.mode; a->site=world.site;
                a->flags&=(uint8_t)~0x40;
                session.first_room_actor=(uint16_t)(0xfd8+4*sizeof(Actor));
            }
            if (variant==4) session.reaction=1;
            if (variant==5) session.skip_reactions=0;
            if (variant>=6) session.journey_count=0x94;
            putchar(16);
            put_state();
            put_entry();
            put_seeds();
            irq_clock=1;
            int ok=finish_location_entry();
            irq_clock=0;
            if (!ok) return 6;
            put_state();
            put_entry();
            put_seeds();
        }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

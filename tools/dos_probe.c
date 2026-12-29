#include "archive.h"
#include "combat.h"
#include "init.h"
#include "location.h"
#include "messages.h"
#include "portrait.h"
#include "play.h"
#include "room.h"
#include "state.h"
#include "stars.h"
#include "story.h"
#include "travel.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Stream fixture data in the order consumed by check_dos.py. */
int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42)) return 1;
    const char *files[] = {"DNVGA.HSQ", "SKY.HSQ", "SKYDN.HSQ", "INTDS.HSQ",
                           "LETO.HSQ", "JESS.HSQ", "FRM2.HSQ", "PAUL.HSQ", "STARS.HSQ"};
    for (size_t i=0; i<sizeof files/sizeof *files; ++i) {
        size_t size;
        unsigned char *file=archive_load(files[i], &size);
        if (!file) return 2;
        uint32_t length=(uint32_t)size;
        fwrite(&length,4,1,stdout);
        fwrite(file,1,size,stdout);
        free(file);
    }
    for (int desert=0; desert<=1; ++desert)
        for (int opening=0; opening<=1; ++opening)
            for (int bank=8; bank<=40; ++bank) {
                unsigned palette[256];
                for (int i=0;i<256;++i) palette[i]=0x454545;
                ui.opening=(uint8_t)opening;
                if (!room_sky(palette,bank,desert)) return 3;
                fwrite(palette,sizeof palette,1,stdout);
            }
    for (int test=0;test<4;++test) {
        static uint8_t page[320*152], backdrop[320*152];
        for (int i=0;i<320*152;++i) page[i]=(uint8_t)(i*7+i/320);
        memcpy(backdrop,page,sizeof backdrop);
        portrait_background(backdrop,page,80*test,113*test/3);
        fwrite(backdrop,sizeof backdrop,1,stdout);
    }
    for (unsigned i=0;i<2048;++i) {
        uint16_t arg=(uint16_t)(i*239);
        uint16_t values[]={random_masked(arg),random_word(),random_range(arg)};
        fwrite(values,sizeof values,1,stdout);
        world.spice_stockpile=arg;
        world.emperor_demand=(uint16_t)(i*71);
        world.shipment_flags=255;
        uint16_t amounts[4];
        shipment_options(amounts);
        fwrite(amounts,sizeof amounts,1,stdout);
        putchar(world.shipment_flags);
        int16_t bearing=(int16_t)travel_bearing(i, (int)(i%199)-99, arg, (int)(arg%199)-99);
        fwrite(&bearing,sizeof bearing,1,stdout);
    }
    static uint8_t frame[64000];
    static unsigned colors[256];
    if (!state_init() || !location_desert(frame,colors)) return 4;
    fwrite(frame,1,320*152,stdout);
    for (int i=0;i<320*152;++i) {
        unsigned color=colors[frame[i]];
        putchar((color>>18)&63);
        putchar((color>>10)&63);
        putchar((color>>2)&63);
    }
    for (int i=0;i<63;++i) {
        memset(frame,0,sizeof frame);
        if (!stars_draw(frame,colors,i<33 ? i : 0,i<33 ? -1 : i-33)) return 8;
        fwrite(frame,1,320*152,stdout);
    }
    if (!game_init(42)) return 5;
    const int actors[]={0,1,15,17};
    for (size_t i=0;i<sizeof actors/sizeof *actors;++i) {
        memset(frame,0,sizeof frame);
        int ok=actors[i]==15 ? portrait_troop(4,0,0,frame,colors) :
                               portrait_open(actors[i],-1,0,0,frame,colors);
        if (!ok) return 6;
        for (unsigned tick=1;tick<=96;++tick) {
            if (portrait_step(tick*80,frame,colors)<0) return 7;
            uint16_t seed=random_masked_state();
            fwrite(&seed,sizeof seed,1,stdout);
            fwrite(frame,1,320*152,stdout);
        }
    }
    portrait_close();
    /* The last 256 cases put Paul with one depleted defending troop. */
    for (unsigned i=0;i<768;++i) {
        memset(&world,0,sizeof world);
        world.stage=(uint8_t)(88+i%20);
        world.location=(uint16_t)site_offset(&world.sites[i%2 ? 3 : 4]);
        world.ecology_active=(i>>1)&1;
        world.sites[3].first_troop=1;
        world.stationed_allies=2;
        for (unsigned j=0;j<4;++j) {
            Troop *p=&world.troops[j];
            p->id=(uint8_t)(j+1);
            p->next=(uint8_t)(j<3 ? j+2 : 0);
            p->location=(uint16_t)site_offset(&world.sites[3]);
            p->flags=j<2 ? 0 : 128;
            p->task=j<2 ? 6 : 0x8d;
            p->gear=(uint8_t)((i*(j+3))&0x38);
            p->population=(uint8_t)(140+(i+17*j)%58);
            p->morale=(uint8_t)((13*i+7*j)%101);
            p->skill[1]=(uint8_t)(40+(i*7+j*5)%61);
        }
        if (i>=512) {
            world.location=world.troops[0].location;
            world.sites[3].flags=2;
            world.charisma=(uint8_t)(i%200+1);
            world.troops[0].population=1;
            world.troops[0].gear=0;
            world.troops[0].skill[1]=0;
            world.troops[1].task=38;
            world.stationed_allies=1;
        }
        session.defeat=0;
        uint16_t seeds[]={random_masked_state(),random_word_state()};
        fwrite(seeds,sizeof seeds,1,stdout);
        fwrite(&world,sizeof world,1,stdout);
        combat_round((uint16_t)troop_offset(&world.troops[0]));
        fwrite(&world,sizeof world,1,stdout);
        seeds[0]=random_masked_state();
        seeds[1]=random_word_state();
        fwrite(seeds,sizeof seeds,1,stdout);
        putchar(session.defeat);
    }
    if (!state_init()) return 9;
    /* End the reminder list immediately to isolate the stage handlers. */
    unsigned reminder=dialogue.bytes[270]+256u*dialogue.bytes[271];
    if (reminder+2>dialogue.size) return 10;
    memset(script_data+reminder,255,2);
    const uint8_t stages[]={1,4,8,12,16,20,28,32,40,44,48,52,56,64,68,72,76,80,84,88,92,96};
    for (size_t i=0;i<sizeof stages;++i) {
        world.story_flags|=1;
        session.scene=0;
        putchar(stages[i]);
        fwrite(&world,sizeof world,1,stdout);
        story_step(stages[i]);
        fwrite(&world,sizeof world,1,stdout);
        fwrite(&session.scene,2,1,stdout);
    }
    /* 17847. Include both assigned and unclaimed stock at the site.
       The second troop may already be carrying the last harvester. */
    memset(&world,0,sizeof world);
    Site *base=world.sites;
    Troop *unit=world.troops;
    unit->id=base->first_troop=1;
    unit->next=2;
    unit->location=unit[1].location=(uint16_t)site_offset(base);
    unit[1].id=2;
    for (unsigned i=0;i<2048;++i) {
        unit->task=(uint8_t)(i&7);
        world.stage=(uint8_t)(3+((i>>3)&3));
        unit->status=i&32 ? 4 : 0;
        unit->progress=i&64 ? 2 : 0;
        base->type=i&128 ? 40 : 3;
        base->flags=i&256 ? 8 : 0;
        base->equipment[0]=i&512 ? 1 : 0;
        unit[1].gear=i&1024 ? 128 : 0;
        unit->gear=i%13==0 ? 16 : 0;
        /* The rows of 210A as check_dos.py seeds them at 2110. */
        ui.chief_menu[1].text=79;
        ui.chief_menu[2].text=78;
        ui.chief_menu[3].text=80;
        update_troop_command_flags(unit);
        putchar(world.stage);
        fwrite(base,sizeof *base,1,stdout);
        fwrite(unit,sizeof *unit,2,stdout);
        for (unsigned row=1;row<=3;++row) {
            uint16_t command=ui.chief_menu[row].text;
            fwrite(&command,sizeof command,1,stdout);
        }
    }
    for (unsigned i=0;i<512;++i) {
        unsigned id=i&15;
        world.present=i&64 ? 0x1000 : 0;
        world.story_flags=i&128 ? 16 : 0;
        world.actors[id].flags=(uint8_t)((i&48)<<2);
        world.actors[12].flags=(world.actors[12].flags&0xc0)|(i&256 ? 16 : 0);
        play_actor_commands(id);
        for (unsigned row=0;row<5;++row) {
            uint16_t command=(uint16_t)menu[row];
            fwrite(&command,sizeof command,1,stdout);
        }
    }
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

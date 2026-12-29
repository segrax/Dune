#include "archive.h"
#include "combat.h"
#include "init.h"
#include "world.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Keep Paul at the palace. The other location has one attacking troop,
   a companion unit or prisoners, and one to four depleted defenders. */
static Site *battlefield(unsigned i)
{
    memset(&world,0,sizeof world);
    memset(&session,0,sizeof session);
    world.stage=104;
    world.combat_cycle=(uint16_t)(i>>1);
    world.ticks=(uint16_t)(i*23+8);
    world.charisma=(uint8_t)(1+i*11%200);
    world.story_flags=(i>>3)&1;
    world.location=(uint16_t)site_offset(&world.sites[0]);
    world.site_end=world.troop_end=0xff;
    world.actors[1].flags=world.actors[2].flags=2;
    for (unsigned j=0;j<70;++j) {
        world.sites[j].region=(uint8_t)(1+j%12);
        world.sites[j].spice=(uint8_t)(j*19);
        if (j<((i>>4)&3)) world.sites[j].type=42;
    }
    for (unsigned j=0;j<67;++j) {
        world.troops[j].id=(uint8_t)(j+1);
        world.troops[j].task=0xa0;
    }
    Site *site=&world.sites[i>=384 ? 1 : 3];
    site->region=(uint8_t)(1+i%12);
    site->longitude=(uint16_t)(i*937);
    site->latitude=(int16_t)((int)(i*23%181)-90);
    site->flags=2;
    site->type=i&1 ? 42 : 2;
    site->first_troop=1;
    memset(site->equipment,4,sizeof site->equipment);
    site->equipment[5]=(uint8_t)(i%16);
    unsigned count=3+((i>>6)&3);
    for (unsigned j=0;j<count;++j) {
        unsigned id=j<2 ? j+1 : j+2; /* leave the prospectors at home */
        Troop *t=&world.troops[id-1];
        t->next=(uint8_t)(j+1==count ? 0 : id==2 ? 4 : id+1);
        t->slot=(uint8_t)(j<2 ? j+1 : j+7);
        t->location=(uint16_t)site_offset(site);
        t->task=j>=2 ? 0x8d : j && (i&4) ? 0x26 : 6;
        t->flags=j>=2 ? 128 : 0;
        t->gear=j ? (i*13+j*3)&0x3c : 60;
        t->population=j>=2 ? 1 : 200;
        t->morale=j ? (uint8_t)(5+i%96) : 100;
        t->skill[1]=j ? (uint8_t)(i%96) : 95;
    }
    world.stationed_allies=(i&4) ? 1 : 2;
    if (i>=256 && i<384) {
        /* Test an enemy takeover with one active defender and an actor
           whose room needs to be updated if the site becomes a fort. */
        world.discovered_sietches=20;
        world.stationed_allies=1;
        world.troops[1].task=0x26;
        world.troops[0].population=1;
        world.troops[0].skill[1]=0;
        world.troops[0].gear=0;
        world.actors[7].mode=0x80;
        world.actors[7].site=4;
        world.actors[7].room=2;
        world.actors[7].type=site->type;
        for (unsigned j=3;j<=count;++j) {
            world.troops[j].population=200;
            world.troops[j].skill[1]=90;
        }
    } else if (i>=384)
        world.final_assault_stage=6;
    /* When seven allied slots are full, appending the
       converted defender as an eighth allied troop must fail cleanly. */
    if (i<256 && (i&32)) {
        unsigned next=world.troops[1].next;
        world.troops[1].next=10;
        for (unsigned j=0;j<5;++j) {
            Troop *t=&world.troops[9+j];
            t->slot=(uint8_t)(j+3);
            t->location=(uint16_t)site_offset(site);
            t->task=0x26;
            t->population=100;
            t->morale=40;
            t->next=(uint8_t)(j==4 ? next : j+11);
        }
    }
    if (i<256 && (i&16)) {
        /* A captive prospector has its own release handler at 175E3. */
        Troop *p=&world.troops[2];
        p->next=world.troops[1].next;
        world.troops[1].next=3;
        p->task=0x21;
        p->slot=8;
        p->location=(uint16_t)site_offset(site);
        p->population=40;
        p->morale=70;
    }
    if (i<384 && (i&8)) {
        /* A troop at another site also receives morale changes. */
        Troop *remote=&world.troops[20];
        world.sites[6].first_troop=remote->id;
        remote->location=(uint16_t)site_offset(&world.sites[6]);
        remote->slot=1;
        remote->task=4;
        remote->morale=(uint8_t)(i%20);
        remote->population=40;
    }
    return site;
}

static void round_trace(Site *site, uint32_t size)
{
    uint16_t offset=(uint16_t)site_offset(site);
    fwrite(&offset,sizeof offset,1,stdout);
    fwrite(&world,sizeof world,1,stdout);
    combat_round((uint16_t)troop_offset(&world.troops[0]));
    fwrite(&world,sizeof world,1,stdout);
    uint16_t state[]={random_masked_state(),random_word_state(),random_range(65535)};
    fwrite(state,sizeof state,1,stdout);
    putchar(session.defeat);
    fwrite(world_map,1,size,stdout);
}

/* tools/check_victory.py executes the same 1739E rounds with these
   initial conditions. The map and all three random streams persist. */
int main(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42)) return 1;
    uint32_t size=(uint32_t)world_map_size;
    fwrite(&size,sizeof size,1,stdout);
    fwrite(world_map,1,size,stdout);
    fwrite(latitude,sizeof latitude,1,stdout);
    for (unsigned i=0;i<400;++i)
        round_trace(battlefield(i),size);

    /* Reuse the resulting troop list, strengths, prisoners, equipment and
       status from one round to the next, without intervening clock events. */
    for (unsigned i=0;i<64;++i) {
        Site *site=battlefield(i);
        world.troops[1].task=0x26;
        world.stationed_allies=1;
        world.troops[0].population=(uint8_t)(110+i);
        world.troops[0].skill[1]=(uint8_t)(44+i%40);
        world.troops[0].gear=(uint8_t)((i<<2)&0x3c);
        world.troops[3].population=(uint8_t)(185-i);
        world.troops[3].skill[1]=(uint8_t)(70-i%30);
        world.troops[3].gear=(uint8_t)(((i^7)<<2)&0x3c);
        unsigned n=0;
        while (world.troops[0].task==6 && n<24) {
            ++n;
            round_trace(site,size);
        }
    }
    uint16_t end=0;
    fwrite(&end,sizeof end,1,stdout);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

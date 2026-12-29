#include "archive.h"
#include "economy.h"
#include "init.h"
#include "troops.h"
#include "text.h"
#include <stdlib.h>
#include "state.h"
#include "timegame.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static void mining_snapshot(void)
{
    uint16_t seed=random_word_state();
    fwrite(&world,sizeof world,1,stdout);
    fwrite(&seed,2,1,stdout);
    fwrite(&session.spice_remainder,2,1,stdout);
    putchar(session.display_flags);
    putchar(session.map_changes);
}

static void daily_snapshot(void)
{
    fwrite(&world,sizeof world,1,stdout);
    putchar(session.day_change);
    putchar(session.combat_flags);
    putchar(session.trail_color);
    putchar(session.morale_bonus);
    putchar(ui.selected_troop);
    fwrite(&session.gurney_site,2,1,stdout);
}

/* 16CAF dispatches both an active order and its blocked form by the
   same low nibble. Compare the whole update, including the scout RNG. */
static void order_trace(const World *initial)
{
    for (unsigned i=0;i<512;++i) {
        world=*initial;
        world.ticks=103;
        world.stage=104;
        world.charisma=100;
        ui.selected_troop=0;
        session.day_change=session.display_flags=0;
        for (unsigned j=0;j<67;++j) world.troops[j].task=0x80;
        /* At the nursery 16AD4 substitutes task 10 for a bare 8, but
           the blocked form 18h deliberately bypasses that substitution. */
        Site *place=&world.sites[i>=256 && (i&16) ? 62 : 2];
        Troop *unit=&world.troops[0];
        *unit=(Troop){.id=1,.slot=1,.population=100,.morale=80,
                      .location=(uint16_t)site_offset(place)};
        if (i<256) {
            place->first_troop=2;
            world.troops[1]=(Troop){.id=2,.next=1,.slot=2,.task=0x80,
                .flags=0x90,.location=unit->location,.population=80,.morale=65};
            unit->task=i&1 ? 0x15 : 5;
            unit->skill[1]=(uint8_t)((i>>1)%96);
            unit->started=(uint16_t)(world.ticks-((i>>1)*17)%70);
            unit->gear=32;
        } else {
            place->first_troop=1;
            place->flags=i&8 ? 0x20 : 0;
            place->type=1;
            place->vegetation=i&4 ? 255 : 3;
            place->equipment[6]=0;
            unit->task=i&1 ? 0x19 : 9;
            unit->morale=(uint8_t)(i*73);
            unit->gear=i&2 ? 2 : 0;
            unit->skill[0]=64;
        }
        daily_snapshot();
        uint16_t seed=random_word_state();
        fwrite(&seed,2,1,stdout);
        economy_update();
        daily_snapshot();
        seed=random_word_state();
        fwrite(&seed,2,1,stdout);
    }
}

/* 16E20. Use the real terrain and linked lists, including the rebuilding
   countdown, rival mining groups and prisoners at converted forts. */
static void daily_trace(const World *initial)
{
    static uint8_t terrain[0xc5f9];
    memcpy(terrain,world_map,sizeof terrain);
    fwrite(terrain,1,sizeof terrain,stdout);
    fwrite(latitude,1,sizeof latitude,stdout);
    fwrite(reciprocal,1,sizeof reciprocal,stdout);
    for (unsigned i=0;i<1024;++i) {
        world=*initial;
        Site *s=&world.sites[2];
        unsigned day=(i*47)&255;
        world.ticks=(uint16_t)(16*day);
        world.stage=104;
        session.day_change=i%17 ? 0xf0 : 0;
        session.combat_flags=session.morale_bonus=session.trail_color=0;
        session.display_flags=0;
        ui.selected_troop=i%7==0 ? 7 : 0;
        s->first_troop=1;
        s->type=i%3 ? 4 : 44;
        s->flags=i%3 ? (i%7==0) : 8;
        s->discovery=(uint8_t)(i%3 ? i%14 : day+i%5-2);
        const Site *origin=&world.sites[i%70];
        s->latitude=origin->latitude;
        s->longitude=origin->longitude;
        world.actors[0].site=3;
        world.actors[0].mode=128;
        world.actors[0].room=(uint8_t)(1+i%4);
        if (i%4==0) {
            world.site=3;
            world.mode=128;
            world.room=(uint8_t)(1+i%3);
            world.location=(uint16_t)site_offset(s);
        }
        for (unsigned j=0;j<6;++j) {
            Troop *u=&world.troops[j];
            u->id=(uint8_t)(j+1);
            u->next=j==5 ? 0 : (uint8_t)(j+2);
            u->slot=u->id;
            u->location=(uint16_t)site_offset(s);
            u->task=(uint8_t[]){0,0,4,1,8,0x80}[j];
            u->terrain=j&1 ? 0x80 : 0;
            u->flags=j==5 ? 0x80 : j==4 ? 0x20 : 0;
            u->morale=(uint8_t)((i+7*j)%56);
            u->last_day=(uint8_t)(day-i%19);
        }
        if (i<512) {
            memcpy(world_map,terrain,sizeof terrain);
            daily_snapshot();
            Troop *worker=i%5==0 ? &world.troops[1] : &world.troops[0];
            economy_daily_work(troop_offset(worker),site_offset(s));
            daily_snapshot();
            fwrite(world_map,1,sizeof terrain,stdout);
        } else {
            /* 16C6F. Exercise assignment, merging and fourth-day
               skill decay alongside a separate march. */
            session.day_change=0;
            world.ecology_active=(uint8_t)(i&1);
            for (unsigned j=0;j<67;++j) {
                Troop *u=&world.troops[j];
                u->task=j>=6 ? 128 : (uint8_t[]){0,2,2,4,8,2}[j];
                u->status=(uint8_t)((i*11+j*13)&0xe0);
                u->terrain=0;
                u->population=(uint8_t)(j==0 ? i%24 : 21+(i*7+j)%230);
                u->skill[0]=u->skill[1]=u->skill[2]=32;
                u->gear=(uint8_t)(i*31+j);
            }
            s->flags=0;
            s->type=1;
            /* 16CA7 and 16CD3 dispatch moving groups in a different
               order if a morale or disease flag has suspended work. */
            Troop *march=&world.troops[6];
            march->id=7;
            march->task=(uint8_t[]){0x40,0x60,0xc0,0xe0}[i%4];
            march->location=(uint16_t)site_offset(s);
            march->latitude=0;
            march->longitude=(uint16_t)(s->longitude+16384);
            march->terrain=i&4 ? 0x10 : 0;
            march->status=i&8 ? 4 : 0;
            march->gear=i&16 ? 64 : 0;
            world.combat_cycle=(uint16_t)(i*137);
            daily_snapshot();
            economy_update();
            daily_snapshot();
        }
    }
}

/* Day changes are disabled to isolate per-phase updates. */
static int trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    CHECK(text_init());
    size_t size;
    uint8_t *bank=archive_load("COMMAND1.HSQ",&size);
    CHECK(bank && size<65536);
    uint16_t bytes=(uint16_t)size;
    fwrite(&bytes,2,1,stdout);
    fwrite(bank,1,size,stdout);
    free(bank);
    World initial=world;
    session.day_change=0;
    for (unsigned i=0;i<3072;++i) {
        world=initial;
        Site *s=&world.sites[2];
        Troop *u=world.troops;
        s->first_troop=1;
        s->flags=i&4 ? 4 : 0;
        s->spice=(uint8_t)(i*19);
        world.stage=(uint8_t)(99+i%6);
        world.ecology_active=(i>>4)&1;
        session.gurney_site=i&8 ? (uint16_t)site_offset(s) : 0;
        world.assignment_ticks=(uint16_t)(i%47);
        for (unsigned j=0;j<4;++j) {
            Troop *t=u+j;
            t->id=(uint8_t)(j+1);
            t->next=j==3 ? 0 : (uint8_t)(j+2);
            t->location=(uint16_t)site_offset(s);
            t->task=(i&(32u<<j)) ? 4 : 0;
            t->morale=(uint8_t)((i*7+j)%101);
            t->skill[0]=(uint8_t)((i*13)%96);
            t->skill[1]=(uint8_t)((i*17+j*31)%96);
            t->terrain=i&(256u<<j) ? 64 : 0;
            t->progress=2;
            t->flags=13;
            t->gear=(uint8_t)(i*23);
            t->population=(uint8_t)(i*29);
            t->destination=i&2 ? 0 : (uint16_t)(i%123);
            t->amount=i&16 ? (uint16_t)(0xff00|(i%5)) : (uint16_t)(i*113);
        }
        if (i&1) u->task=4;
        if (i>=2048) {
            u->task=(uint8_t)(i&63);
            unsigned elapsed=i<2304 ? i%97 : (i*37)&0xffff;
            u->started=(uint16_t)(world.ticks-elapsed);
        }
        fwrite(&world,sizeof world,1,stdout);
        fwrite(&session.gurney_site,2,1,stdout);
        if (i>=2048) { CHECK(troop_select(1)); }
        else if (i&1) economy_train(u,s);
        else world.estimated_yield=economy_production(u,s,world.assignment_ticks);
        fwrite(&world,sizeof world,1,stdout);
        if (i>=2048 && world.occupation_age_text_id==115) {
            char phrase[64];
            CHECK(text_read(0,115,0,phrase,sizeof phrase)==1);
            fwrite(phrase,1,strlen(phrase)+1,stdout);
        }
    }
    for (unsigned i=0;i<2048;++i) {
        world=initial;
        Site *s=&world.sites[2];
        Troop *u=world.troops;
        s->first_troop=s->region=1;
        s->flags=i%11==0 ? 0 : i%29==0 ? 65 : 64;
        s->equipment[0]=1;
        s->spice=(uint8_t)(i*37);
        s->area=(uint8_t)(3+i%241);
        s->water=(uint8_t)(i%s->area);
        world.harvester_risk[0]=(uint8_t)(i*131);
        world.stage=(uint8_t)(50+i%56);
        world.ticks=(uint16_t)(16*i+(i%5 ? 1 : 2));
        world.story_flags=i%13!=0;
        world.combat_cycle=(uint16_t)(i*173);
        world.ecology_active=(i>>3)&1;
        world.spice_stockpile=(uint16_t)(65535-i%60);
        session.spice_remainder=(uint16_t)(i%10);
        session.display_flags=i&32 ? 64 : 0;
        session.map_changes=(uint8_t)i;
        u->id=1;
        u->location=(uint16_t)site_offset(s);
        u->task=i&16;
        u->morale=(uint8_t)((i*3)%101);
        u->skill[0]=(uint8_t)((i*13)%96);
        u->terrain=i%17==0 ? 16 : i&64;
        u->progress=i%7==0 ? 2 : 0;
        u->gear=i&1 ? 128 : i&2 ? 192 : 0;
        u->population=(uint8_t)(i*29);
        u->destination=(uint16_t)(i%117);
        u->amount=(uint16_t)(i*113);
        mining_snapshot();
        economy_mine(u,s);
        mining_snapshot();
    }
    CHECK(world_map_size==0xc5f9);
    daily_trace(&initial);
    order_trace(&initial);
    /* 185CC. Vary the first unavailable ally and the presence of a
       second candidate. Enemy arrivals and the first eight slots bypass
       reclamation, even if a disabled resident is present. */
    for (unsigned k=0;k<128;++k) {
        world=initial;
        Site *site=&world.sites[2];
        site->first_troop=1;
        for (unsigned i=0;i<10;++i) {
            Troop *u=&world.troops[i];
            u->id=(uint8_t)(i+1);
            u->next=(uint8_t)(i==9 ? 0 : i+2);
            u->slot=(uint8_t)(i+1);
            u->location=(uint16_t)site_offset(site);
            u->task=(i==(k&15) || (i==7 && (k&16))) ? 0x22 : 4;
            u->flags=(i==8 || (i==9 && (k&32))) ? 0x80 : 0;
        }
        if (k&64) {
            world.troops[0].slot=10;
            world.troops[9].slot=1;
        }
        fwrite(&world,sizeof world,1,stdout);
        troop_reclaim_slot(troop_offset(&world.troops[9]),site_offset(site));
        fwrite(&world,sizeof world,1,stdout);
    }
    text_close();
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(42) && state_init());
    if (argc==2 && !strcmp(argv[1],"--dos")) {
        int result=trace();
        game_shutdown();
        archive_close();
        return result;
    }
    time_reset();
    economy_location((uint16_t)site_offset(&world.sites[0]));
    CHECK(world.site_type == 0x20 && world.site_risk == 13 && world.site_flags == 16);
    CHECK(world.nearest_site.distance == 12 && world.nearest_site.site == site_offset(&world.sites[11]) && world.nearest_site.octant == 2);
    CHECK(world.force_ratio == 252);
    Site *place=&world.sites[2];
    economy_location((uint16_t)site_offset(place));
    CHECK(world.stationed_enemies == 3 && world.available_equipment == 0xc4 && world.force_ratio == 4);
    CHECK(world.hostile_strength==663);
    /* Place the first troop on an uncharted, spice-bearing site. */
    Troop *miner=&world.troops[0];
    uint16_t t=(uint16_t)troop_offset(miner);
    miner->task=1;
    miner->location=(uint16_t)site_offset(place);
    miner->started=2;
    miner->morale=64;
    miner->skill[0]=16;
    miner->gear=128;
    miner->population=100;
    place->flags=0;
    place->area=20;
    place->spice=192;
    CHECK(economy_work(t));
    time_advance(2);
    CHECK(miner->destination==4 && miner->amount==50);
    time_advance(2);
    CHECK(miner->amount==100 && miner->skill[0]==18 && (place->flags&0x40));
    miner->task=0;
    miner->destination=miner->amount=0;
    CHECK(economy_work(t));
    CHECK(economy_production(miner,place,0)==46);
    CHECK(miner->destination==46 && (miner->flags&12)==8);
    miner->destination=47;
    CHECK(economy_production(miner,place,0)==46 && (miner->flags&12)==4);
    CHECK(!world.spice_stockpile);
    time_advance(1);
    CHECK(world.spice_stockpile==4 && session.spice_remainder==6);
    CHECK(place->spice==190 && place->water==6);
    CHECK(miner->destination==46 && miner->amount==46);
    place->spice=0;
    CHECK(!economy_work(t) && (miner->task&16));
    CHECK(!economy_work(0xffff));
    game_shutdown();
    archive_close();
    return 0;
}

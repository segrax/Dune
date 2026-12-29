#ifndef DUNE_TEST_ACTIONS_H
#define DUNE_TEST_ACTIONS_H

#include <string.h>
#include "economy.h"

enum { NORTH, EAST, SOUTH, WEST, FOLLOW, RECRUIT, ORDERS, SPICE,
       TRAIN, SCOUT, ATTACK, SEARCH, NEXT, HARVESTER, ORNI, KNIFE, LASER, MODULE,
       ATOMICS, INSPECT_MODULES, SHIP, READ,
       WAIT_OUTSIDE, EVENING, WAIT, BATTLE, REPORT, OVERPOWER, TALK = 32, FLY = 64, RIDE = 144,
       EXPLORE = 256, CONTACT = 512, PHASES = 600, DISPATCH = 700, POLLS = 800 };
enum { LETO = TALK, JESSICA, HAWAT, DUNCAN, GURNEY, STILGAR, KYNES,
       CHANI, HARAH, MERCHANT = TALK+13, FREMEN, CHIEF };

/* At site 7 four chiefs already carry the four available modules.
   Inspect the remaining chiefs without requesting a nonexistent item. */
static int modules_in_use(void)
{
    if (!world.troop_id || world.troop_id>67) return 0;
    const Troop *chief=&world.troops[world.troop_id-1];
    const Site *site=site_at(chief->location);
    if (site!=&world.sites[6] || site->equipment[4]!=4 || (chief->gear&8)) return 0;
    unsigned assigned=0, count=0;
    for (unsigned id=site->first_troop;id;id=world.troops[id-1].next) {
        if (id>67 || ++count>67) return 0;
        if (world.troops[id-1].gear&8) ++assigned;
    }
    return assigned==4;
}

/* The arrows' shortest walk between two rooms of the current location,
   over its room links (actors_exit). Returns the number of moves. */
static size_t room_walk(unsigned from, unsigned to, int *out, size_t max)
{
    unsigned char previous[64], direction[64];
    unsigned queue[64], head=0, tail=0;
    memset(previous,0,sizeof previous);
    if (from>=64 || to>=64) return 0;
    previous[from]=255;
    queue[tail++]=from;
    while (head<tail && !previous[to]) {
        unsigned room=queue[head++];
        const RoomLink *link=room_link(world.type,room);
        for (unsigned d=0;link && d<4;++d) {
            int next=link->exits[d];
            if (next<=0 || next>=64 || previous[next]) continue;
            previous[next]=(unsigned char)room;
            direction[next]=(unsigned char)d;
            queue[tail++]=(unsigned)next;
        }
    }
    if (!previous[to]) return 0;
    size_t n=0;
    for (unsigned room=to;room!=from;room=previous[room]) ++n;
    if (n>max) return 0;
    size_t i=n;
    for (unsigned room=to;room!=from;room=previous[room]) out[--i]=direction[room];
    return n;
}

/* Walk to a companion in the palace, ask her to follow, and walk on to
   room END. 121FA chooses her room from the random stream. */
/* A troop that has arrived at a site and is not marching. */
static int troop_at_site(unsigned id, unsigned site)
{
    const Troop *t=&world.troops[id-1];
    return t->location==site_offset(&world.sites[site-1]) && !(t->task&0x40);
}

/* Contact a site and page through its troops to one chief. Standing at
   another sietch's entrance, ride home first if the Emperor is due. */
#define SELECT(stage,site,id) do { const int c_[]={CONTACT+(int)(site)}; \
    SETTLE(stage); \
    CHECK(journey(stage,c_,1)); \
    for (int k_=0;k_<31 && world.troop_id!=(id);++k_) ROUTE(stage,NEXT); \
    CHECK(world.troop_id==(id)); } while (0)

/* Event 10 lets a chief refuse an order (17BB9), as a troop whose
   work is blocked does. Wait a phase and ask again. */
#define ORDER(stage,site,id,action,job) do { \
    for (int o_=0;o_<8 && (world.troops[(id)-1].task&15)!=(job);++o_) { \
        if (o_) { ROUTE(stage,PHASES+1); SELECT(stage,site,id); } \
        ROUTE(stage,ORDERS,action); } \
    CHECK((world.troops[(id)-1].task&15)==(job)); } while (0)

/* Actions whose stage the route does not fix. */
enum { ANY_STAGE = 0xffff };
#define TRY(...) do { static const int a_[]={__VA_ARGS__}; \
    CHECK(journey(ANY_STAGE,a_,sizeof a_/sizeof a_[0])); } while (0)

/* Wait in the room, one phase at a time, until something happens. */
#define UNTIL(stage,cond,limit) do { \
    for (int u_=0;u_<(limit) && !(cond);++u_) ROUTE(stage,PHASES+1); \
    CHECK(cond); } while (0)

/* Pay the Emperor from the communications room (1F0E) and ride back
   to SITE. Paul starts outside, on the worm's sand; Duncan may lead him
   by his office (1218A), so walk back to the entrance by the map. */
#define PAY(stage,site) do { int po_[20]; size_t pn_=0; \
    ROUTE(stage,SOUTH,RIDE+1,NORTH,NORTH,WEST,SHIP); \
    CHECK(world.room==1 || (pn_=room_walk(world.room,1,po_,16))); \
    po_[pn_++]=SOUTH; po_[pn_++]=RIDE+(site); \
    CHECK(journey((stage),po_,pn_)); } while (0)

/* Whether to ride home and pay now: once the stock covers the demand,
   or else early on the day after it arrives. A short payment drops the
   reputation, and a second one in a row sets reputation 0, which ends
   the game at the next demand (124EE, 120A4). A day late is only a
   warning (120A4), two are defeat 7 above reputation 63, so the ride
   home starts as the day after the demand begins. */
static int pay_due(void)
{
    uint16_t late=(uint16_t)((world.ticks>>4)-world.spice_deadline);
    return (world.shipment_flags&16) && (world.spice_stockpile>=world.emperor_demand ||
        (late && late<0x8000));
}

/* Walk back to the entrance from any room and ride to DEST. */
#define LEAVE(stage,dest) do { int lv_[20]; size_t ln_=0; \
    CHECK(world.room==1 || (ln_=room_walk(world.room,1,lv_,16))); \
    lv_[ln_++]=SOUTH; lv_[ln_++]=RIDE+(dest); \
    CHECK(journey((stage),lv_,ln_)); } while (0)

/* Ride from HOME's entrance into SITE. While a fight there hides the
   exits (12FFB), ride back, wait and try again. */
#define ENTER(stage,home,site) do { \
    for (int e_=0;e_<16;++e_) { \
        ROUTE(stage,SOUTH,RIDE+(site)); \
        if (!world.battle) break; \
        ROUTE(stage,RIDE+(home),PHASES+2); } \
    CHECK(!world.battle); \
    ROUTE(stage,NORTH); } while (0)

/* Pay now if due while Paul stands at a sietch entrance (room 1), and
   ride back there. */
#define SETTLE(stage) do { if (pay_due() && world.room==1 && world.site!=1) { \
    unsigned settle_=world.site; PAY(stage,settle_); } } while (0)

/* Wait outside SITE until COND, riding home to pay the Emperor. */
#define AWAIT(stage,cond,limit,site) do { \
    for (int w_=0;w_<(limit) && !(cond);++w_) { \
        if (pay_due()) PAY(stage,site); else ROUTE(stage,PHASES+1); } \
    CHECK(cond); } while (0)

/* Scout the nearest hidden fort from FROM with troop ID, then storm it
   once the scout stands inside, Paul waiting at HOME. */
#define STORM(stage,from,id,fort,home) do { \
    SELECT(stage,from,id); \
    ORDER(stage,from,id,SCOUT,5); \
    AWAIT(stage,troop_at_site(id,fort),24,home); \
    SELECT(stage,fort,id); \
    ORDER(stage,fort,id,ATTACK,6); \
    AWAIT(stage,fallen(fort),96,home); } while (0)

/* Send troop ID from FROM to TO, asking again a phase later if the chief
   refuses (event 10). */
#define MARCH(stage,from,id,to) do { \
    for (int m_=0;m_<8 && world.troops[(id)-1].location!=site_offset(&world.sites[(to)-1]);++m_) { \
        if (m_) ROUTE(stage,PHASES+1); \
        SELECT(stage,from,id); \
        { const int d_[]={DISPATCH+(int)(to)}; CHECK(journey(stage,d_,1)); } } \
    CHECK(world.troops[(id)-1].location==site_offset(&world.sites[(to)-1])); } while (0)

/* Scout the nearest hidden fort from FROM with troop ID and wait, Paul
   outside HOME, until the scout stands inside. */
#define SCOUTED(stage,from,id,fort,home) do { \
    SELECT(stage,from,id); \
    ORDER(stage,from,id,SCOUT,5); \
    AWAIT(stage,troop_at_site(id,fort),24,home); } while (0)

/* Whether every troop of IDS stands inside SITE. */
static int troops_at(const unsigned *ids, size_t n, unsigned site)
{
    for (size_t i=0;i<n;++i)
        if (!troop_at_site(ids[i],site)) return 0;
    return 1;
}

/* One of the listed troops attacks at SITE (task 6). */
static int fighting(const unsigned *ids, size_t n, unsigned site)
{
    for (size_t i=0;i<n;++i)
        if (troop_at_site(ids[i],site) && world.troops[ids[i]-1].task==6) return 1;
    return 0;
}

/* Every listed troop has military skill LEVEL or better. */
static int drilled(const unsigned *ids, size_t n, unsigned level)
{
    for (size_t i=0;i<n;++i)
        if (world.troops[ids[i]-1].skill[1]<level) return 0;
    return 1;
}

/* Wait at SITE (Gurney's, where training aims at skill 160, 17298) for
   the listed troops to arrive, keep them training and wait until every
   one reaches skill LEVEL. */
#define DRILL(stage,site,level,...) do { \
    static const unsigned d_[]={__VA_ARGS__}; \
    const size_t nd_=sizeof d_/sizeof d_[0]; \
    AWAIT(stage,troops_at(d_,nd_,site),24,site); \
    for (size_t i_=0;i_<nd_;++i_) { \
        if ((world.troops[d_[i_]-1].task&15)==4) continue; \
        SELECT(stage,site,d_[i_]); \
        ORDER(stage,site,d_[i_],TRAIN,4); } \
    AWAIT(stage,drilled(d_,nd_,level),96,site); } while (0)

/* The site number troop ID stands at (or marches to). */
static unsigned troop_site(unsigned id)
{
    const Site *s=site_at(world.troops[id-1].location);
    return s && s>=world.sites && s<world.sites+70 ? (unsigned)(s-world.sites)+1 : 0;
}

/* Whether troop ID (0 for none) is an allied unit on the map that
   takes orders: troops.c's order check refuses tasks C0h, and a
   captive (20h) in a fort not yet freed. */
static int fielded(unsigned id)
{
    if (!id || id>67) return 0;
    const Troop *t=&world.troops[id-1];
    const Site *s=site_at(t->location);
    if ((t->flags&0x80) || (t->task&0xc0) || !t->population || !troop_site(id)) return 0;
    return !(t->task&0x20) || !((s->flags&2) || (s->type>=40 && !(s->flags&8)));
}

/* Troop ID if its skill is at least 64, else 0: in a long fight a
   unit below that may be taken captive (combat.c, 0x20, -4 charisma). */
static unsigned steady(unsigned id)
{
    return id && id<=67 && world.troops[id-1].skill[1]>=64 ? id : 0;
}

/* Steady troop ID if its population is at least 64, else 0: a unit
   struck down to none is taken captive (1751D, -4 charisma). */
static unsigned sturdy(unsigned id)
{
    return steady(id) && world.troops[id-1].population>=64 ? id : 0;
}

/* Whether known FORT has fallen: freed (flags 8) for two days, then a
   sietch again (combat_liberate), which a slow march may wait out. */
static int fallen(unsigned fort)
{
    return (world.sites[fort-1].flags&8) || world.sites[fort-1].type<0x28;
}

/* The first six different troops listed (0 for none) march on known FORT
   from wherever they wait and all attack together (the first order
   commits the others, 0x26; a weak fort may fall before every order is
   given), Paul waiting outside HOME, until the fort falls. With seven
   allied units inside, the freed defender would get slot 8 and retire
   (175EA convert_defender) instead of joining. A unit left waiting
   (job 2) has no dispatch row (17847) and stays out, as does one taken
   captive meanwhile in a fort retaken behind the march (174B6). */
#define STRIKE(stage,fort,home,...) do { \
    unsigned f_[]={__VA_ARGS__}; \
    size_t nf_=0; \
    for (size_t i_=0;i_<sizeof f_/sizeof f_[0];++i_) { \
        size_t j_=0; \
        while (j_<nf_ && f_[j_]!=f_[i_]) ++j_; \
        if (j_==nf_ && nf_<6 && fielded(f_[i_]) && \
            (world.troops[f_[i_]-1].task&15)!=2) f_[nf_++]=f_[i_]; } \
    { size_t kf_=0; \
      for (size_t i_=0;i_<nf_;++i_) if (fielded(f_[i_])) { \
          MARCH(stage,troop_site(f_[i_]),f_[i_],fort); f_[kf_++]=f_[i_]; } \
      nf_=kf_; } \
    AWAIT(stage,troops_at(f_,nf_,fort),32,home); \
    for (size_t i_=0;i_<nf_;++i_) { \
        if ((world.troops[f_[i_]-1].task&15)==6 || !fielded(f_[i_]) || \
            fallen(fort)) continue; \
        SELECT(stage,fort,f_[i_]); \
        ORDER(stage,fort,f_[i_],ATTACK,6); } \
    AWAIT(stage,fallen(fort),96,home); } while (0)

/* STRIKE FORT, then ride Paul out to it while the attack lasts: 16EFD
   adds 30 to the morale of units attacking where he stands, against
   the 40 it takes in stages 100 to 103. Paul waits at NEAR, whose
   ride costs one phase, and sets out once the first unit arrives and
   attacks (troops.c combat_arrive): the fight lasts a few phases, and
   he must not enter while no unit fights there (combat_refresh). */
#define STRIKE_LED(stage,fort,near,...) do { \
    unsigned f_[]={__VA_ARGS__}; \
    size_t nf_=0; \
    for (size_t i_=0;i_<sizeof f_/sizeof f_[0];++i_) { \
        size_t j_=0; \
        while (j_<nf_ && f_[j_]!=f_[i_]) ++j_; \
        if (j_==nf_ && nf_<6 && fielded(f_[i_]) && \
            (world.troops[f_[i_]-1].task&15)!=2) f_[nf_++]=f_[i_]; } \
    if (world.site!=(near)) LEAVE(stage,near); \
    { size_t kf_=0; \
      for (size_t i_=0;i_<nf_;++i_) if (fielded(f_[i_])) { \
          MARCH(stage,troop_site(f_[i_]),f_[i_],fort); f_[kf_++]=f_[i_]; } \
      nf_=kf_; } \
    AWAIT(stage,fallen(fort) || fighting(f_,nf_,fort),32,near); \
    if (!fallen(fort)) LEAVE(stage,fort); \
    AWAIT(stage,fallen(fort) || troops_at(f_,nf_,fort),32,fort); \
    for (size_t i_=0;i_<nf_;++i_) { \
        if ((world.troops[f_[i_]-1].task&15)==6 || !fielded(f_[i_]) || \
            fallen(fort)) continue; \
        SELECT(stage,fort,f_[i_]); \
        ORDER(stage,fort,f_[i_],ATTACK,6); } \
    AWAIT(stage,fallen(fort),96,fort); } while (0)

/* STRIKE_LED, then resolve the fight from outside the fort (row 154,
   17317): one draw against the force ratio settles all 16 passes.
   Once it has fallen, Paul goes in and rides back to HOME. */
#define STRIKE_BATTLE(stage,fort,home,...) do { \
    unsigned f_[]={__VA_ARGS__}; \
    size_t nf_=0; \
    for (size_t i_=0;i_<sizeof f_/sizeof f_[0];++i_) { \
        size_t j_=0; \
        while (j_<nf_ && f_[j_]!=f_[i_]) ++j_; \
        if (j_==nf_ && nf_<6 && fielded(f_[i_]) && \
            (world.troops[f_[i_]-1].task&15)!=2) f_[nf_++]=f_[i_]; } \
    { size_t kf_=0; \
      for (size_t i_=0;i_<nf_;++i_) if (fielded(f_[i_])) { \
          MARCH(stage,troop_site(f_[i_]),f_[i_],fort); f_[kf_++]=f_[i_]; } \
      nf_=kf_; } \
    AWAIT(stage,troops_at(f_,nf_,fort),32,home); \
    for (size_t i_=0;i_<nf_;++i_) { \
        if ((world.troops[f_[i_]-1].task&15)==6 || !fielded(f_[i_]) || \
            fallen(fort)) continue; \
        SELECT(stage,fort,f_[i_]); \
        ORDER(stage,fort,f_[i_],ATTACK,6); } \
    if (!fallen(fort)) { \
        LEAVE(stage,fort); \
        if (world.battle) ROUTE(stage,BATTLE); } \
    AWAIT(stage,fallen(fort),96,fort); \
    if (world.location==site_offset(&world.sites[(fort)-1])) { \
        ROUTE(stage,NORTH); \
        LEAVE(stage,home); } } while (0)

/* SCOUT finds FORT from FROM, then the troops listed STRIKE it. */
#define ASSAULT(stage,from,scout,fort,home,...) do { \
    SCOUTED(stage,from,scout,fort,home); \
    STRIKE(stage,fort,home,scout,__VA_ARGS__); } while (0)

/* Walk to the freed Fremen of a captured fort (1316E: room 2, or 3
   while it is still a fort), recruit them, and walk back to room 1.
   A captive Harkonnen held in the same room (actors.c, task 20h) puts
   OVERPOWER (156) where RECRUIT would be (190BD) until he is broken:
   the Fremen overpowers him (19584, once per visit), and Paul steps
   out and back in for the next try. */
#define ENLIST(stage) do { int w_[40]; size_t n_=0; \
    unsigned at_=2+(site_at(world.location)->type>=0x28); \
    CHECK(at_==world.room || (n_=room_walk(world.room,at_,w_,16))); \
    CHECK(journey((stage),w_,n_)); \
    for (int k_=0;k_<8 && (world.present&0x1000) && !(world.actors[12].flags&16);++k_) { \
        static const int o_[]={FREMEN,OVERPOWER}; \
        CHECK(journey((stage),o_,2)); \
        if (world.actors[12].flags&16) break; \
        n_=room_walk(at_,1,w_,16); \
        CHECK(n_); \
        size_t r_=room_walk(1,at_,w_+n_,16); \
        CHECK(r_); \
        CHECK(journey((stage),w_,n_+r_)); } \
    CHECK(!(world.present&0x1000) || (world.actors[12].flags&16)); \
    n_=0; w_[n_++]=FREMEN; w_[n_++]=RECRUIT; \
    size_t b_=room_walk(at_,1,w_+n_,16); \
    CHECK(b_); \
    CHECK(journey((stage),w_,n_+b_)); } while (0)

/* The defender a victory freed at SITE (finish_victory: task A0h). */
static unsigned freed_troop(unsigned site)
{
    for (unsigned i=0;i<67;++i)
        if (world.troops[i].task==0xa0 && troop_at_site(i+1,site)) return i+1;
    return 0;
}

/* Hand troop ID the weapons it lacks from the stock at SITE. A unit
   left waiting (job 2 hides the inventory row) is set training first. */
#define ARM(stage,site,id) do { uint8_t s_[7]; \
    SELECT(stage,site,id); \
    if ((world.troops[(id)-1].task&15)==2) ORDER(stage,site,id,TRAIN,4); \
    economy_equipment(&world.sites[(site)-1],s_); \
    unsigned g_=world.troops[(id)-1].gear; \
    if (!(g_&0x20) && s_[2]) ROUTE(stage,KNIFE); \
    if (!(g_&0x10) && s_[3]) ROUTE(stage,LASER); \
    if (!(g_&0x08) && s_[4]) ROUTE(stage,MODULE); \
    if (!(g_&0x04) && s_[5]) ROUTE(stage,ATOMICS); } while (0)

/* The weight of troop ID's weapons (1342D): population times twice
   its morale plus its military skill. */
static unsigned troop_base(unsigned id)
{
    const Troop *t=&world.troops[id-1];
    return (2u*t->morale+t->skill[1])*t->population;
}

/* ARM the listed troops at SITE, the heaviest first, so the scarce
   weapons multiply the most (1342D). */
#define ARMS(stage,site,...) do { \
    unsigned a_[]={__VA_ARGS__}; \
    const size_t na_=sizeof a_/sizeof a_[0]; \
    for (size_t j_=1;j_<na_;++j_) \
        for (size_t k_=j_;k_>0 && (!fielded(a_[k_-1]) || (fielded(a_[k_]) && \
             troop_base(a_[k_])>troop_base(a_[k_-1])));--k_) { \
            unsigned x_=a_[k_]; a_[k_]=a_[k_-1]; a_[k_-1]=x_; } \
    for (size_t j_=0;j_<na_;++j_) \
        if (fielded(a_[j_]) && troop_site(a_[j_])==(site)) ARM(stage,site,a_[j_]); } while (0)

/* Give troop ID at SITE a harvester from the site's stock if it has
   none (17F27 nets out the machines already in use). A crew a worm
   stopped (progress bit 2) has its inventory row disabled (17847). */
#define HARVEST(stage,site,id) do { uint8_t h_[7]; \
    SELECT(stage,site,id); \
    economy_equipment(&world.sites[(site)-1],h_); \
    if (!(world.troops[(id)-1].gear&0x80) && !(world.troops[(id)-1].progress&2) && h_[0]) \
        ROUTE(stage,HARVESTER); } while (0)

/* Give troop ID at SITE an ornithopter from the site's stock if it
   runs a harvester without one: worms then spare it (1714C). A
   stopped crew (job flag 16) shows no inventory. */
#define COVER(stage,site,id) do { uint8_t o_[7]; \
    economy_equipment(&world.sites[(site)-1],o_); \
    const Troop *u_=&world.troops[(id)-1]; \
    if ((u_->gear&0xc0)==0x80 && !u_->task && o_[1] && troop_site(id)==(site)) { \
        SELECT(stage,site,id); ROUTE(stage,ORNI); } } while (0)

/* Once troop LOCKED is released (the fort is liberated, 16E20), ride
   from HOME to FORT, recruit its freed defender, train and arm him. */
/* Ride to an independent sietch and recruit its Fremen (+1 charisma),
   paying the Emperor from there if due. */
#define VISIT(stage,site) do { LEAVE(stage,site); ROUTE(stage,NORTH); ENLIST(stage); \
    SETTLE(stage); } while (0)

/* Recruit the defender a victory freed at FORT, if any (+1 charisma),
   and train it there. Which garrison troop survives varies. */
#define JOIN(stage,fort) do { unsigned j_=freed_troop(fort); \
    if (j_) { ENLIST(stage); SELECT(stage,fort,j_); ORDER(stage,fort,j_,TRAIN,4); } } while (0)
#define FREE(stage,home,locked,fort) do { \
    AWAIT(stage,!(world.troops[(locked)-1].flags&32),64,home); \
    ROUTE(stage,SOUTH,RIDE+(fort),NORTH); \
    unsigned r_=freed_troop(fort); \
    CHECK(r_); \
    ENLIST(stage); \
    SELECT(stage,fort,r_); \
    ORDER(stage,fort,r_,TRAIN,4); \
    ARM(stage,fort,r_); } while (0)

#define FETCH(stage,actor,end) do { int walk_[40]; size_t n_=0; \
    unsigned at_=world.actors[(actor)-TALK].room; \
    CHECK(world.actors[(actor)-TALK].site==world.site); \
    CHECK(at_==world.room || (n_=room_walk(world.room,at_,walk_,16))); \
    walk_[n_++]=(actor); walk_[n_++]=FOLLOW; \
    size_t back_=room_walk(at_,(end),walk_+n_,16); \
    CHECK(back_ || at_==(end)); \
    CHECK(journey((stage),walk_,n_+back_)); } while (0)


/* Whether every allied unit at SITE is past the two days a victory
   holds it there (finish_victory sets flags 32). */
static int released(unsigned site)
{
    for (unsigned i=0;i<67;++i)
        if (!(world.troops[i].flags&0x80) && (world.troops[i].flags&32) && troop_at_site(i+1,site))
            return 0;
    return 1;
}

/* The first of IDS fit to scout from SITE: sturdy, standing there and
   taking dispatches (not job 2). */
static unsigned scout_at(unsigned site, const unsigned *ids, size_t n)
{
    for (size_t i=0;i<n;++i)
        if (sturdy(ids[i]) && fielded(ids[i]) && troop_at_site(ids[i],site) &&
            (world.troops[ids[i]-1].task&15)!=2)
            return ids[i];
    return 0;
}

/* Hawat's measure of the final assault (11258): the population of
   units training (job 4) with atomics at sites 3, 4 and 5. */
static unsigned assault_strength(void)
{
    unsigned total=0;
    for (unsigned i=0;i<67;++i) {
        const Troop *t=&world.troops[i];
        if (t->task==4 && (t->gear&4) && !(t->flags&0x80) &&
            (troop_at_site(i+1,3) || troop_at_site(i+1,4) || troop_at_site(i+1,5)))
            total+=t->population;
    }
    return total;
}

/* Whether the prospector has surveyed SITE (170CC sets 40h). */
static int prospected(unsigned site)
{
    return (world.sites[site-1].flags&0x41)==0x40;
}

/* The miners (job 0, not the prospector, nor captive) at SITE or
   marching there (40h). */
static unsigned miners_at(unsigned site)
{
    unsigned n=0;
    for (unsigned i=1;i<=67;++i)
        if (i!=3 && !(world.troops[i-1].flags&0x80) && world.troops[i-1].population &&
            !(world.troops[i-1].task&0x2f) && troop_site(i)==site) ++n;
    return n;
}

/* Whether troop ID, its morale below 40, would quarrel at SITE with a
   miner of the other side also below 40 (16E82): both crews stop. */
static int rivals_at(unsigned site, unsigned id)
{
    const Troop *u=&world.troops[id-1];
    if (u->morale>=40) return 0;
    for (unsigned i=1;i<=67;++i) {
        const Troop *p=&world.troops[i-1];
        if (i!=id && p->population && p->morale<40 && !(p->task&0xaf) &&
            troop_site(i)==site && ((p->terrain^u->terrain)&0x80)) return 1;
    }
    return 0;
}

/* The surveyed field among FIELDS that leaves miner ID the most spice
   (1708A weighs the high nibble), or 0 if none beats its own. A crew
   on an unsurveyed field cannot mine (16B96) and moves on, as does one
   among rivals; it avoids fields where it would quarrel. */
static unsigned richest_field(const unsigned *fields, size_t n, unsigned id)
{
    const unsigned except=troop_site(id);
    if (prospected(except) && world.sites[except-1].spice>=0x60 && !rivals_at(except,id)) return 0;
    unsigned best=0, score=0;
    for (size_t i=0;i<n;++i) {
        const unsigned f=fields[i];
        if (f==except || !prospected(f) || rivals_at(f,id)) continue;
        const unsigned v=(world.sites[f-1].spice&0xf0)/(miners_at(f)+1);
        if (v>score) { best=f; score=v; }
    }
    return best;
}

/* What troop ID brings to a fight: its strength (1342D, capped at 255)
   times the population that absorbs the losses, which its military
   skill reduces (combat.c: 255 less twice the skill). */
static unsigned army_value(unsigned id)
{
    const Troop *t=&world.troops[id-1];
    unsigned skill=2u*t->morale+t->skill[1];
    if (skill>255) skill=255;
    const unsigned base=skill*t->population>>4;
    unsigned score=base;
    for (unsigned i=0;i<4;++i)
        if (t->gear&(0x20>>i)) score+=base<<(i+1);
    const unsigned strength=score>65535 ? 255 : score>>8;
    const unsigned loss=255-2u*(t->skill[1]>127 ? 127 : t->skill[1]);
    return strength*t->population/loss;
}

/* The K-th best (army_value) of IDS that is sturdy and takes
   dispatches, or 0. */
static unsigned ranked(const unsigned *ids, size_t n, size_t k)
{
    unsigned r[67]; size_t m=0;
    for (size_t i=0;i<n && m<67;++i)
        if (sturdy(ids[i]) && fielded(ids[i]) && (world.troops[ids[i]-1].task&15)!=2) {
            size_t j=m++;
            for (;j>0 && army_value(r[j-1])<army_value(ids[i]);--j) r[j]=r[j-1];
            r[j]=ids[i];
        }
    return k<m ? r[k] : 0;
}

#endif

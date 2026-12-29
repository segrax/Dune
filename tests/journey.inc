/* Each departure removes the chief from the source list. Reopen that site
   to contact the next chief, until the whole force is on its way. */
#define SEND_GROUP(src,dst) CONTACT+(src),DISPATCH+(dst)
#define SEND_FIVE(src,dst) SEND_GROUP(src,dst),SEND_GROUP(src,dst), \
    SEND_GROUP(src,dst),SEND_GROUP(src,dst),SEND_GROUP(src,dst)
#define SEND_SEVEN(src,dst) SEND_FIVE(src,dst),SEND_GROUP(src,dst),SEND_GROUP(src,dst)
    ROUTE(2,LETO,SOUTH,JESSICA,SOUTH,SOUTH,SOUTH,FLY+13,NORTH,GURNEY,FOLLOW,FREMEN,
        RECRUIT,ORDERS,SPICE,SOUTH,FLY+14,NORTH,FREMEN,RECRUIT,ORDERS,SPICE,SOUTH,
        FLY+12,NORTH,FREMEN,RECRUIT,GURNEY,SOUTH,FLY+1,NORTH,NORTH,NORTH,DUNCAN,JESSICA,
        NORTH,LETO,GURNEY);
    ROUTE(5,SOUTH,SOUTH,SOUTH,SOUTH,FLY+13,NORTH,CHIEF,SOUTH,EXPLORE+64,NORTH,NORTH,
        FREMEN,RECRUIT,ORDERS,SPICE,SOUTH,SOUTH,FLY+12,NORTH,FREMEN,RECRUIT,ORDERS,
        SPICE);
    ROUTE(8,SOUTH,FLY+1,NORTH,NORTH,NORTH,NORTH,LETO,NORTH,JESSICA,FOLLOW,SOUTH,SOUTH,
        SOUTH,SOUTH);
    /* Stage 12 (11042) marks scene 1321 during Jessica's line. It ends
       in the room view (1175F), so ask her again before following. */
    ROUTE(13,WEST,NORTH,JESSICA,JESSICA,FOLLOW,EAST,NORTH,DUNCAN);
    ROUTE(16,SOUTH,SOUTH,SOUTH,FLY+16,NORTH,NORTH,CHIEF,CHIEF,SOUTH,SOUTH,EXPLORE+16,NORTH,
        GURNEY);
    ROUTE(18,SOUTH,FLY+1,NORTH,NORTH,WEST,READ,EAST,NORTH,DUNCAN);
    ROUTE(19,SOUTH,SOUTH,SOUTH,FLY+16,NORTH,NORTH,CHIEF,HARVESTER,SOUTH,SOUTH,
        EXPLORE+64,FLY+13,NORTH,CHIEF,SEARCH,SOUTH,FLY+14,NORTH,CHIEF,SEARCH,
        SOUTH,FLY+12,NORTH,CHIEF,DISPATCH+18,SOUTH,FLY+18,NORTH,FREMEN,
        RECRUIT,ORDERS,SPICE,SEARCH);
    /* Equip four mining groups and stockpile spice before the first demand.
       12EFB offers the wait rows outdoors only, so wait outside. */
    ROUTE(19,SOUTH,SOUTH);
    for (int i=0;i<14;++i) {
        ROUTE(19,WAIT);
    }
    ROUTE(19,NORTH,NORTH);
    ROUTE(20,SOUTH,FLY+16,EXPLORE+104,NORTH,NORTH,HARAH,FOLLOW);
    ROUTE(21,SOUTH,SOUTH,FLY+1,NORTH,NORTH,NORTH,NORTH,LETO,GURNEY,FOLLOW,HARAH,FOLLOW,
        SOUTH,SOUTH,SOUTH,SOUTH,SOUTH,WAIT_OUTSIDE,NORTH);
    ROUTE(28,NORTH,NORTH,WEST,READ,EAST,NORTH,DUNCAN,FOLLOW,SOUTH,WEST,DUNCAN,
        EAST,NORTH,NORTH,JESSICA,FOLLOW,LETO,SOUTH,SOUTH,JESSICA);
    ROUTE(32,EAST,GURNEY,JESSICA,FOLLOW,WEST,NORTH,NORTH,LETO);
    ROUTE(37,SOUTH,SOUTH,WEST,HAWAT,FOLLOW,EAST,EAST,HAWAT,SOUTH,HAWAT);
    /* 121FA chooses a new room for Harah. Map focus also draws from
       this stream, so the two input paths may see different rooms. */
    ROUTE(37,FOLLOW,NORTH,WEST);
    FETCH(37,HARAH,world.room);
    ROUTE(40,SOUTH,SOUTH,FLY+23,
        NORTH,FREMEN,RECRUIT,ORDERS,SPICE,CHIEF,HARAH);
    ROUTE(44,SOUTH,FLY+65,HARAH,EXPLORE+232,NORTH,STILGAR,FOLLOW);
    ROUTE(45,FREMEN,RECRUIT,ORDERS,TRAIN,SOUTH,FLY+1,NORTH,NORTH,NORTH,NORTH,LETO);
    ROUTE(48,HARAH,FOLLOW,SOUTH,SOUTH,WEST,HAWAT,EAST,EAST,SOUTH,GURNEY,FOLLOW,NORTH,
        WEST,SOUTH,SOUTH,FLY+46,NORTH,GURNEY,FOLLOW);
    ROUTE(50,SOUTH,FLY+1,NORTH,NORTH,WEST,READ,READ,HAWAT,EAST,NORTH,NORTH,LETO);
    ROUTE(56,SOUTH,SOUTH,WEST,HAWAT,EAST,NORTH,NORTH,LETO,SOUTH,SOUTH,WEST,READ,
        EAST,NORTH,DUNCAN,SOUTH,WEST);
    ROUTE(57,STILGAR);
    FETCH(58,HARAH,7);
    ROUTE(60,SOUTH,SOUTH,EXPLORE+144,MERCHANT);
    /* Fort 6 threatens sietch 14 once attacks begin at stage 60 (11F64).
       Move its miners to sietch 13, out of the fort's reach. */
    ROUTE(68,FLY+14,NORTH,CHIEF,DISPATCH+13,SOUTH,FLY+17,NORTH,NORTH,HARAH,FOLLOW,SOUTH,STILGAR);
    /* Chani checks the harvester visibility flag. Walk past both
       machines at site 27 before waiting for the sunset. */
    ROUTE(69,SOUTH,FLY+27,NORTH,NORTH,CHANI,FOLLOW,STILGAR,FOLLOW,SOUTH,SOUTH,SOUTH);
    CHECK(world.harvester_visible);
#ifndef DUNE_WINDOW_TEST
    if (sunset_only) {
        ROUTE(69,CHANI,EVENING,CHANI);
        CHECK(world.harvester_visible && last_talk==120u+CHANI-TALK && !play_in_flight());
        return 1;
    }
#endif
    ROUTE(72,SOUTH,SOUTH,CHANI,EVENING,CHANI);
    CHECK(!world.harvester_visible);
    ROUTE(76,NORTH,NORTH,NORTH,NORTH,NORTH,STILGAR,FOLLOW,SOUTH,SOUTH,FLY+28,NORTH,FREMEN,RECRUIT,
        SOUTH,FLY+24,NORTH,FREMEN,RECRUIT);
    ROUTE(79,SOUTH,FLY+1,NORTH,NORTH,WEST,HAWAT,EAST,STILGAR,SOUTH,SOUTH,SOUTH);
    ROUTE(80,RIDE+13);
    ROUTE(81,SOUTH,RIDE+1,NORTH,NORTH,WEST,HAWAT);
    ROUTE(84,STILGAR,FOLLOW,EAST,NORTH,NORTH,NORTH,JESSICA,FOLLOW,
        SOUTH,SOUTH,SOUTH,EAST,JESSICA,EAST);
    ROUTE(85,JESSICA,FOLLOW,CHANI,WEST,WEST,WEST,STILGAR,FOLLOW,EAST,SOUTH,SOUTH);
    ROUTE(88,FLY+65,EXPLORE+136,NORTH,NORTH);
    ROUTE(92,KYNES);
    ROUTE(92,SOUTH,SOUTH,FLY+1,NORTH,NORTH,WEST,SHIP,READ,EAST,
        SOUTH,SOUTH,SOUTH,WAIT,WAIT,WAIT,WAIT,WAIT,WAIT,NORTH);
    /* 11E43 infects the most populous sietch. Take Chani there. */
    if (world.infected_site==site_offset(&world.sites[15])) {
        ROUTE(93,FLY+16,NORTH,CHANI,FOLLOW);
    } else {
        CHECK(world.infected_site==site_offset(&world.sites[12]));
        ROUTE(93,FLY+13,NORTH,CHANI,FOLLOW);
    }
    ROUTE(96,SOUTH,SOUTH,WAIT,WAIT,WAIT,WAIT,NORTH);
    /* The fields at 13, 16 and 18 are worked out (spice 0Fh): send the
       prospector to the fresh field at 24 and the miners after him. The
       chief's answer (stage 100) lowers every morale by 40 until Chani is
       found (economy_morale), so fight while it is still 96. Contact
       with a cured unit is that answer (story_contact), so the cured
       miner moves only afterwards. */
    const unsigned cured=world.site;
    /* Jessica trains Paul again (1A186) once the reminder count passes
       80h: the range of 50 reaches the troops at 50 and 43 from 46. */
    ROUTE(96,SOUTH,RIDE+1,NORTH,NORTH,EAST,EAST,JESSICA);
    CHECK(world.telepathy_range==50);
    if (cured==13) { ROUTE(96,WEST,WEST,SOUTH,SOUTH,SOUTH,RIDE+16); MARCH(96,16,5,24); }
    else { ROUTE(96,WEST,WEST,SOUTH,SOUTH,SOUTH,RIDE+13); MARCH(96,13,1,24); }
    LEAVE(96,18);
    MARCH(96,18,3,24);
    MARCH(96,18,9,24);
    /* Stilgar's Water of Life needs charisma 100 (12CCF), so win the four
       weak forts first. Troop 15 takes the knife at 46, crosses to 50 and
       scouts fort 43; each victory locks the victors (flags 32, CONDIT
       627/628) until the fort is liberated two days later. AWAIT rides
       home to pay the Emperor whenever he demands spice (shipment 0x10). */
    ROUTE(96,SOUTH,RIDE+46);
    ARM(96,46,15);
    MARCH(96,46,15,50);
    AWAIT(96,troop_at_site(15,50),8,46);
    SELECT(96,50,15);
    ORDER(96,50,15,SCOUT,5);
    AWAIT(96,!(world.sites[42].flags&128),12,46);
    SELECT(96,43,15);
    ORDER(96,43,15,ATTACK,6);
    AWAIT(96,world.sites[42].flags&8,20,46);
    AWAIT(96,!(world.troops[14].flags&32),64,46);
    /* Each freed garrison joins troop 15 (+1 charisma) and takes its
       fort's stores; together they roll on to 44, 42 and fort 41, whose
       two defenders outmatch troop 15 alone. */
    ROUTE(96,SOUTH,RIDE+43,NORTH);
    ENLIST(96);
    SELECT(96,43,59);
    ORDER(96,43,59,TRAIN,4);
    ARMS(96,43,15,59);
    ASSAULT(96,43,15,44,46,59);
    AWAIT(96,!(world.troops[14].flags&32),64,46);
    ROUTE(96,SOUTH,RIDE+44,NORTH);
    ENLIST(96);
    SELECT(96,44,58);
    ORDER(96,44,58,TRAIN,4);
    ARMS(96,44,15,58,59);
    /* Send the scout from 44 and the rest to 46, then wait for him
       there: the Harkonnens may retake 44 while anyone stays in it
       (12017), and while Paul stands in it that is defeat 6 (174B6). */
    MARCH(96,44,58,46);
    MARCH(96,44,59,46);
    SELECT(96,44,15);
    ORDER(96,44,15,SCOUT,5);
    LEAVE(96,46);
    AWAIT(96,troop_at_site(15,42),24,46);
    STRIKE(96,42,46,15,59,58);
    AWAIT(96,!(world.troops[14].flags&32),64,46);
    ROUTE(96,SOUTH,RIDE+42,NORTH);
    ENLIST(96);
    SELECT(96,42,57);
    ORDER(96,42,57,TRAIN,4);
    ARMS(96,42,15,57,58,59);
    ASSAULT(96,42,15,41,46,59,58,57);
    CHECK(world.charisma>=100);
    /* Stilgar followed Paul; he offers the Water at a type-32 sietch in
       room 4 (CONDIT 300/301) once charisma reaches 100 (12CCF), and
       Jessica then opens the mind: every unit answers from anywhere. */
    ROUTE(96,SOUTH,RIDE+16,NORTH,NORTH,NORTH,STILGAR,
        SOUTH,SOUTH,SOUTH,SOUTH,RIDE+1,NORTH,NORTH,EAST,EAST,JESSICA);
    CHECK(world.telepathy_range==65506 && world.charisma>=130);
    /* Contact with a cured unit is the chief's answer (story_contact):
       the cured miner waits until then. */
    const unsigned well=cured==13 ? 5 : 1, sick=cured==13 ? 1 : 5;
    /* Field 24 thins out; Emperor's demands grow. Prospect 22 next and
       fetch the harvesters at 22, 17 and 28 (1708A: no divide by four). */
    MARCH(96,24,3,22);
    MARCH(96,24,9,22);
    MARCH(96,24,well,17);
    SELECT(96,28,11);
    ORDER(96,28,11,SPICE,0);
    ROUTE(96,HARVESTER);
    CHECK(world.troops[10].gear&0x80);
    MARCH(96,28,11,24);
    SELECT(96,24,6);
    ORDER(96,24,6,SPICE,0);
    /* 41's freed Fremen join and the force arms there, then trains at
       Gurney's for fort 6. */
    ROUTE(96,WEST,WEST,SOUTH,SOUTH,SOUTH,RIDE+41);
    AWAIT(96,!(world.troops[14].flags&32),64,41);
    ROUTE(96,NORTH);
    ENLIST(96);
    SELECT(96,41,55);
    ORDER(96,41,55,TRAIN,4);
    ARMS(96,41,15,55,57,58,59);
    MARCH(96,41,15,46);
    MARCH(96,41,55,46);
    MARCH(96,41,57,46);
    MARCH(96,41,58,46);
    MARCH(96,41,59,46);
    ROUTE(96,SOUTH,RIDE+46);
    AWAIT(96,troop_at_site(well,17)&&troop_at_site(9,22),24,46);
    HARVEST(96,17,well);
    COVER(96,17,well);
    MARCH(96,17,well,24);
    HARVEST(96,22,9);
    COVER(96,22,9);
    /* The prospector goes on to the big fields at 28 and 27 (two
       harvesters there); the miners follow as 22 and 24 run dry. */
    AWAIT(96,(world.sites[21].flags&0x41)==0x40,24,46);
    MARCH(96,22,3,28);
    AWAIT(96,(world.sites[27].flags&0x41)==0x40,40,46);
    MARCH(96,28,3,27);
    MARCH(96,24,11,28);
    MARCH(96,24,well,28);
    AWAIT(96,(world.sites[26].flags&0x41)==0x40,40,46);
    MARCH(96,27,3,26);
    MARCH(96,24,6,27);
    MARCH(96,22,9,27);
    AWAIT(96,troop_at_site(6,27),40,46);
    HARVEST(96,27,6);
    COVER(96,27,6);
    DRILL(96,46,90,15,55,57,58,59);
    ARM(96,46,58);
    ARM(96,46,59);
    LEAVE(96,cured);
    ROUTE(100,NORTH,CHIEF);
    MARCH(100,cured,sick,27);
    /* Chani is held in fort 6 (11F13). The force takes it by storm while
       Paul waits at Gurney's: an enemy victory at Paul's location is
       defeat 6 (174B6), and while the fight lasts 12FFB shows no exits. */
    CHECK(world.actors[CHANI-TALK].site==6);
    LEAVE(100,46);
    /* The march from 46 to 14 takes about 32 phases. If the scout
       expects to uncover 6 at the phase-4 raid check (11F64), leave
       no garrison at 14 for 12017 to target. STRIKE then sends the
       other four straight from 46 once the fort is visible. */
    const int raid_risk=((world.ticks+32+1)&31)==4;
    MARCH(100,46,15,14);
    if (!raid_risk) {
        MARCH(100,46,55,14);
        MARCH(100,46,57,14);
        MARCH(100,46,58,14);
        MARCH(100,46,59,14);
    }
    /* Paul goes ahead to 14: a raid there once 6 is uncovered (12017)
       meets units fighting where he stands (16EFD's +30), and the ride
       to 6 from there costs one phase. */
    LEAVE(100,14);
    AWAIT(100,troop_at_site(15,14),64,14);
    /* On the day without a raid check (11F64), give the rearguard
       a phase to assemble if troop 55 lacks a laser. If it also
       lacks a knife, read the lead chief's report before scouting. */
    if (!raid_risk && (world.ticks&16) && !(world.troops[54].gear&16)) {
        const unsigned party[]={15,55,57,58,59};
        AWAIT(100,troops_at(party,5,14),64,14);
        if (!(world.troops[54].gear&32)) {
            SELECT(100,14,15);
            ROUTE(100,REPORT);
        }
        ROUTE(100,PHASES+1);
    }
    SCOUTED(100,14,15,6,14);
    /* Withdrawing the penultimate fighter during a raid surrenders
       the site and the remaining troop (184D8, 174B6). */
    AWAIT(100,!(world.sites[13].flags&2),64,14);
    /* Stage 100's morale penalty (16EFD) leaves the force about even
       with the garrison of 6: Paul rides out to it as it attacks. */
    STRIKE_LED(100,6,14,15,59,57,58,55);
    if (world.location!=site_offset(&world.sites[5])) LEAVE(100,6);
    ROUTE(100,NORTH);
    TRY(WEST);
    /* The garrison freed beside her joins first: with it in the room
       Chani does not offer to follow. */
    const unsigned freed6=freed_troop(6);
    JOIN(100,6);
    /* Fort 6 stores atomics: the lead unit takes them (1342D). */
    ARM(100,6,15);
    if (world.room==1) ROUTE(100,NORTH,WEST);
    /* Try Chani's cell until she answers (CONDIT 625:
       combat_cycle&7==4). */
    for (int n=0;n<64 && world.stage==100;++n) TRY(EAST,POLLS+3,WEST);
    ROUTE(104,CHANI,FOLLOW);
    LEAVE(104,1);
    ROUTE(104,NORTH,NORTH,EAST,EAST,JESSICA);
    LEAVE(104,46);
    AWAIT(104,troop_at_site(sick,27),40,46);
    HARVEST(104,27,sick);
    COVER(104,27,sick);
    /* Released, the force leaves 6 (11 from hidden fort 7) before it
       turns sietch and draws raids (12017). */
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    /* The scout goes straight on to 42, next to fort 33. */
    MARCH(104,6,15,42);
    { const unsigned f_[]={55,57,58,59,freed6}; unsigned g_[5]; size_t ng_=0;
      for (size_t i=0;i<5;++i) if (fielded(f_[i]) && troop_site(f_[i])==6) {
          /* A unit taken captive (1751D) is left waiting (job 2),
             which hides the dispatch row: set it training first. */
          if ((world.troops[f_[i]-1].task&15)==2) {
              SELECT(104,6,f_[i]);
              ORDER(104,6,f_[i],TRAIN,4); }
          MARCH(104,6,f_[i],46); g_[ng_++]=f_[i]; }
      AWAIT(104,troops_at(g_,ng_,46),96,46); }
    /* Fields 27 and 28 run low. Once 26, the richest, is surveyed, 27's
       miners go there and 26's Fremen (+1 charisma) mine with them, 9
       with 26's spare harvester; 28's miners and 23's searcher mine 22,
       which has grown back since 9 left it, with 22's Fremen. The
       prospector goes on to 68. 27's ornithopters go with its
       harvesters, which worms then spare (1714C). */
    AWAIT(104,(world.sites[25].flags&0x41)==0x40,40,46);
    COVER(104,27,6);
    COVER(104,27,9);
    MARCH(104,26,3,68);
    MARCH(104,27,9,26);
    MARCH(104,27,sick,26);
    MARCH(104,27,6,26);
    MARCH(104,28,well,22);
    MARCH(104,28,11,22);
    MARCH(104,23,4,22);
    LEAVE(104,26);
    ROUTE(104,NORTH);
    ENLIST(104);
    SELECT(104,26,10);
    ORDER(104,26,10,SPICE,0);
    AWAIT(104,troop_at_site(9,26),24,26);
    HARVEST(104,26,9);
    COVER(104,26,9);
    LEAVE(104,22);
    ROUTE(104,NORTH);
    ENLIST(104);
    SELECT(104,22,7);
    ORDER(104,22,7,SPICE,0);
    LEAVE(104,46);
    /* Only the scout stands next to the fort: its garrison raids
       nearby sietches (11F64). The others wait at Gurney's. */
    AWAIT(104,troop_at_site(15,42),24,46);
    unsigned fit=0;
    { const unsigned veterans[]={15,55,57,58,59};
      for (size_t i=0;i<5;++i)
          if (fielded(veterans[i]) && world.troops[veterans[i]-1].population>=100) fit+=world.troops[veterans[i]-1].population; }
    ASSAULT(104,42,15,33,46,55,57,58,59);
    /* Fort 33 holds six knives and six lasers for the whole force. */
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    ENTER(104,46,33);
    const unsigned freed33=freed_troop(33);
    JOIN(104,33);
    ARMS(104,33,15,55,57,58,59);
    /* Paul waits at Gurney's: a raid on an empty fort he stands in is
       an enemy victory at his location, defeat 6 (174B6). */
    LEAVE(104,46);
    /* Fort 32 starts with three laser units of 200. If the
       veterans that still have half that number each total fewer
       than 800, reinforce before 36. Take 33's spare weapons (1342D)
       for the garrison trained at Gurney's and keep it in the later assaults. */
    unsigned reserve=0;
    if (fit<800 && fielded(sturdy(freed6))) {
          reserve=freed6;
          MARCH(104,46,reserve,33);
          AWAIT(104,troop_at_site(reserve,33),32,46);
          ARM(104,33,reserve);
    }
    ASSAULT(104,33,57,36,46,15,55,58,59,reserve);
    /* Fort 36's stores re-arm the force before fort 32. */
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    ENTER(104,46,36);
    const unsigned freed36=freed_troop(36);
    JOIN(104,36);
    ARMS(104,36,15,57,59,58,55,reserve);
    /* Hidden fort 40 raids 36 once it is liberated (12017): its freed
       garrison takes what is left and leaves for Gurney's at once. */
    if (freed36) { ARM(104,36,freed36); MARCH(104,36,freed36,46); }
    LEAVE(104,46);
    ASSAULT(104,36,57,32,46,15,55,58,59,reserve,freed33);
    CHECK(fallen(32) && world.charisma>=120);
    /* The freed garrisons train at Gurney's with the stores of 32 and 33. */
    LEAVE(104,32);
    ROUTE(104,NORTH);
    const unsigned freed32=freed_troop(32);
    JOIN(104,32);
    if (freed32) { ARM(104,32,freed32); MARCH(104,32,freed32,46); }
    if (fielded(freed33) && troop_site(freed33)==33) {
        ARM(104,33,freed33);
        MARCH(104,33,freed33,46); }
    LEAVE(104,46);
    /* Liberated, 32 lies within reach of hidden fort 9, whose garrison
       raids the northernmost occupied sietch (12017): the victors leave
       for Gurney's as soon as they are released. The chiefs of 59
       and of 33's freed garrison refuse that march (event 11) and wait
       at 33 instead. Check the survivors before dispatching them:
       depleted units can merge (economy.c). */
    AWAIT(104,!(world.sites[31].flags&8),48,46);
    MARCH(104,32,15,46);
    if (fielded(55) && troop_site(55)==32) MARCH(104,32,55,46);
    if (fielded(57) && troop_site(57)==32) MARCH(104,32,57,46);
    if (fielded(58) && troop_site(58)==32) MARCH(104,32,58,46);
    if (fielded(freed33) && troop_site(freed33)==32) MARCH(104,32,freed33,33);
    if (fielded(reserve) && troop_site(reserve)==32) MARCH(104,32,reserve,33);
    if (fielded(59) && troop_site(59)==32) MARCH(104,32,59,33);
    /* 68 is surveyed: the prospector goes on to 70, then 62 (24 on).
       While the victors rest, recruit the independents on the map. */
    AWAIT(104,(world.sites[67].flags&0x41)==0x40,40,46);
    MARCH(104,68,3,70);
    /* 22 runs low: its miners go on to 68, the richest field out of
       raiders' reach, well with 22's spare harvester. */
    if (troop_site(well)==22) { HARVEST(104,22,well); COVER(104,22,well); }
    MARCH(104,22,well,68);
    MARCH(104,22,4,68);
    MARCH(104,22,7,68);
    MARCH(104,22,11,68);
    VISIT(104,29);
    VISIT(104,49);
    VISIT(104,45);
    VISIT(104,61);
    VISIT(104,62);
    VISIT(104,64);
    VISIT(104,68);
    VISIT(104,70);
    /* Fort 57, the weakest, lies 26 from 47. */
    LEAVE(104,46);
    MARCH(104,46,15,47);
    AWAIT(104,troop_at_site(15,47),24,46);
    ASSAULT(104,47,15,57,46,55,57,58,reserve,freed32,freed33,freed36);
    /* 68's own Fremen mine there too. 26 runs low: once 70, the
       nearest rich field, is surveyed, its miners go there and 70's
       Fremen join them; the prospector goes on to 62. */
    SELECT(104,68,22);
    ORDER(104,68,22,SPICE,0);
    AWAIT(104,(world.sites[69].flags&0x41)==0x40,40,46);
    MARCH(104,26,sick,70);
    MARCH(104,26,6,70);
    MARCH(104,26,9,70);
    MARCH(104,26,10,70);
    SELECT(104,70,26);
    ORDER(104,70,26,SPICE,0);
    MARCH(104,70,3,62);
    /* Released, the victors go straight on to 55, 20 away, before its
       garrison raids 57. */
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    ASSAULT(104,57,15,55,46,55,57,58,reserve,freed32,freed33,freed36);
    /* Fort 55's module and atomics go to troop 15 while the fort is
       still in transition, safe from raids. */
    LEAVE(104,55);
    ROUTE(104,NORTH);
    const unsigned freed55=freed_troop(55);
    JOIN(104,55);
    ARMS(104,55,15,57,58,55,reserve);
    /* Released, the force leaves 55 (12 from fort 54) for 57, whence
       the scout finds fort 56. */
    LEAVE(104,46);
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    MARCH(104,55,15,57);
    if (fielded(55) && troop_site(55)==55) MARCH(104,55,55,57);
    if (fielded(57) && troop_site(57)==55) MARCH(104,55,57,57);
    if (fielded(58) && troop_site(58)==55) MARCH(104,55,58,57);
    if (fielded(freed55)) MARCH(104,55,freed55,57);
    { const unsigned r_[]={freed32,freed33,freed36,reserve};
      for (size_t i=0;i<4;++i) if (fielded(r_[i]) && troop_site(r_[i])==55) MARCH(104,55,r_[i],57); }
    AWAIT(104,troop_at_site(15,57),24,46);
    /* 62's Fremen mine once it is surveyed; the prospector goes on
       to 64. */
    AWAIT(104,(world.sites[61].flags&0x41)==0x40,40,46);
    SELECT(104,62,25);
    ORDER(104,62,25,SPICE,0);
    MARCH(104,62,3,64);
    ASSAULT(104,57,15,56,46,55,57,58,reserve,steady(freed55),steady(freed32),steady(freed33),steady(freed36));
    /* Fort 56's spare module and atomics arm 57. */
    LEAVE(104,56);
    ROUTE(104,NORTH);
    const unsigned freed56=freed_troop(56);
    JOIN(104,56);
    ARMS(104,56,57,58,55,freed55,freed56);
    LEAVE(104,46);
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    ASSAULT(104,56,15,54,46,55,57,58,reserve,steady(freed55),steady(freed56),steady(freed32),steady(freed33),steady(freed36));
    /* The prospector moves on, setting the Fremen of 64 and then 61 to
       mine as each field is surveyed. */
    AWAIT(104,(world.sites[63].flags&0x41)==0x40,40,46);
    SELECT(104,64,24);
    ORDER(104,64,24,SPICE,0);
    MARCH(104,64,3,61);
    /* Fort 53 lies 20 from 54. Late strikes leave out units below
       skill 64, which risk capture (-4 charisma). */
    AWAIT(104,!(world.troops[14].flags&32),64,46);
    ASSAULT(104,54,15,53,46,55,57,58,reserve,steady(freed55),steady(freed56),steady(freed32),steady(freed33),steady(freed36));
    CHECK(fallen(53) && world.charisma>=185);
    /* No hidden fort lies within 30 of 53 or 57 (12017) once 53 is
       freed: their freed garrisons join (+1 charisma each), as do 47's
       Fremen, and the force rests at 53. */
    LEAVE(104,53);
    ROUTE(104,NORTH);
    JOIN(104,53);
    LEAVE(104,54);
    ROUTE(104,NORTH);
    JOIN(104,54);
    VISIT(104,47);
    LEAVE(104,57);
    ROUTE(104,NORTH);
    JOIN(104,57);
    AWAIT(104,(world.sites[60].flags&0x41)==0x40,40,46);
    SELECT(104,61,23);
    ORDER(104,61,23,SPICE,0);
/* The fields mined (1708A scales the yield by their richness, and
   mining wears them down): a prospector done with one surveys the
   next, a sietch troop left waiting (job 2; not a freed captive, 20h)
   goes back to mining, and a miner whose field gives a share well
   below another surveyed field's moves there. */
/* MARCH, but a chief who keeps refusing (event 11) stays. */
#define BID(stage,from,id,to) do { \
    for (int bd_=0;bd_<3 && world.troops[(id)-1].location!=site_offset(&world.sites[(to)-1]);++bd_) { \
        if (bd_) ROUTE(stage,PHASES+1); \
        SELECT(stage,from,id); \
        { const int d_[]={DISPATCH+(int)(to)}; CHECK(journey(stage,d_,1)); } } } while (0)
#define TEND(stage) do { \
    static const unsigned fl_[]={53,54,55,56,61,62,64,44,41,42,50,49,63,65,45,19,17,43,23,6,36,32,46,47}; \
    static const unsigned pr_[]={53,54,56,55,44,41,42,50,49,63,65,45,19,17,43,23,6,36,32,46,47}; \
    const unsigned ps_=troop_site(3); \
    if (fielded(3) && ps_ && prospected(ps_)) \
        for (size_t p_=0;p_<sizeof pr_/sizeof pr_[0];++p_) \
            if (!prospected(pr_[p_])) { MARCH(stage,ps_,3,pr_[p_]); break; } \
    for (unsigned n_=1;n_<=26;++n_) \
        if (n_!=3 && fielded(n_) && (world.troops[n_-1].task&0x2f)==2) { \
            SELECT(stage,troop_site(n_),n_); \
            ROUTE(stage,ORDERS,SPICE); } \
    for (unsigned n_=1;n_<=67;++n_) { \
        const unsigned ts_=troop_site(n_); \
        if (n_==3 || !fielded(n_) || (world.troops[n_-1].task&15)) continue; \
        const unsigned tf_=richest_field(fl_,sizeof fl_/sizeof fl_[0],n_); \
        if (tf_) BID(stage,ts_,n_,tf_); } \
    /* A crew stopped by a quarrel or neglect (terrain 10h, 20h; 16E20) \
       stays stopped until given a new job (16AD4): train, then mine. */ \
    for (unsigned n_=1;n_<=67;++n_) { \
        const unsigned ts_=troop_site(n_); \
        if (n_==3 || !fielded(n_) || world.troops[n_-1].task!=0x10 || !troop_at_site(n_,ts_) || \
            !(world.troops[n_-1].terrain&0x30) || rivals_at(ts_,n_)) continue; \
        SELECT(stage,ts_,n_); \
        ORDER(stage,ts_,n_,TRAIN,4); \
        ORDER(stage,ts_,n_,SPICE,0); } \
    for (unsigned kb_=0x40;kb_<0x100;kb_-=0x40) \
        for (unsigned n_=1;n_<=67;++n_) { \
            const unsigned ts_=troop_site(n_); \
            uint8_t st_[7]; \
            if (n_==3 || !fielded(n_) || (world.troops[n_-1].task&15) || !troop_at_site(n_,ts_) || \
                world.troops[n_-1].skill[0]<kb_ || world.troops[n_-1].skill[0]>=kb_+0x40) continue; \
            economy_equipment(&world.sites[ts_-1],st_); \
            if (!(world.troops[n_-1].gear&0x80) && st_[0]) HARVEST(stage,ts_,n_); \
            COVER(stage,ts_,n_); } } while (0)
    TEND(104);
    /* Three units of skill 95 that are still strong go to 6, freed
       since Chani's rescue, and scout 7, 9 and then 3, each time the
       nearest hidden fort to 6. */
    LEAVE(104,46);
    if (fielded(freed56) && troop_site(freed56)==53) MARCH(104,53,freed56,57);
    { const unsigned cand_[]={15,58,57,55,47,44,reserve}; unsigned sc_[3]; size_t nsc_=0;
      for (size_t i=0;i<7 && nsc_<3;++i)
          if (fielded(cand_[i]) && (world.troops[cand_[i]-1].task&15)!=2) {
              if (troop_site(cand_[i])!=6) MARCH(104,troop_site(cand_[i]),cand_[i],6);
              sc_[nsc_++]=cand_[i]; }
      CHECK(nsc_==3);
      for (size_t i=0;i<3;++i) AWAIT(104,troop_at_site(sc_[i],6),40,46);
      SCOUTED(104,6,sc_[0],7,46);
      SCOUTED(104,6,sc_[1],9,46);
      SCOUTED(104,6,sc_[2],3,46); }
    /* Two units at 57 for the dispatches below: any short comes from
       the rest at 53 and 54. */
    { unsigned at57_=0, sent_[2]; size_t ns_=0;
      for (unsigned id=1;id<=67;++id)
          if (fielded(id) && troop_site(id)==57 && (world.troops[id-1].task&15)!=2) ++at57_;
      for (unsigned id=1;id<=67 && at57_+ns_<2;++id) {
          unsigned from_=troop_site(id);
          if (fielded(id) && (from_==53 || from_==54) && (world.troops[id-1].task&15)!=2) {
              MARCH(104,from_,id,57); sent_[ns_++]=id; } }
      for (size_t i=0;i<ns_;++i) AWAIT(104,troop_at_site(sent_[i],57),24,46); }
    CHECK(!(world.sites[2].flags&0x80));
    TEND(104);
    /* The army: the scouts in forts 9, 7 and 3 and the strongest
       units of skill 95, leaving out any below 64 (sturdy). */
    static const unsigned army_[]={58,15,44,59,36,49,55,50,57,47,63,66,61,62,60};
#define RANK(k) ranked(army_,sizeof army_/sizeof army_[0],k)
#define ARMY RANK(0),RANK(1),RANK(2),RANK(3),RANK(4),RANK(5),RANK(6),RANK(7), \
    RANK(8),RANK(9),RANK(10),RANK(11),RANK(12),RANK(13),RANK(14)
    /* 54's spare knives, lasers and module arm 36, 49 and 50; 53's
       arm 44 and 55. When the marches would put more than seven units
       at 54 (unrecruited ones of task 40h count), the chief refuses
       each (event 11): 36 then takes 53's stock, 49 and 50 stay at 46. */
    { const unsigned g_[]={36,49,50}; unsigned gm_[3]; size_t ng_=0, n54_=0;
      for (unsigned k_=1;k_<=67;++k_)
          if (world.troops[k_-1].location==site_offset(&world.sites[53])) ++n54_;
      for (size_t i=0;i<3;++i)
          if (fielded(g_[i]) && (world.troops[g_[i]-1].task&15)!=2 && troop_site(g_[i])!=54) gm_[ng_++]=g_[i];
      if (n54_+ng_<=7) {
          for (size_t i=0;i<ng_;++i) MARCH(104,troop_site(gm_[i]),gm_[i],54);
          AWAIT(104,troops_at(gm_,ng_,54),96,46); } }
    ARMS(104,53,44,55,36);
    ARMS(104,54,36,49,50);
    TEND(104);
    STRIKE(104,9,46,ARMY);
    /* Released, the army rearms from the fort's stock and its first
       sturdy unit scouts the nearest hidden fort, which they storm. A
       raid on the freed fort (flags 2, 12017) is waited out, and a fort
       retaken behind the army (174B6) is stormed again first.
       ONWARD_STRIKE is how they storm it. */
#define ONWARD_STRIKE STRIKE
#define ONWARD(from,fort) do { \
    TEND(104); \
    for (size_t r_=9;r_<sizeof army_/sizeof army_[0];++r_) \
        if (sturdy(army_[r_]) && fielded(army_[r_]) && troop_site(army_[r_])!=(from) && \
            (world.troops[army_[r_]-1].task&15)!=2) BID(104,troop_site(army_[r_]),army_[r_],from); \
    AWAIT(104,released(from) && !(world.sites[(from)-1].flags&2),64,46); \
    if (!fallen(from)) { \
        STRIKE(104,from,46,ARMY); \
        AWAIT(104,released(from),64,46); } \
    ARMS(104,from,ARMY); \
    { const unsigned s_[]={ARMY}; \
      const unsigned sc_=scout_at(from,s_,sizeof s_/sizeof s_[0]); \
      CHECK(sc_); \
      SCOUTED(104,from,sc_,fort,46); \
      ONWARD_STRIKE(104,fort,46,sc_,ARMY); } } while (0)
    ONWARD(9,38);
    ONWARD(38,40);
    ONWARD(40,5);
    /* Forts 7 and 3 are known: their scouts are inside. */
    TEND(104);
    AWAIT(104,released(5),64,46);
    ARMS(104,5,ARMY);
    STRIKE(104,7,46,ARMY);
    TEND(104);
    AWAIT(104,released(7),64,46);
    ARMS(104,7,ARMY);
    /* Fort 3 holds the strongest garrison (671 against some 1200,
       1342D): Paul rides out to settle the fight in one draw (17317). */
    STRIKE_BATTLE(104,3,46,sturdy(57),ARMY);
    ONWARD(3,8);
    /* Fort 4's three garrison units, all four weapons each, can wear
       the army down phase by phase (1739E): Paul settles it in one draw
       too. */
#undef ONWARD_STRIKE
#define ONWARD_STRIKE STRIKE_BATTLE
    ONWARD(8,4);
    /* A freed fort left unguarded may be taken back (174B6): the army
       storms it again from 4, once the units that retook the last
       one are released there too. */
    for (int lg_=0,held_=4;lg_<4 && !world.final_assault_stage;++lg_) {
        unsigned lost_=0;
        for (unsigned i=3;i<=70;++i)
            if (world.sites[i-1].type>=0x28 && !(world.sites[i-1].flags&8)) lost_=i;
        CHECK(lost_);
        AWAIT(104,released(4) && released(held_),64,46);
        ARMS(104,4,ARMY);
        STRIKE(104,lost_,46,ARMY);
        held_=(int)lost_; }
#undef ONWARD
#undef ONWARD_STRIKE
    /* Only the palace is left (17429): the final assault begins. */
    CHECK(world.final_assault_stage==1);
    AWAIT(104,released(4),64,46);
    LEAVE(104,4);
    ROUTE(104,NORTH);
    JOIN(104,4);
    /* Hawat wants units with atomics, 1000 strong, at 3, 4 or 5
       (11258): those at 4 take its stock, heaviest first, and others
       come in until it is enough. */
    static const unsigned bases_[]={4,3,5};
    for (size_t b_=0;b_<3;++b_) {
      const unsigned at_=bases_[b_]; unsigned id_[67]; size_t n_=0;
      for (unsigned i=1;i<=67;++i)
          if (fielded(i) && !(world.troops[i-1].gear&4) && troop_at_site(i,at_)) id_[n_++]=i;
      for (size_t j=1;j<n_;++j)
          for (size_t k=j;k>0 && troop_base(id_[k])>troop_base(id_[k-1]);--k) {
              unsigned x_=id_[k]; id_[k]=id_[k-1]; id_[k-1]=x_; }
      for (size_t j=0;j<n_ && assault_strength()<1000;++j) ARM(104,at_,id_[j]); }
    /* Then the largest units elsewhere take atomics where they stand
       (17F27) and march with them to 4, or to 3 or 5 if refused. A
       chief refused at all three is asked again in a second pass. */
    for (int pass_=0;pass_<2;++pass_) {
      uint8_t tried_[68]={0};
      for (int r_=0;r_<16 && assault_strength()<1000;++r_) {
        unsigned best_=0;
        for (unsigned i=1;i<=67;++i) {
            if (tried_[i] || !fielded(i) || (world.troops[i-1].task&15)!=4) continue;
            const unsigned at_=troop_site(i);
            if (at_==3 || at_==4 || at_==5) continue;
            uint8_t st_[7];
            economy_equipment(&world.sites[at_-1],st_);
            if (!(world.troops[i-1].gear&4) && !st_[5]) continue;
            if (!best_ || world.troops[i-1].population>world.troops[best_-1].population) best_=i; }
        if (!best_) break;
        tried_[best_]=1;
        if (!(world.troops[best_-1].gear&4)) ARM(104,troop_site(best_),best_);
        if (!(world.troops[best_-1].gear&4)) continue;
        for (size_t b_=0;b_<3 && troop_site(best_)!=3 && troop_site(best_)!=4 && troop_site(best_)!=5;++b_) {
            const unsigned to_=bases_[b_];
            BID(104,troop_site(best_),best_,to_); }
        const unsigned to_=troop_site(best_);
        if (to_!=3 && to_!=4 && to_!=5) continue;
        AWAIT(104,troop_at_site(best_,to_),96,4); } }
    /* Failing that, the largest march to whichever of 3, 4 or 5 has
       atomics to spare. A chief refuses a crowded site (event 11): a
       unit armed there moves on to another of them to make room. */
    { uint8_t tried_[68]={0}, moved_[68]={0};
      for (int r_=0;r_<12 && assault_strength()<1000;++r_) {
        unsigned best_=0, to_=0;
        for (unsigned i=1;i<=67;++i)
            if (!tried_[i] && fielded(i) && (world.troops[i-1].task&15)==4 && !(world.troops[i-1].gear&4) &&
                troop_site(i)!=3 && troop_site(i)!=4 && troop_site(i)!=5 &&
                (!best_ || world.troops[i-1].population>world.troops[best_-1].population))
                best_=i;
        for (size_t b_=0;b_<3 && !to_;++b_) {
            uint8_t st_[7];
            economy_equipment(&world.sites[bases_[b_]-1],st_);
            if (st_[5]) to_=bases_[b_]; }
        if (!best_ || !to_) break;
        tried_[best_]=1;
        const unsigned from_=troop_site(best_);
        BID(104,from_,best_,to_);
        for (unsigned i=1;i<=67 && troop_site(best_)!=to_;++i) {
            if (moved_[i] || !fielded(i) || !(world.troops[i-1].gear&4) || !troop_at_site(i,to_)) continue;
            moved_[i]=1;
            for (size_t m_=0;m_<3 && troop_site(i)==to_;++m_)
                if (bases_[m_]!=to_) { const unsigned on_=bases_[m_]; BID(104,to_,i,on_); }
            if (troop_site(i)!=to_) BID(104,from_,best_,to_); }
        if (troop_site(best_)!=to_) continue;
        AWAIT(104,troop_at_site(best_,to_),96,4);
        ARM(104,to_,best_); } }
    AWAIT(104,assault_strength()>=1000,96,4);
    ROUTE(104,STILGAR,FOLLOW,CHANI,FOLLOW);
    LEAVE(104,1);
    ROUTE(104,NORTH);
    FETCH(104,HAWAT,1);
    CHECK(world.final_assault_stage==2);
    FETCH(104,JESSICA,1);
    LEAVE(104,4);
    ROUTE(104,NORTH,HAWAT,FOLLOW);
    CHECK(world.final_assault_stage==3);
    ROUTE(104,JESSICA,FOLLOW);
    LEAVE(104,46);
    ROUTE(104,NORTH);
    FETCH(104,GURNEY,1);
    LEAVE(104,4);
    ROUTE(104,NORTH);
    ROUTE(104,GURNEY);
    ROUTE(104,STILGAR);
    for (int k_=0;k_<32 && world.final_assault_stage<7;++k_) ROUTE(104,PHASES+1);
    CHECK(world.final_assault_stage>=7);
    LEAVE(104,2);
    ROUTE(200,NORTH);
    CHECK(world.stage==200);

#undef ARMY
#undef RANK
#undef TEND
#undef BID
#undef SEND_SEVEN
#undef SEND_FIVE
#undef SEND_GROUP

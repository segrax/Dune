#include "actors.h"
#include "archive.h"
#include "dispatch.h"
#include "flight.h"
#include "game.h"
#include "hud.h"
#include "map.h"
#include "init.h"
#include "play.h"
#include "room.h"
#include "state.h"
#include "travel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

/* 193DF reads its actor from AL; its callers put it in 47C4 first. */
static int talk_to(unsigned actor)
{
    session.speaker=(uint16_t)actor;
    return dialogue_begin(actor);
}
#endif

/* 190BD..1911A put 1F7E on the menu stack; the rows under test stay. */
static void open_conversation(void)
{
    unsigned keep[sizeof menu/sizeof *menu];
    memcpy(keep,menu,sizeof keep);
    set_command_menu(MENU_CONVERSATION,CLOSE_CONVERSATION,0xff);
    memcpy(menu,keep,sizeof keep);
}

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

/* 13020 and 1D735. Record the control state and indexed compass
   rectangle while talking in every room graph and in open desert. */
static int panel_trace(void)
{
    static const char *const assets[]={"DNVGA.HSQ","ICONES.HSQ"};
    for (int i=0;i<2;++i) {
        size_t size;
        uint8_t *data=archive_load(assets[i],&size);
        CHECK(data && size<=65535);
        uint16_t length=(uint16_t)size;
        fwrite(&length,2,1,stdout);
        fwrite(data,1,size,stdout);
        free(data);
    }
    open_conversation();
    speaker=1;
    world.flight=world.battle=0;
    session.scripted_scene=session.defeat=0;
    for (unsigned type=0;type<=49;++type) {
        for (unsigned room=1;room<=12;++room) {
            if (type==49 ? room>1 : !room_link(type,room)) break;
            world.mode=type==49 ? 0 : 128;
            world.room=(uint8_t)room;
            world.type=(uint8_t)type;
            world.location=type==32 ? 0x100 : 0x11c;
            unsigned exits=play_exits();
            CHECK(hud_draw(page,palette,exits,world.room));
            fputc(world.room,stdout);
            fputc(world.type,stdout);
            fputc(world.mode,stdout);
            fwrite(&world.location,2,1,stdout);
            fwrite(&ui.active_panel,sizeof ui.active_panel,1,stdout);
            for (int y=162;y<193;++y) fwrite(page+320*y+254,1,42,stdout);
        }
    }
    fputc(0,stdout);
    for (int state=0;state<16;++state) {
        world.flight=(state&1) ? 10 : 1;
        world.exploration=(state&2) ? 255 : 0;
        world.flight_panel_lock=(state>>2)&1;
        world.battle=(state>>3)&1;
        CHECK(hud_draw(page,palette,0,0));
        fwrite(&ui.active_panel,sizeof ui.active_panel,1,stdout);
        for (int y=162;y<193;++y) fwrite(page+320*y+254,1,42,stdout);
    }
    world.battle=world.flight_panel_lock=0;
    world.exploration=255;
    CHECK(hud_draw(page,palette,0,0));
    for (int side=-1;side<=1;side+=2)
        for (unsigned angle=0;angle<256;++angle) {
            world.manual_heading=0;
            world.bearing=(uint8_t)angle;
            world.latitude_fraction=0x7777;
            CHECK(turn_flight_item((int8_t)(side*4),1));
            fputc(world.bearing,stdout);
            fputc(world.manual_heading,stdout);
            fwrite(&world.latitude_fraction,2,1,stdout);
        }
    for (int panel=0;panel<3;++panel)
        for (int y=0;y<200;++y)
            for (int x=0;x<320;++x) {
                int index=panel==2 ? flight_control_at(x,y) : panel ? destination_control_at(x,y) :
                    plan_at(x,y) ? 4 : arrow_at(x,y);
                fputc(index,stdout);
            }
    return ferror(stdout)!=0;
}

/* Supply the original slot data and capture every pointer position.
   The checker runs the DOS hit and hover routines on the same inputs. */
static int actor_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    static unsigned pixels[64000];
    static uint8_t targets[64000],hover[64000],click[64000];
    static const unsigned commands[][5]={
        {120,121,167,124,158}, /* overlapping actors and cockpit */
        {120,121,167,124,158}, /* flight suppresses room hits */
        {135,136,137,121,124}, /* unnamed prospector */
        {135,143,137,121,124}, /* named prospector */
        {120,121,134,124,158}, /* actor present during combat */
        {144,145,149,148,0}    /* local conversation, companion speaker */
    };
    world.mode=128;
    world.room=world.site=1;
    world.sites[0].first_troop=0;
    world.sites[0].equipment[1]=1;
    world.companions[0]=1;
    world.companions[1]=4;
    session.room_flags=0;
    for (unsigned i=0;i<sizeof commands/sizeof *commands;++i) {
        room_clear_hits();
        memcpy(menu,commands[i],sizeof menu);
        world.stage=i==2 ? 4 : 5;
        world.battle=i==4;
        world.flight=i==1;
        session.chief_count=session.prospector_slot=0;
        if (i<2) {
            CHECK(room_park_aircraft(page,palette,32,1));
            session.anchors[0]=(ActorAnchor){195,48};
            session.anchors[1]=(ActorAnchor){204,64};
        } else if (i<4) {
            session.chief_count=3;
            session.prospector_slot=2;
            for (unsigned j=0;j<3;++j)
                session.anchors[15+j]=(ActorAnchor){(uint16_t)(30+60*j),31};
        } else if (i==4) {
            session.anchors[14]=(ActorAnchor){287,71};
            world.companions[0]=255;
        } else {
            open_conversation();
            world.companions[0]=1;
            speaker=1;
        }
        /* An empty scene isolates the DOS rectangular target. The
           native wing extension is exercised in tests/travel.c. */
        memset(page,0,sizeof page);
        for (int j=0;j<5;++j) page[320*(160+8*j)+93]=243;
        palette[250]=1;
        for (int y=0;y<200;++y) for (int x=0;x<320;++x) {
            unsigned cmd=play_actor_menu() ? conversation_hover(x,y) : room_command(x,y);
            int at=320*y+x;
            targets[at]=cmd==143 ? (uint8_t)(14+session.prospector_slot) :
                        cmd ? (uint8_t)(cmd-120) : 255;
            hover[at]=255;
            highlight_command(pixels,x,y,cmd);
            for (int j=0;j<5;++j) {
                unsigned *ink=pixels+320*(160+8*j)+93;
                if (*ink) hover[at]=(uint8_t)j;
                *ink=0;
            }
            click[at]=(uint8_t)command_row(x,y);
        }
        fwrite(&world.flight,1,1,stdout);
        fwrite(world.companions,1,2,stdout);
        fwrite(&session.prospector_slot,1,1,stdout);
        fwrite(&session.aircraft_x,2,1,stdout);
        fwrite(&session.aircraft_y,2,1,stdout);
        fwrite(session.anchors,sizeof session.anchors,1,stdout);
        for (int j=0;j<5;++j) fputc((int)menu[j],stdout);
        if (!play_actor_menu()) fwrite(targets,1,sizeof targets,stdout);
        fwrite(hover,1,sizeof hover,stdout);
        fwrite(click,1,sizeof click,stdout);
    }
    int rc=panel_trace();
    if (rc) return rc;
    /* DC58 for the map, globe and destination views. */
    const PanelBounds *views[]={&strategy_bounds,&globe_bounds,
                                &destination_bounds,&destination_bounds};
    ui.mixer_control=0;
    for (unsigned i=0;i<sizeof views/sizeof views[0];++i) {
        set_cursor_rectangle(views[i]);
        for (int y=0;y<200;++y)
            for (int x=0;x<320;++x) putchar(choose_cursor_shape(x,y));
    }
    return 0;
}

static void write_state(void)
{
    fwrite(&world,sizeof world,1,stdout);
    fwrite(&session,sizeof session,1,stdout);
}

static void prepare_room(unsigned n,unsigned type,unsigned room,unsigned pass)
{
    Site *site=&world.sites[n];
    site->type=(uint8_t)type;
    if (pass) {
        site->flags|=16;
        world.stage=5;
        /* A prospector between two chiefs, a Fremen and
           a captive captain in the same settlement. */
        if (n==12) {
            site->first_troop=1;
            for (unsigned t=0;t<5;++t) {
                Troop *troop=&world.troops[t];
                troop->location=(uint16_t)site_offset(site);
                troop->next=t==4 ? 0 : (uint8_t)(t+2);
                troop->task=t==4 ? 0x20 : t==1 ? 0x80 : 0;
                troop->flags=t==4 ? 0x80 : 0;
            }
        }
        for (unsigned k=0;k<12;++k)
            for (unsigned j=0;j<4;++j) {
                int8_t *link=&world.palace_rooms[k].exits[j];
                if (*link < -5) *link &= 127;
            }
    } else site->flags&=0xef;
    for (unsigned id=0;id<16;++id) world.actors[id].site=127;
    world.last_site=(uint16_t)site_offset(site);
    actors_relocate(256u*site->type+1,256u*(n+1)+128);
    world.room=world.last_room=(uint8_t)room;
    world.followers=(1<<4)|(1<<7)|(1<<9);
    for (unsigned id=4;id<=9;++id) {
        Actor *a=&world.actors[id];
        a->flags=(world.followers>>id & 1) ? 64 : 0;
        if (id==7) continue;
        a->room=world.room;
        a->type=world.type;
        a->site=world.site;
        a->mode=world.mode;
    }
    actors_refresh();
    session.interruption=world.discovery=1;
    world.contacted=world.present;
}

/* Exercise every direction in the initial and unlocked room graphs.
   Two companions, bystanders and an absent follower distinguish the
   position test at 136FE from the following bit at 140C9. */
static int movement_trace(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    /* Empty response lists isolate the movement from story vetoes. */
    memset(script_data,0xff,sizeof script_data);
    World initial=world;
    Session start=session;
    uint32_t bytes=(uint32_t)world_map_size;
    fwrite(&bytes,4,1,stdout);
    fwrite(world_map,1,bytes,stdout);
    fwrite(latitude,1,sizeof latitude,stdout);
    unsigned covered[49]={0};
    for (unsigned n=0;n<70;++n) {
        CHECK(initial.sites[n].type<49);
        covered[initial.sites[n].type]=1;
    }
    /* Exercise the unused graph variants at the same physical site. */
    for (unsigned i=0;i<70+49;++i) {
        if (i>=70 && covered[i-70]) continue;
        unsigned n=i<70 ? i : 12;
        unsigned type=i<70 ? initial.sites[n].type : i-70;
        for (unsigned pass=0;pass<3;++pass)
            for (unsigned room=1;room_link(type,room);++room)
                for (unsigned d=0;d<4;++d) {
                    world=initial;
                    session=start;
                    prepare_room(n,type,room,pass);
                    int dest=actors_exit(d);
                    if (pass==2) {
                        if (dest<=0) continue;
                        session.display_flags=0x80;
                    }
                    fputc(d,stdout);
                    fputc(dest,stdout);
                    write_state();
                    DialogueLine line;
                    uint16_t contacted=world.contacted;
                    int result=dest<0 ? travel_walk((int)d,&line) : actors_move(d,&line);
                    CHECK(result==(dest!=0));
                    CHECK(!line.phrase);
                    if (world.stage==200 && session.scripted_scene!=start.scripted_scene) {
                        /* check_movement.py stops the throne entry at the
                           call of 11704 with AX=128Fh, omitting playback;
                           finale_begin runs on into 11707's opcodes. */
                        CHECK(session.scene>SCENES_START);
                        session.scene=SCENES_START;
                        /* 113DB's 12E05 clear lies past that call. */
                        world.contacted=contacted;
                    }
                    write_state();
                    unsigned commands[23];
                    int count=actor_commands(commands);
                    fputc(count,stdout);
                    for (int j=0;j<count;++j) fputc((int)commands[j],stdout);
                }
    }
    return ferror(stdout)!=0;
}

int main(int argc,char **argv)
{
    DialogueLine line;
    uint8_t ids[16];
    CHECK(archive_open("data/DUNE.DAT"));
    CHECK(game_init(2));
    CHECK(state_init());
    if (argc==2 && (!strcmp(argv[1],"--dos") || !strcmp(argv[1],"--movement"))) {
        int result=!strcmp(argv[1],"--dos") ? actor_trace() : movement_trace();
        game_shutdown();
        archive_close();
        return result;
    }
    CHECK(command_row(92,160)<0 && command_row(93,160)==0 && command_row(93,159)<0);
    CHECK(command_row(227,167)==0 && command_row(227,168)==1 && command_row(228,168)<0);
    CHECK(command_row(93,199)==4 && command_row(93,200)<0);
    CHECK(arrow_at(269,163)<0 && arrow_at(270,162)<0 && arrow_at(279,172)<0);
    CHECK(arrow_at(270,172)==0 && arrow_at(285,182)==1 &&
          arrow_at(270,191)==2 && arrow_at(256,182)==3);
    CHECK(plan_at(270,181) && !plan_at(269,181) && !plan_at(280,181));
    CHECK(destination_control_at(268,171)==0 && destination_control_at(268,172)==4 &&
          destination_control_at(267,184)==4 && destination_control_at(268,185)==2);
    dialogue_bootstrap();
    actors_refresh();
    CHECK(actors_in_room(ids) == 1 && ids[0] == 0);
    memset(session.anchors,0xff,sizeof session.anchors);
    session.anchors[0]=(ActorAnchor){100,50};
    CHECK(!actor_command(100,51) && !actor_command(101,50));
    CHECK(actor_command(101,51)==120 && actor_command(132,130)==120);
    CHECK(!actor_command(133,130) && !actor_command(132,131));
    {   /* 19285: the same figure box, then the aircraft (2Fh). */
        unsigned cx=99;
        CHECK(pick_room_actor_or_aircraft(101,51,&cx) && cx==0);
        CHECK(pick_room_actor_or_aircraft(132,130,&cx) && cx==0);
        CHECK(!pick_room_actor_or_aircraft(133,130,&cx));
        session.aircraft_x=200;
        session.aircraft_y=40;
        CHECK(pick_room_actor_or_aircraft(201,40,&cx) && cx==0x2f);
        CHECK(pick_room_actor_or_aircraft(278,99,&cx) && cx==0x2f);
        CHECK(!pick_room_actor_or_aircraft(200,40,&cx) && !pick_room_actor_or_aircraft(279,40,&cx));
        CHECK(!pick_room_actor_or_aircraft(210,39,&cx) && !pick_room_actor_or_aircraft(210,100,&cx));
        session.aircraft_x=session.aircraft_y=0;
        /* 1D50F in the room menu selects the row of the figure's command. */
        ui.menu_top=0x21be;
        ui.menu_stack[0].table=MENU_ROOM;
        ui.room_menu_header.page=0;
        memset(ui.active_menu,0,sizeof ui.active_menu);
        ui.active_menu[0].text=123;
        ui.active_menu[1].text=120;
        world.flight=0;
        runtime.pointer_x=runtime.pointer_y=0;
        refresh_command_menu();
        CHECK(runtime.menu_rows==2 && runtime.hover_row==0xff);
        CHECK(update_command_hover_at(101,51)==1 && runtime.hover_row==1);
        CHECK(update_command_hover_at(110,60)==0 && runtime.hover_row==1);
        CHECK(update_command_hover_at(10,10)==1 && runtime.hover_row==0xff);
        /* Rows drawn from the port's menu[] leave 1D50F nothing to redraw. */
        static const unsigned rows[5]={123,120,0,0,0};
        hud_commands(page,rows);
        CHECK(runtime.menu_rows==0 && runtime.hover_row==0xff);
    }
    CHECK(world.present==1);
    CHECK(actors_exit(0) == 9 && actors_exit(1) == 5);
    CHECK(actors_exit(2) == 4 && actors_exit(3) == 0);
    CHECK(actors_move(3, &line) == 0 && !line.phrase);
    /* Leto interrupts an attempt to leave before speaking to him. */
    CHECK(actors_move(2, &line) == 0 && line.phrase == 31);
    CHECK(world.room == 10 && line.actor == 0);
    CHECK(dialogue_next(&line) == 1 && line.phrase == 1);
    actor_end_dialogue(0);
    CHECK(world.actors[0].flags & 0x20);
    CHECK(actors_move(2, &line) == 1 && world.room == 4);
    CHECK(world.last_room == 4 && world.previous_room == 10);
    CHECK(actors_in_room(ids) == 1 && ids[0] == 1);
    CHECK(!actor_follow(0, 1, &line));
    CHECK(talk_to(1));
    CHECK(actor_follow(1, 1, &line) == 0 && line.phrase == 121);
    CHECK(world.companions[0] == 0xff && !world.followers);

    /* At stage 6 Jessica accepts and reacts to the concealed passage. */
    world.stage = 6;
    CHECK(actor_follow(1, 1, &line) == 1 && line.phrase == 117);
    /* 19608 sets the flag; 1982B inserts the icon when the conversation
       closes, and 19673 draws it straight onto the screen. */
    CHECK(world.companions[0] == 0xff && world.followers == 2 && (world.actors[1].flags & 0x40));
    {
        const PanelBounds *r = &ui.companion_slots[0].bounds;
        memset(page, 0, sizeof page);
        actor_end_dialogue(1);
        CHECK(world.companions[0] == 1 && ui.companion_timer[0] == 16);
        int drawn = 0;
        for (int y = r->top + 1; y < r->bottom; ++y)
            for (int x = r->left + 1; x < r->right; ++x)
                drawn |= page[y * 320 + x];
        CHECK(drawn);
    }
    CHECK(actor_command(36,183)==121 && actor_command(55,195)==121);
    CHECK(!actor_command(35,183) && !actor_command(56,195));
    CHECK(!actor_command(36,182) && !actor_command(36,196));
    CHECK(!actor_command(59,183));
    CHECK(actors_move(2, &line) == 1 && world.room == 7);
    CHECK(world.actors[1].room == 7 && world.present == 2);
    CHECK(!actors_exit(1) && !actors_exit(3));
    CHECK(actors_move(2, &line) == 1 && world.room == 2);
    CHECK(line.actor == 1 && line.phrase == 106 && !actors_exit(3));
    CHECK(dialogue_next(&line) == 1 && line.phrase == 59);
    CHECK(world.stage == 8 && actors_exit(3) == 12);
    CHECK(actors_move(3, &line) == 1 && world.room == 12);
    CHECK(!actor_follow(1, 0, &line) && line.phrase == 125);
    CHECK(actors_move(1, &line) == 1 && world.room == 2);
    CHECK(!actor_follow(1, 0, &line) && line.phrase == 125);
    world.stage = 9;
    CHECK(actor_follow(1, 0, &line) == 1 && world.companions[0] == 1);
    /* 19849 leave_dialogue_closeup only inserts: the icon stays. */
    session.room_flags = 0x80;
    actor_end_dialogue(1);
    CHECK(world.companions[0] == 1);
    session.room_flags = 0;
    /* 197D2: nothing to close without a speaker. */
    uint16_t talker = session.speaker;
    session.speaker = 0xffff;
    actor_end_dialogue(1);
    CHECK(world.companions[0] == 1);
    session.speaker = talker;
    actor_end_dialogue(1);   /* 1982E remove_companion_icon */
    CHECK(world.companions[0] == 0xff);
    CHECK(!world.followers && !(world.actors[1].flags & 0x40));
    CHECK(actors_move(2, &line) == 1 && world.room == 1);
    CHECK(world.actors[1].room == 2 && actors_exit(2) == -3);

    /* Site 13 is the original starting location of Gurney. */
    CHECK(state_init());
    dialogue_bootstrap();
    actors_relocate(1, 0x0d80);
    CHECK(actors_exit(0) == 2);
    CHECK(actors_move(0, &line) == 1 && world.room == 2);
    CHECK(actors_in_room(ids) == 2 && ids[0] == 4 && ids[1] == 14);
    CHECK(world.present==((1<<4)|(1<<14)));
    CHECK(talk_to(4));
    CHECK(dialogue_next(&line) == 1 && line.phrase == 305);
    CHECK(world.stage == 1 && world.actors[3].site == 1);
    CHECK(actor_follow(4, 1, &line) == 1 && line.phrase == 370);
    actor_end_dialogue(4);
    CHECK(actors_move(2, &line) == 1 && world.room == 1);
    CHECK(world.actors[4].room == 1 && world.companions[0] == 4);
    actors_relocate(0x2004, 0x0180);
    CHECK(actors_in_room(ids) == 3);
    CHECK(ids[0] == 1 && ids[1] == 3 && ids[2] == 4);
    CHECK(!actor_follow(12, 1, &line));
    CHECK(actors_move(4, &line) == -1);
    /* Three chiefs including the prospectors in the middle slot.
       Hovering never switches the chief selected by an earlier click. */
    unsigned commands[23];
    Actor *chief=&world.actors[15];
    chief->room=world.room;
    chief->type=world.type;
    chief->mode=world.mode;
    chief->site=world.site;
    world.present|=1<<15;
    session.chief_count=3;
    session.prospector_slot=2;
    world.stage=5;
    CHECK(actor_commands(commands)==6);
    CHECK(commands[0]==121 && commands[1]==123 && commands[5]==124);
    CHECK(commands[2]==135 && commands[3]==143 && commands[4]==137);
    CHECK(actor_from_command(137)==15 && session.chief_slot==2);
    memset(session.anchors,0xff,sizeof session.anchors);
    session.anchors[16]=(ActorAnchor){80,20};
    CHECK(actor_command(90,50)==143 && session.chief_slot==2);
    CHECK(actor_from_command(143)==15 && session.chief_slot==1);
    /* 19381 does not test 476A: slot three of three chiefs is taken. */
    CHECK(actor_from_command(138)==15 && session.chief_slot==3 && actor_from_command(144)<0);
    CHECK(actor_from_command(135)==15 && session.chief_slot==0);
    world.stage=4;
    CHECK(actor_command(90,50)==136);
    session.prospector_slot=0;
    CHECK(actor_from_command(143)==15 && !session.chief_slot);
    /* 1406B. The companion moves, but the roster remains pending. */
    memset(script_data,0xff,sizeof script_data);
    session.display_flags=0x80;
    world.contacted=world.present;
    CHECK(actors_move(2,&line)==1 && world.room==7 && world.actors[4].room==7);
    CHECK(world.event==5 && world.contacted==world.present && (world.present&2));
    game_shutdown();
    archive_close();
    return 0;
}

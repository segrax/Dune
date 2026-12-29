/* Emit native dialogue scan records for tools/check_dialogue.py: 19F40
   prepare_dialogue_display, 19F31 select_dialogue_group, 19F8B
   scan_special_dialogue, 19702 scan_actor_event_list, 196F1
   check_actor_event, 196D8 flight_companion_event, 19719
   next_telepathic_report, 195E2 invite_follower, 19533
   dismiss_follower and 19F9E scan_dialogue_lines (into 1A03F), each
   on a random world, Session, script read flags and speaker. 12AD8
   location_message_is_local (into 12B00) and 12B00 local_report run
   on a random oldest location record, present mask and site, with a
   prior summary site (the port keeps the fields where there is none).
   13520 room_event_reaction runs on a random speaker, reminder list,
   event (not the flight events 3 and 4, whose 1F92/1F9E menus are
   play.c's), scene flag and prior reaction; the last byte says 13551
   began the dialogue through dialogue_begin (193DF). 19761
   scan_actor_final_list runs on a random actor, 14 in a quarter.

   The probe includes dialogue.c for its statics and actors.c so that
   its dialogue_begin calls are counted. 18C8A erase_previous_phrase
   and 1D323 show_command_menu are drawing callees: both sides count
   their calls. Each state record carries DS:0000..3CBB, Session, the
   script at AA76, the history at CS:00AA, the D824 seed and CE7A
   ticks, before and after the native call. */
#define erase_previous_phrase probe_erase_previous_phrase
#define show_command_menu probe_show_command_menu
#define play_actor_commands probe_play_actor_commands
#include "../src/dialogue.c"
static unsigned begin_calls;
static int probe_dialogue_begin(unsigned actor)
{
    ++begin_calls;
    return dialogue_begin(actor);
}
#define dialogue_begin probe_dialogue_begin
#include "../src/actors.c"
#undef dialogue_begin
#undef erase_previous_phrase
#undef show_command_menu
#undef play_actor_commands
#include "actors.h"
#include "archive.h"
#include "dos_image.h"
#include "messages.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned erase_calls, menu_calls;

void probe_erase_previous_phrase(unsigned char *target)
{
    (void)target;
    ++erase_calls;
}

void probe_show_command_menu(uint16_t table,uint16_t close)
{
    (void)table; (void)close;
    ++menu_calls;
}

/* 190BD, a counted RET in DOS: the port's play layer installs and draws
   the 1F7E menu. */
void probe_play_actor_commands(unsigned id)
{
    (void)id;
}

static uint32_t seed=0x2468ace1u;

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void emit_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,sizeof session,stdout);
    fwrite(script_data,1,sizeof script_data,stdout);
    fwrite(story_history,1,sizeof story_history,stdout);
    put_word(random_masked_state());
    put_word((uint16_t)runtime.ticks);
    put_word(text_colours);
}

static World base_world;
static Session base_session;
static Interface base_ui;
static uint8_t base_script[sizeof script_data], base_history[sizeof story_history];

static unsigned random_troop(void)
{
    return (unsigned)(offsetof(World,troops)+rnd(67)*sizeof(Troop));
}

static void randomize(unsigned actor)
{
    world=base_world;
    session=base_session;
    ui=base_ui;
    memcpy(script_data,base_script,sizeof script_data);
    memcpy(story_history,base_history,sizeof story_history);
    uint8_t *fields=(uint8_t *)&world;
    for (unsigned n=rnd(64);n--;) fields[rnd(256)]=(uint8_t)rnd(256);
    /* The nearest-site records always name a site record (or zero). */
    world.nearest_site=base_world.nearest_site;
    world.nearest_known_site=base_world.nearest_known_site;
    world.nearest_hidden_site=base_world.nearest_hidden_site;
    world.nearest_known_fort=base_world.nearest_known_fort;
    world.nearest_hidden_fort=base_world.nearest_hidden_fort;
    for (unsigned i=0;i<16;++i) {
        if (!rnd(3)) world.actors[i].flags^=(uint8_t)(1u<<rnd(8));
        world.actors[i].joined=(uint16_t)rnd(65536);
        world.actors[i].left=(uint16_t)rnd(65536);
    }
    world.panel_frame=0;                        /* 11803 returns */
    world.book_enabled=(uint8_t)(rnd(2) ? 0 : rnd(256));
    world.final_assault_stage=(uint8_t)(rnd(2) ? 4 : rnd(8));
    world.current_view=(uint8_t)rnd(256);
    world.out_of_range=(uint8_t)rnd(256);
    world.event=(uint8_t)rnd(16);
    ui.captions=(uint8_t)rnd(3);
    ui.saved_captions=(uint8_t)rnd(3);
    ui.caption.flags=(uint16_t)rnd(65536);
    session.speaker=(uint16_t)actor;
    session.actor_offset=(uint16_t)(0xfd8+16*(rnd(3) ? actor&15 : rnd(16)));
    session.dialogue_group=(uint16_t)((actor&15)*8+rnd(4));
    session.display_flags=(uint8_t)(rnd(2) ? 0 : rnd(256));
    session.skip_mask=(uint8_t)(rnd(2) ? 0x80 : rnd(256));
    session.mirror_portraits=(uint8_t)rnd(256);
    session.response=(uint8_t)rnd(256);
    session.end_dialogue=(uint8_t)(rnd(4) ? 0 : 1);
    session.phrase_next=0;                      /* a one-page line */
    session.shared_voice=(uint8_t)rnd(2);
    session.contact_troop=(uint16_t)random_troop();
    session.fremen=(uint16_t)random_troop();
    session.margin_left=(uint16_t)rnd(65536);
    session.margin_right=(uint16_t)rnd(65536);
    session.phrase=(uint16_t)rnd(65536);
    session.phrase_mode=(uint8_t)rnd(256);
    unsigned report=SCRIPT+group_start(122);
    switch (rnd(4)) {
    case 0: session.next_line=0; break;
    case 1: session.next_line=END_LIST; break;
    default: session.next_line=(uint16_t)(report+4*rnd(8));
    }
    for (unsigned g=0;g<136;++g)
        for (unsigned off=group_start(g);off+4<=sizeof script_data &&
             word(script_data+off)!=END_LIST;off+=4)
            if (!rnd(3)) script_data[off]^=0x80;
    runtime.ticks=rnd(65536);
    text_colours=(uint16_t)rnd(65536);
    draw_character=NULL;
    erase_calls=menu_calls=0;
}

static void (*large_font)(uint8_t *,unsigned);

static uint16_t random_site(void)
{
    return (uint16_t)(offsetof(World,sites)+rnd(70)*sizeof(Site));
}

/* 12AD8 and 12B00: the oldest record 1190..1194, 12 and 114E. */
static void report_query(unsigned op)
{
    unsigned actor=rnd(4) ? rnd(16) : rnd(64);
    if (rnd(4)==0) actor=15;
    randomize(actor);
    world.summary_site=random_site();
    world.location=random_site();
    world.present=(uint16_t)rnd(65536);
    if (rnd(2)) world.present|=(uint16_t)(1u<<(actor&15));
    unsigned choice=rnd(3);
    uint16_t site=choice==0 ? 0 : choice==1 ? world.location : random_site();
    uint8_t event=(uint8_t)(rnd(4) ? 1+rnd(14) : rnd(256));
    world.location_message_count=(uint8_t)(1+rnd(9));
    uint8_t *p=world.location_messages;
    p[0]=event; p[1]=(uint8_t)actor; p[2]=(uint8_t)site; p[3]=(uint8_t)(site>>8);
    unsigned ax=event|actor<<8;
    putchar(op+1);
    put_word(op==10 ? rnd(65536) : ax);
    put_word(site);                             /* DI for 12B00 */
    emit_state();
    DialogueLine line;
    int result=0, local=1;
    if (op==10) local=location_message_is_local(&line,&result);
    else result=local_report(event,actor,site,&line);
    emit_state();
    put_word(0);
    putchar(result);
    putchar(draw_character==large_font);
    putchar(erase_calls);
    putchar(menu_calls);
    putchar(local);
}

/* 13520 room_event_reaction on actor SI=0FD8+16*id, with a reminder
   from the speaker at 114E in half the cases, a scene running (4774)
   or a prior reaction (47A7) in some. The next to last byte says the
   dialogue began (193DF), the last that a story scene began (11771). */
static void reaction_query(void)
{
    unsigned actor=rnd(16);
    randomize(actor);
    world.location=random_site();
    world.summary_site=random_site();
    if (rnd(2)) world.event=(uint8_t)(100+rnd(156));
    if (world.event==3 || world.event==4) world.event=(uint8_t)(5+rnd(95));
    session.scripted_scene=(uint8_t)(rnd(3) ? 0 : 1+rnd(255));
    session.reaction=(uint8_t)(rnd(6) ? 0 : 1+rnd(3));
    world.location_message_count=(uint8_t)rnd(11);
    for (unsigned i=0;i<10;++i) {
        uint8_t *p=world.location_messages+4*i;
        unsigned who=rnd(3) ? actor : rnd(16);
        uint16_t site=rnd(3) ? world.location : random_site();
        p[0]=(uint8_t)(rnd(4) ? 1+rnd(14) : rnd(256));
        p[1]=(uint8_t)who; p[2]=(uint8_t)site; p[3]=(uint8_t)(site>>8);
    }
    putchar(13);
    put_word(0);
    put_word(0xfd8+16*actor);
    emit_state();
    DialogueLine line;
    uint8_t scene=session.scripted_scene;
    begin_calls=0;
    int result=room_event_reaction(actor,&line);
    if (result<0) {
        fprintf(stderr,"13520 failed\n");
        exit(1);
    }
    emit_state();
    put_word(0);
    putchar(result);
    putchar(draw_character==large_font);
    putchar(erase_calls);
    putchar(menu_calls);
    putchar(begin_calls);
    putchar(session.scripted_scene!=scene);
}

/* 19761 scan_actor_final_list on AX, the independent Fremen (14) in a
   quarter of the cases so that 131F6 exports the troop at 4756. */
static void final_query(void)
{
    unsigned actor=rnd(4) ? rnd(16) : 14;
    randomize(actor);
    putchar(14);
    put_word(actor);
    put_word(0);
    emit_state();
    DialogueLine line;
    int result=scan_actor_final_list(actor,&line);
    if (result<0) {
        fprintf(stderr,"19761 failed\n");
        exit(1);
    }
    emit_state();
    put_word(0);
    putchar(result);
    putchar(draw_character==large_font);
    putchar(erase_calls);
    putchar(menu_calls);
}

static void query(unsigned op)
{
    static const unsigned actors[10]={17,17,17,17,16,16,1,12,12,17};
    unsigned actor=rnd(actors[op]);
    if (op==0 && rnd(2)) actor=2;
    if (op==6) actor=rnd(17);
    unsigned arg=actor, si=0;
    randomize(actor);
    if (op==1) arg=5+rnd(2);
    if (op==2 || op==9) si=SCRIPT+group_start(rnd(136));
    if (op==9 && !rnd(4)) {
        unsigned off=si-SCRIPT;
        while (word(script_data+off)!=END_LIST && rnd(2)) off+=4;
        si=SCRIPT+off;
    }
    putchar(op+1);
    put_word(arg);
    put_word(si);
    emit_state();
    DialogueLine line;
    int result=1;
    switch (op) {
    case 0: prepare_dialogue_display(); break;
    case 1: si=select_dialogue_group(arg); break;
    case 2: result=scan_special_dialogue(&si,&line); break;
    case 3: result=scan_actor_event_list(arg,&line); break;
    case 4: result=check_actor_event(arg,&line); break;
    case 5: result=flight_companion_event(arg,&line); break;
    case 6: result=next_telepathic_report(&line); break;
    case 7: result=invite_follower(arg,&line); break;
    case 8: result=dismiss_follower(arg,&line); break;
    default: result=scan_dialogue_lines(&si,&line,0); break;
    }
    if (result<0) {
        fprintf(stderr,"op %u failed\n",op);
        exit(1);
    }
    emit_state();
    put_word(si);
    putchar(result);
    putchar(draw_character==large_font);
    putchar(erase_calls);
    putchar(menu_calls);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !valid_scripts() || conditions.size>65535) return 1;
    select_large_font();
    large_font=draw_character;
    base_world=world;
    base_session=session;
    base_ui=ui;
    memcpy(base_script,script_data,sizeof script_data);
    memcpy(base_history,story_history,sizeof story_history);
    putchar(0x80);
    put_word((unsigned)conditions.size);
    fwrite(conditions.bytes,1,conditions.size,stdout);
    for (unsigned i=0;i<2400;++i) query(i%10);
    for (unsigned i=0;i<480;++i) report_query(10+i%2);
    for (unsigned i=0;i<480;++i) reaction_query();
    for (unsigned i=0;i<240;++i) final_query();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

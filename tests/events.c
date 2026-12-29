#include "dispatch.h"
#include "archive.h"
#include "actors.h"
#include "events.h"
#include "game.h"
#include "init.h"
#include "play.h"
#include "picker.h"
#include "portrait.h"
#include "state.h"
#include "text.h"
#include "transition.h"
#include "timegame.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* The retired PLAY_ACTOR: 1F7E or a chief's report up, and the inset
   dispatched over a report. */
static int actor_mode(void)
{
    return play_actor_menu() || (dispatch_open() && menu_stack_holds_close(CLOSE_CHIEF));
}

/* The room, with neither a sequence, a phrase nor the actor
   menu up. */
static int room_mode(void)
{
    return !play_in_flight() && !play_sequence() && !play_speaking() && !actor_mode();
}
#define CHECK(e) do { if (!(e)) { printf("Failed %s at %d\n",#e,__LINE__); return 1; } } while(0)

/* The film's clock, through the PlayWaits a window supplies: each wait
   inside 1C8FB logs the frame and panel changes at the tick they were
   made, counted from 1C8FF. */
enum { LOG_SIZE=512 };
static struct {
    int running;
    uint16_t origin, flash_ticks, closed_at;
    unsigned count, flash_waits, after_movie;
    struct { unsigned tick; int frame; unsigned panel; } log[LOG_SIZE];
} film;

static void log_film(int frame,uint16_t at)
{
    unsigned tick=(uint16_t)(at-film.origin);
    if (film.count && film.log[film.count-1].frame==frame &&
        film.log[film.count-1].panel==world.panel_frame) return;
    if (film.count<LOG_SIZE) {
        film.log[film.count].tick=tick;
        film.log[film.count].frame=frame;
        film.log[film.count].panel=world.panel_frame;
        ++film.count;
    }
}

/* 13723's waits: under the sun, then 10E77 and 13760 (the waits at
   which the film's frame changed, and the game time after the film). */
static struct {
    unsigned sun, film, changes, change[8];
    int frame;
    uint16_t ticks;
} rescue_log;

static void film_tick(void)
{
    if (event_clip_running()) {
        if (!film.running) {
            film.running=1;
            film.origin=(uint16_t)runtime.ticks;
        }
        log_film(movie.shown,(uint16_t)runtime.ticks);
    } else if (film.running) {
        /* 117E6 raises the restored panel after 1C91E closes the film. */
        if (!film.after_movie) film.closed_at=(uint16_t)runtime.ticks;
        ++film.after_movie;
    } else if (rescue_sun_running()) ++rescue_log.sun;
    else if (rescue_running()) {
        if (movie.shown!=rescue_log.frame && rescue_log.changes<8)
            rescue_log.change[rescue_log.changes++]=rescue_log.film;
        rescue_log.frame=movie.shown;
        if (!movie.shown && rescue_log.changes==7 && rescue_log.film==rescue_log.change[6])
            rescue_log.ticks=world.ticks;
        ++rescue_log.film;
    } else {
        ++film.flash_waits;
        film.flash_ticks=world.ticks;
    }
    time_interrupt(1,1);
}

static const PlayWaits film_waits={film_tick,NULL,NULL,NULL};

static void start_film_log(void)
{
    memset(&film,0,sizeof film);
}

/* 1C8FB has returned: the end of the film at the last frame's tick. */
static void end_film_log(void)
{
    log_film(0,film.after_movie ? film.closed_at : (uint16_t)runtime.ticks);
    film.running=0;
}

/* The frame on the screen TICK ticks after 1C8FF. */
static int film_frame(unsigned tick,unsigned *panel)
{
    int frame=-1;
    for (unsigned i=0;i<film.count && film.log[i].tick<=tick;++i) {
        frame=film.log[i].frame;
        if (panel) *panel=film.log[i].panel;
    }
    return frame;
}

/* Compare every change in panel state, current frame and end marker
   against the CD routines. */
static int clock_cases(int trace)
{
    for (unsigned panel=0;panel<=10;++panel) {
        CHECK(state_init());
        play_new();
        CHECK(scene_open(PALACE));
        session.defeat=2;
        world.panel_frame=(uint8_t)panel;
        for (unsigned id=12;id<=13;++id) {
            start_film_log();
            if (id==12) CHECK(event_defeat()==1);
            else {
                world.panel_frame=(uint8_t)panel;
                CHECK(event_restore()==1);
            }
            end_film_log();
            CHECK(film.after_movie==(id==13 ? 10*8u : 0));
            CHECK(film.log[0].tick==0 && film.log[0].frame==1 &&
                  film.log[0].panel==(panel ? panel-1 : 0));
            for (unsigned i=0;i<film.count;++i)
                if (trace) printf("%u %u %u %d %u\n",id,panel,film.log[i].tick,film.log[i].frame,film.log[i].panel);
            CHECK(id==12 ? defeat_open() : room_mode() && !defeat_open());
        }
    }
    return 0;
}

int main(int argc,char **argv)
{
    CHECK(archive_open("data/DUNE.DAT") && game_init(1) && text_init());
    play_set_waits(&film_waits);
    int trace=argc==2 && !strcmp(argv[1],"--clock");
    CHECK(!clock_cases(trace));
    if (trace) return 0;
    for (int i=2;i<=7;++i) {
        if (i==5) continue;
        CHECK(state_init());
        play_new();
        CHECK(scene_open(PALACE));
        session.defeat=(uint8_t)i;
        uint16_t before=world.ticks;
        start_film_log();
        CHECK(event_defeat()==1);
        end_film_log();
        /* 10D45: 66 steps of three ticks under a still clock. */
        CHECK(film.flash_waits==198 && film.flash_ticks==before);
        unsigned depth=1;
        /* 1181E rewinds all ten panel frames before the first HNM
           poll. The 80-tick wait outlasts the 66-tick frame period. */
        CHECK(film_frame(79,&depth)==1 && !depth && film_frame(80,NULL)==2);
        CHECK(film_frame(1597,NULL)==24 && film_frame(1598,NULL)==0);
        CHECK(world.ticks==0x16c5 && defeat_open() && !movie.data);
        CHECK(menu[0]==186 && menu[1]==180 && menu[2]==187 && menu[3]==149 && !menu[4]);
        /* 10E1F's 1A6CC speaks FFFh of the face, whose high nibble 1A6D4
           flips for the repeat. */
        char first[16];
        CHECK(test_voice_active() && strlen(dialogue_voice_name())<sizeof first);
        strcpy(first,dialogue_voice_name());
        CHECK(!memcmp(first+5,"FFF",3));
        CHECK(event_repeat() && test_voice_active());
        CHECK(!memcmp(first,dialogue_voice_name(),9) && first[9]!=dialogue_voice_name()[9]);
        /* 20A2's Exit (BBh) is 10E3E and 20B6's Cancel 1D2E2. */
        CHECK(get_active_menu_table()==MENU_DEFEAT);
        CHECK(call_near(NEAR_EXIT_MENU,1)==DISPATCH_REDRAW);
        CHECK(defeat_open() && get_active_menu_table()==MENU_EXIT && menu[0]==184 && menu[1]==185);
        call_near(NEAR_CLOSE_MENU,1);
        CHECK(get_active_menu_table()==MENU_DEFEAT && menu[0]==186 && menu[3]==149);
        start_film_log();
        CHECK(event_restore()==1);
        end_film_log();
        CHECK(film_frame(239,NULL)==24 && film_frame(240,NULL)==0);
        CHECK(room_mode() && !session.defeat);
    }
    CHECK(state_init());
    play_new();
    CHECK(scene_open(PALACE));
    actors_relocate(0x2001,0x0180);
    CHECK(play_room() && play_move(2)==1);
    {
        unsigned rows[5];
        CHECK(world.mode!=128 && play_location_commands(rows)>1 && rows[1]==(168|COMMAND_DISABLED));
    }
    uint16_t before=world.ticks;
    for (unsigned i=1;i<=68;++i) {
        memset(&rescue_log,0,sizeof rescue_log);
        rescue_log.frame=-1;
        before=world.ticks;
        CHECK(play_move(2)==1);
        unsigned hold=i>=20 && (i-20)%16==0 ? (1+(i-20)/16)*256 : 0;
        CHECK(rescue_log.sun==hold && !play_in_flight() && !play_sequence());
        if (i<68) CHECK(!rescue_log.film && world.ticks==before);
    }
    /* 10E80's first frame, five frame changes, each after the film's
       ten-tick period and the previous 3Ch scatter, close_hnm, 1181E's
       ten poses of eight ticks, then 13760's two dissolves. */
    CHECK(rescue_log.changes==7 && rescue_log.change[0]==0);
    for (unsigned n=1;n<=6;++n) CHECK(rescue_log.change[n]==10+(n-1)*(SCATTER_MS/5));
    CHECK(rescue_log.film==10+5*(SCATTER_MS/5)+10*8+2*(DISSOLVE_MS/5));
    CHECK(rescue_log.ticks==before && world.ticks==before+5);
    CHECK(world.site==1 && world.room==10);
    CHECK(play_speaking() && speaker==0 && session.reaction && !world.desert_rescue);
    play_reset();
    CHECK(state_init());
    play_new();
    CHECK(scene_open(PALACE));
    actors_relocate(0x2001,0x0180);
    CHECK(play_room() && play_move(2)==1);
    world.stage=79;
    CHECK(play_worm()==1 && destination_open() && world.flight==8);
    CHECK(menu[0]==163 && !menu[1] && page[33*320+77]==245 && page[44*320+80]==252);
    CHECK(play_room()==1 && !world.flight && world.stage==79);
    CHECK(play_worm()==1);
    int x,y;
    CHECK(find_destination(13,&x,&y,play_pan));
    start_film_log();
    CHECK(play_choose_destination(x,y)==1);
    end_film_log();
    CHECK(!event_clip_running() && world.stage==80);
    CHECK(film_frame(24,NULL)==1 && film_frame(25,NULL)==2);
    CHECK(film_frame(1324,NULL)==53 && film_frame(1325,NULL)==0 && play_in_flight());
    CHECK(menu[0]==169 && menu[1]==88 && world.flight==10);
    CHECK(play_flight_command(88)==1 && destination_open());
    CHECK(play_continue_flight()==1 && world.flight==10 && play_in_flight());
    CHECK(play_flight_command(88)==1 && find_destination(13,&x,&y,play_pan));
    CHECK(play_choose_destination(x,y)==1);
    CHECK(play_in_flight() && world.flight==10 && session.flight_progress==1);
    for (int i=0;i<200 && play_in_flight();++i) CHECK(play_flight_step()>=0);
    CHECK(world.mode==128 && world.site==13 && world.sites[0].equipment[1]==1 && world.sites[12].equipment[1]==0);
    play_reset();
    scene_close();
    text_close();
    game_shutdown();
    archive_close();
    return 0;
}

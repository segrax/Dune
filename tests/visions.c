#include "visions.h"
#include "dispatch.h"
#include "game.h"
#include "hud.h"
#include "play.h"
#include "archive.h"
#include "dialogue.h"
#include "init.h"
#include "state.h"
#include "book_turn.h"
#include "text.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* play_book_clip's waits: the film's sound as the window takes it on
   the first wait of the film. */
static struct { int audio; size_t length; unsigned ticks, skip_at, skips; } film;

static void film_tick(void)
{
    if (visions_film()) {
        if (!film.ticks++) {
            unsigned char *audio=movie_voice(&movie,&film.length);
            film.audio=audio && film.length;
            free(audio);
        }
    }
    time_interrupt(1,1);
}

/* 1DD63: a key once the film has run SKIP_AT waits. */
static int film_skip(void)
{
    if (!film.skip_at || film.ticks<film.skip_at) return 0;
    ++film.skips;
    return 1;
}

static const PlayWaits film_waits={film_tick,NULL,NULL,film_skip};

/* 109F5 starts the credits clock inside 1B016's turn, whose 1C108
   waits then count on it. Count those ticks so a check can start the
   film's clock after the turn. */
static unsigned credits_backlog;

static void credits_tick(void)
{
    time_interrupt(1,1);
    if (visions_clip()==20) ++credits_backlog;
}

static const PlayWaits credits_waits={credits_tick};

int main(void)
{
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !text_init()) return 1;
    dialogue_bootstrap();
    /* 11BF starts at AAh; from the cover 1AFB5 shows the page there. */
    if (world.history_cursor!=0xaa || visions_begin()!=1 || visions_clip() ||
        next_book_page()!=1 || visions_clip()!=25 || next_book_page()!=1 ||
        visions_clip()!=26 || world.history_cursor!=0xac) return 1;
    visions_close();
    if (world.history_end!=0xae) return 1;
    world.history_end=0x138;
    if (visions_append_movies()) return 1;
    world.history_end=0xae;
    /* 1D820: the pass appends them for V (2Fh) only with Ctrl held. */
    runtime.scan_code=0x2f;
    game_event_loop();
    if (world.history_end!=0xae) return 1;
    runtime.ctrl_key=0xff;
    game_event_loop();
    runtime.scan_code=runtime.ctrl_key=0;
    if (world.history_end!=0xc2 ||
        memcmp(story_history+4,clip_keys+4,20) ||
        story_history[24] || story_history[25] || visions_append_movies()) return 1;
    if (book_control_at(30,170)!=0 || book_control_at(50,170)!=1 ||
        book_control_at(70,170)!=2 || book_control_at(275,177)!=2 ||
        book_control_at(315,177)!=-1) return 1;
    /* Reopening keeps 11BF: the cover turns to the page last shown, and
       the left arrow on the cover does nothing (1AFCC). */
    int ok=visions_begin()==1 && previous_book_page()==0 &&
        next_book_page()==1 && visions_clip()==26 && previous_book_page()==1;
    play_set_waits(&film_waits);
    for (int i=25; i<=36; ++i) {
        if ((i>25 && next_book_page()!=1) || visions_clip()!=i) {
            printf("Replay %d failed to open\n",i);
            ok=0;
            break;
        }
        if (i==25) {
            /* A skip ends the film at once (1C9EB), and 1C9F1
               clear_pending_key takes the key. */
            memset(&film,0,sizeof film);
            film.skip_at=500;
            int skipped=play_book_clip();
            if (skipped!=1 || film.ticks!=500 || film.skips!=2 || movie.data ||
                book_frame(NULL) || visions_clip()!=25) ok=0;
        }
        memset(&film,0,sizeof film);
        int result=play_book_clip();
        printf("Replay %d, audio bytes %zu, completion %d, %u ticks\n",i,film.length,result,film.ticks);
        if ((!film.audio && i!=36) || result!=1 || movie.data || visions_clip()!=i ||
            book_frame(NULL) || film.ticks<film.length*200/11025) ok=0;
    }
    play_set_waits(&credits_waits);
    /* 1B016 starts the credits on the last page. 10A38 refreshes
       only the viewport. The right arrow then does nothing (1B00A);
       turning left removes the callback. */
    static uint8_t panel[48*320],last[152*320];
    memcpy(panel,page+152*320,sizeof panel);
    credits_backlog=0;
    if (next_book_page()!=1 || visions_clip()!=20 || movie.shown!=1 ||
        (runtime.ticks-=credits_backlog,0) || runtime.callbacks.count!=1 ||
        ui.book_clip_item.flags || visions_play() || visions_tick(34)!=1 ||
        movie.shown!=1 || visions_tick(1)!=1 || movie.shown!=2 ||
        next_book_page()!=0 || movie.shown!=2 ||
        visions_tick(35*999-1)!=1 || movie.shown!=1000 ||
        memcmp(panel,page+152*320,sizeof panel) ||
        previous_book_page()!=1 || movie.data || visions_clip()!=36 ||
        runtime.callbacks.count) ok=0;
    play_set_waits(NULL);
    if (next_book_page()!=1 || visions_tick(600000)!=0 || movie.data ||
        visions_clip()!=20 || memcmp(panel,page+152*320,sizeof panel)) ok=0;
    memcpy(last,page,sizeof last);
    if (visions_tick(500)!=0 || memcmp(last,page,sizeof last)) ok=0;
    /* 1AF76: off the cover the topic first turns to the cover; a topic
       without a page stays there. */
    for (int i=0; i<4; ++i) {
        int empty=i && (ui.book_menu[i].text&MENU_DISABLED);
        if (select_book_topic(i)!=1 || !visions_clip()!=empty ||
            !(world.book_enabled&2)!=!empty ||
            (!empty && ui.book_page!=(i ? (unsigned)(i*4)<<8|0x1c : 0)) ||
            (!(menu[i]&COMMAND_DISABLED) && !(menu[i]&COMMAND_SELECTED))) ok=0;
        printf("Topic %d: %s, clip %d\n",i,empty ? "no page" : "page",visions_clip());
    }
    visions_close();
    if (world.book_enabled || movie.data) ok=0;
    /* 1AEDE open_book: 1AEEC pause_game_time adds to 2788, which 1B18E
       close_book clears. Its 11877 puts back the mixer's caption mode
       (1187D) over the one 15A1A or 1A0FE chose. */
    ui.time_paused=0;
    ui.saved_captions=0;
    if (play_room()!=1 || open_book()!=1 || ui.time_paused!=1 ||
        !world.book_enabled || (ui.captions=1, close_book())!=1 ||
        ui.time_paused || ui.captions) {
        printf("open_book pause failed\n");
        ok=0;
    }
    game_shutdown();
    text_close();
    archive_close();
    return !ok;
}

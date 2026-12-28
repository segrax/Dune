#include "events.h"
#include "dialogue.h"
#include "effects.h"
#include "dispatch.h"
#include "flight.h"
#include "game.h"
#include "globe.h"
#include "slots.h"
#include "hud.h"
#include "music.h"
#include "panel.h"
#include "play.h"
#include "phrase.h"
#include "portrait.h"
#include "state.h"
#include "room.h"
#include "timegame.h"
#include "text.h"
#include <string.h>

static unsigned cause;
/* Port: the active blocking movie, exposed to the window. */
enum { NONE, DEFEAT=12, RESTORE=13, RIDE=14 };
static unsigned sequence, restore_slot;
static uint8_t obituary_page[320*200];
static unsigned obituary_palette[256];

/* Port: DBD6 while the blocking 1C8FB loop owns the display. */
static uint8_t film_back[320*200];

static uint8_t film_decoded[320*200]; /* DBDE, separate from the 1C517 overlay */

/* 1C8FB play_hnm_with_panel_callback: 1C8FF start_hnm and the first
   frame, 1C906 present, 1C909 the callback, then 1C90B polls
   poll_hnm_frame_change until DBE8 moves, presents it (1C910) and polls
   the music (1C913) until 1C916 check_hnm_status ends the film. The
   1CAD4 clock starts at 1C8FF, so a callback longer than a period makes
   the second frame due at once. No game_event_loop runs, so no input.
   The lower panel and the untouched palette ranges stay. */
static int play_hnm_with_panel_callback(unsigned id,int (*callback)(void))
{
    memcpy(film_decoded,page,sizeof film_decoded);          /* 1C8FB 1C07C */
    if (!movie_start(&movie,id,film_decoded,palette)) return -1; /* 1C8FF */
    sequence=id;
    hud_save_panel_background(film_decoded);             /* 1CA30 */
    memcpy(film_back,film_decoded,sizeof film_back);
    int status=present_view_rect(page,film_back) ? callback() : -1; /* 1C902, 1C909 */
    while (status>0) {
        int changed;
        while (!(changed=movie_frame_changed(&movie,film_decoded,palette))) /* 1C90B */
            wait_irq();
        if (changed<0) {
            status=-1;
            break;
        }
        memcpy(film_back,film_decoded,sizeof film_back);  /* 1CC96 */
        if (!present_view_rect(page,film_back)) status=-1; /* 1C910 */
        poll_music();                                      /* 1C913 */
        if (movie_finished(&movie)) break;                 /* 1C916 1CC85 */
    }
    portrait_save_backdrop(film_back);                      /* 1C91B */
    hud_save_panel_background(film_back);
    movie_close(&movie);                                    /* 1C91E close_hnm */
    sequence=NONE;
    return status;
}

static int present_defeat(void);

static unsigned sky_target[256], flash_colors[256];
static unsigned sky_fade;
static int desert;

/* 391D: one step of the sky's fade from the flash to its target (46D7
   down to 0). */
static void fade_sky_step(void)
{
    room_fade_sky(palette,sky_target,desert,0,sky_fade);
    --sky_fade;
}

/* 10D45 flash_sky_three_times. 10D45..10D4B build the sky and the flash
   (bank 28h). Each flash restarts the 32-step fade (46D7=20h); the
   first two repeat once it falls below 10h, the third runs to 0. 1E353
   waits three ticks after each step, with 227D set so that a skip ends
   a wait early. */
static int flash_sky_three_times(void)
{
    desert=room_desert_sky();
    if (!room_sky(sky_target,(int)game_sky(),desert) || !room_sky(flash_colors,40,desert))
        return -1;                                          /* 10D45..10D4B */
    ++ui.opening;                                     /* 10D4E inc 227D */
    for (unsigned n=0;n<3;++n) {                            /* 10D52 */
        room_fade_sky(palette,flash_colors,desert,0,1);     /* 10D56..10D5E */
        sky_fade=32;                                        /* 10D61 */
        do call_with_minimum_delay(fade_sky_step,3);        /* 10D66 */
        while (sky_fade>=16);
    }
    do call_with_minimum_delay(fade_sky_step,3);            /* 10D79 */
    while (sky_fade);
    --ui.opening;                                     /* 10D89 */
    return 1;
}

/* 10E66 play_defeat_movie: film 0Ch with 1181E, which leaves the panel
   at frame 0. 10E66 select_scene_music and 10E6D stop_dialogue_voice
   are the window's. */
static int play_defeat_movie(void)
{
    int status=play_hnm_with_panel_callback(DEFEAT,rewind_panel_animation);
    if (status>=0) world.panel_frame=0;
    return status;
}

/* 10D8E. Loss codes index both the command bank (BAh+cause) and the
   narrator table 225Dh. 10DB3 flashes the sky, 10DC2 plays the film and
   10DC5 presents the loss up to the defeat menu, all before it returns. */
int event_defeat(void)
{
    if (session.interruption) return 0;                     /* 10D8E 47A9 */
    if (session.defeat&0x80) return 0;                      /* 10D95 js */
    session.combat_flags=0;                                 /* 10D9E 473B */
    session.map_changes=0;                                  /* 10DA3 46EC */
    /* 10DA8 FB negative. Port: startup also has FB=FF before a map exists. */
    if ((world.current_view&128) && (session.display_flags&128 || globe_open())) {
        hide_cursor();                                      /* 10DAA */
        return return_to_game_view(0);                      /* 10DAD jmp 1186B */
    }
    cause=session.defeat;
    if (cause<2 || cause>7) return 0;  /* Port guard: 225Dh+cause has six loss entries. */
    unwind_menus_without_transition();                      /* 10DB0 */
    play_reset();                       /* Port: close the native modules. */
    if (flash_sky_three_times()<0) return -1;               /* 10DB3 */
    hide_cursor();                                          /* 10DB6 */
    portrait_close();                                       /* 10DB9 */
    world.ticks=0x16c5;                                     /* 10DBC */
    if (play_defeat_movie()<0) return -1;                   /* 10DC2 */
    return present_defeat();                                /* 10DC5 */
}

/* 10E47. Film 0Dh with 1181E (10E54 call 10E6C) before the loaded
   position resumes. */
static int restore_game(void)
{
    if (play_hnm_with_panel_callback(RESTORE,rewind_panel_animation)<0) return -1;
    world.panel_frame=0;
    if (restore_slot<SLOT_COUNT && !slot_load(restore_slot)) {
        memcpy(page,obituary_page,sizeof obituary_page);
        memcpy(palette,obituary_palette,sizeof obituary_palette);
        present_defeat_menu();
        return -1;
    }
    session.defeat=0;                                       /* 10E57 */
    session.speaker=0;                                      /* 10E5C */
    time_reset();
    return play_room();
}

int event_restore(void)
{
    restore_slot=SLOT_COUNT;
    return restore_game();
}

int event_restore_slot(unsigned slot)
{
    if (slot>=SLOT_COUNT || !slot_status(slot,NULL)) return 0;
    /* A two-byte time header can be valid even in a truncated save. */
    memcpy(obituary_page,page,sizeof obituary_page);
    memcpy(obituary_palette,palette,sizeof obituary_palette);
    restore_slot=slot;
    return restore_game();
}

/* 14937. Each 1CC85 status poll that finds the low byte of DBE8 at 0Bh
   calls AC30. Port: WinMM needs just one break request, so only the
   poll entering the frame sends it. */
static int check_worm_movie_status(int previous)
{
    if (movie.frame!=previous && (uint8_t)movie.frame==WORM_RELEASE_FRAME) play_worm_sound(1);
    return movie_finished(&movie);                          /* 1493F jmp 1CC85 */
}

/* 1491C. Unlike the panel callback loop, this draws to the front and
   1C9E8 tests input after every 1CA60, including the one delivering the
   last frame. Any key or press is cleared, but only Escape (ZF from
   1DD69) leaves the ride. */
static int play_worm_movie(void)
{
    copy_full_page_to_front(film_back);                    /* 1491C..14921 */
    play_worm_sound(0);                                    /* 14924 */
    poll_pending_music();                                  /* 14927 */
    for (;;) {
        int previous=movie.frame;
        if (movie_update(&movie,page,palette)<0) return -1; /* 1492A 1C9E8 */
        if (check_skip_input()) {                          /* 1C9EB */
            int escape=runtime.escape_key;  /* ZF: 1DD69 leaves on Escape */
            clear_pending_key();                           /* 1C9F1 */
            if (escape) return 1;                          /* 1492D 14934 */
        }
        if (check_worm_movie_status(previous)) return 1;   /* 1492F */
        wait_irq();
    }
}

/* 14913. Start the film (ax=0Eh, 1CA1B) before applying the outdoor sky
   at 388D. */
int event_worm(void)
{
    memcpy(film_back,page,sizeof film_back);
    if (!movie_start(&movie,RIDE,film_back,palette)) return -1; /* 14916 */
    enable_outdoor_sky();                                   /* 14919 jmp 388D */
    sequence=RIDE;
    int status=play_worm_movie();
    sequence=NONE;
    movie_close(&movie);
    return status==1 ? play_launch() : -1;
}

int event_repeat(void)
{
    return defeat_open() && cause>=2 && cause<=7 &&
           portrait_obituary_voice(defeat_portraits[cause-2]);
}

int event_clip_running(void)
{
    return sequence!=NONE;
}

void event_stop(void)
{
    sequence=NONE;
}

/* 10E2D present_defeat_menu: 47A7=1, show_command_menu(20A2,0F66) and
   10E3B show_cursor. The load and exit menus pop back to it over the
   obituary. */
void present_defeat_menu(void)
{
    session.reaction=1;                                     /* 10E2D */
    show_command_menu(MENU_DEFEAT,CLOSE_NONE);              /* 10E32..10E38 */
}

/* 10DE2 188AF present_phrase for the obituary: 47C4 is FFFFh, so
   18CCD takes rect 224C. */
static int present_obituary_phrase(uint16_t phrase)
{
    return present_phrase(phrase) ? 1 : -1;
}

/* 10DC5 present_defeat, after 10DC2's film, up to 10E3B's show_cursor. */
static int present_defeat(void)
{
    suspend_flight_view();                                  /* 10DC5 11CA=1 */
    prepare_dialogue_display();                             /* 10DCA 19F40 */
    session.speaker=0xffff;                                 /* 10DCD */
    session.defeat=128;                                     /* 10DD3 xchg 46D9 */
    clear_previous_phrase();                                /* 10DDF 19901 */
    if (present_obituary_phrase((uint16_t)(0xba+cause))<0) return -1; /* 10DE2 */
    clear_previous_phrase();                                /* 10DE5 19901 */
    if (!portrait_obituary_frame(page)) return -1;          /* 10DE8 17B1B at 2254 */
    clear_timed_callbacks();             /* 10DEE 1DA53, which also clears sky_delay */
    unsigned face=defeat_portraits[cause-2];                /* 10DF1 xlat 225Dh */
    if (!(face&0x80)) {
        if (!portrait_obituary(face,page,palette)) return -1; /* 10DFA..10E1B */
        portrait_obituary_voice(face);                      /* 10E1F 19EFD */
    }
    /* 10E22 1C4CD: the port draws the obituary in the front page. */
    session.flight_updates=0;                               /* 10E25 4727 */
    clear_direction_panel_inset(page);                      /* 10E2A 1D741 */
    present_defeat_menu();                                  /* 10E2D */
    return 1;
}

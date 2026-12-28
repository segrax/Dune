#include "archive.h"
#include "events.h"
#include "game.h"
#include "hud.h"
#include "play.h"
#include "sprite.h"
#include "state.h"
#include "transition.h"
#include "travel.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t pixels[320*200];
    unsigned colors[256];
} Image;

static Image previous, next;
/* The loop running: 13723's wait under the sun, then 10E77's film and
   13760's dissolves (the window's cues: the credits music, no hover). */
static enum { NONE, SUN, RESCUE } phase;

static void show(const Image *image)
{
    memcpy(page,image->pixels,sizeof image->pixels);
    memcpy(palette,image->colors,sizeof image->colors);
}

static void capture(Image *image)
{
    memcpy(image->pixels,page,sizeof image->pixels);
    memcpy(image->colors,palette,sizeof image->colors);
}

/* 1C108 draw_with_transition from PREVIOUS (the screen) to NEXT (the
   back buffer BP drew), one step per tick of the effect's own waits. */
static void draw_with_transition(unsigned type,unsigned length)
{
    uint16_t origin=(uint16_t)runtime.ticks;
    for (;;) {
        unsigned age=5u*(uint16_t)((uint16_t)runtime.ticks-origin);
        show(&next);
        if (age>=length) return;
        transition_draw(type,age,0,previous.pixels,previous.colors,page,palette);
        wait_irq();
    }
}

/* 137AD draw_desert_sun: SUN.HSQ (resource 22h) sprite zero at the
   origin, keeping the lower panel. */
static int draw_desert_sun(void)
{
    size_t size;
    uint8_t *sun=archive_load(resource_name(34),&size);
    if (!sun) return 0;
    int ok=sprite_draw(sun,size,0,page,palette,0,0);
    free(sun);
    return ok;
}

/* 10E77 play_desert_rescue_movie: 1AD50 the credits music (the
   window's cue on phase RESCUE), 10E80 start_hnm 0Bh and its first
   frame, then five frame changes (10E8D poll_hnm_frame_change), each
   drawn by 10E97 draw_with_transition(3Ch) with 11797 the panel; each
   scatter outlasts the film's period. 10E9D close_hnm, then 10EA3 jmp
   1181E rewind_panel_animation. */
static int play_desert_rescue_movie(void)
{
    phase=RESCUE;
    unsigned period=movie_ticks(11);
    if (!period || !movie_open(&movie,movie_name(11),palette) ||
        movie_next(&movie,page,palette)!=1) return -1;     /* 10E80 */
    if (!hud_panel_animation(page,world.panel_frame)) return -1; /* 10E83 */
    uint16_t origin=(uint16_t)runtime.ticks;
    unsigned due=period;
    capture(&next);
    for (unsigned n=0;n<5;++n) {                            /* 10E89 */
        while ((uint16_t)((uint16_t)runtime.ticks-origin)<due) wait_irq(); /* 10E8D */
        previous=next;
        if (movie_next(&movie,next.pixels,next.colors)!=1 ||
            !hud_panel_animation(next.pixels,world.panel_frame)) return -1; /* 11797 */
        draw_with_transition(0x3c,SCATTER_MS);              /* 10E97 */
        due+=period;
    }
    movie_close(&movie);                                    /* 10E9D */
    hud_save_panel_background(page);                        /* 10EA0 */
    return rewind_panel_animation();                        /* 10EA3 */
}

/* 13723's sun, from 1372E: 13737 draw_desert_sun, then 1374D
   wait_ticks(TICKS). Below 37h steps 13755 enters the location again
   (12DB1); otherwise 13757 the rescue film, 1375A advance_game_time(5),
   13765 a dissolve (34h) to black, 1376B..13796 the move to the
   recovery room (travel_rescue), 137A0 a dissolve into it and 137A7 its
   reactions (135AD). travel_rescue advances the time before it moves
   the party, so the moves come before the dissolve to black. */
int event_sun(unsigned ticks)
{
    if (!draw_desert_sun()) return -1;                      /* 13737 */
    phase=SUN;
    wait_ticks(ticks);                                      /* 1374D */
    phase=NONE;
    if (!travel_rescue_due()) return enter_location();      /* 13755, 137AA 12DB1 */
    if (play_desert_rescue_movie()<0) return -1;            /* 13757 */
    DialogueLine reaction;
    if (travel_rescue(&reaction)<0) return -1;              /* 1375A, 1376B */
    capture(&previous);
    next=previous;
    memset(next.pixels,0,sizeof next.pixels);               /* C0AD */
    draw_with_transition(0x34,DISSOLVE_MS);                 /* 13765 */
    previous=next;
    if (!play_room()) return -1;                            /* 4057 */
    phase=RESCUE; /* play_room's play_reset left it */
    capture(&next);
    draw_with_transition(0x34,DISSOLVE_MS);                 /* 137A0 */
    phase=NONE;
    return reaction.phrase ? play_react(&reaction) : 1;     /* 137A7 */
}

int rescue_sun_running(void)
{
    return phase==SUN;
}

int rescue_running(void)
{
    return phase==RESCUE;
}

void rescue_stop(void)
{
    phase=NONE;
}

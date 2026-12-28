#ifndef DUNE_TRANSITION_H
#define DUNE_TRANSITION_H

#include <stdint.h>

/* 2572 waits three ticks after each pass on the timer-driven path. */
enum {
    PASS_MS = 15,
    DISSOLVE_MS = 32 * PASS_MS,
    /* 2EEA: 65 erasures and 65 writes, including the repeated 320. */
    SPIRAL_MS = 2 * 65 * PASS_MS,
    /* 2D9B waits six ticks even for the two endpoint frames. */
    ROLL_STEP_MS = 6 * 5,
    ROLL_MS = (152 + 1) * ROLL_STEP_MS,
    /* 3130 transition 4: seventeen steps, six ticks each (253D). */
    SQUEEZE_STEP_MS = 6 * 5,
    SQUEEZE_MS = 17 * SQUEEZE_STEP_MS,
    /* 2A10 and 2A15 wait one tick per complete batch of pixels. */
    SCATTER_MS = (32767 / 80) * 5,
    FAST_SCATTER_MS = (32767 / 150) * 5,
    MOSAIC_MS = 6 * 36 * 5,
    TITLE_FADE_MS = 64 * 8 * PASS_MS,
    BLACKOUT_MS = 32 * 4 * PASS_MS,
    SCENE_FADE_MS = 2 * 22 * 3 * PASS_MS
};

/* 1C108, interactive globe and map switches. */
int draw_map_transition(unsigned type,int (*compose)(void),uint8_t *screen,
                         unsigned *colors,void (*tick)(void));

/* Supply the unmodified new page and palette on each call. */
void transition_draw(unsigned type, unsigned elapsed, unsigned top,
                     const uint8_t *old_page, const unsigned *old_colors,
                     uint8_t *page, unsigned *colors);

/* 12CC7. One six-tick pass, reading an undistorted back page. The
   starting row and the previous one are the driver's, kept from its
   load across reports. */
void draw_report_signal(uint8_t *screen,const uint8_t *back);

/* 1C0D5 run_backdrop_effect through DNVGA 3200 for effects 10h and
   12h on RECT (left, top, right, bottom). SCREEN holds the outgoing
   picture; apply at most STEPS steps from SOURCE (the back buffer).
   Returns the steps applied; with STEPS=-1 that is the effect length.
   DOS runs these steps without waiting: the effect ends in one call. */
unsigned backdrop_effect(unsigned type,const unsigned rect[4],unsigned steps,
                         const uint8_t *source,uint8_t *screen);

#endif

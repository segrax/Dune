#ifndef DUNE_HNM_H
#define DUNE_HNM_H
#include <stddef.h>

typedef struct {
    unsigned char *data;
    size_t size, offset;
    int frame;      /* DBE8; 1CA01 clears it at the end of the stream */
    int shown;      /* Port: the last DBE8 shown, kept for the scene clocks */
    unsigned descriptor;
    struct MovieInput *input;
} Movie;

int movie_open(Movie *m, const char *name, unsigned int *palette);
int movie_open_id(Movie *m, unsigned id, unsigned int *palette);
/* 1CE4B: DC02 follows the stream after DBEE queued blocks. */
void movie_schedule_transition(Movie *m,unsigned frame,unsigned next);
unsigned movie_queued(const Movie *m);   /* DBEA */
/* 1CE6C and 1CE53. */
void init_hnm_descriptors(void);
void movie_preload_resident(void);
void movie_release_resident(void);
int movie_finished(const Movie *m);
int movie_prepare(Movie *m);
/* 1CA60 while the clock is not due: decode, then one 1CB1A. */
int movie_poll(Movie *m);
void movie_close(Movie *m);
/* 1 frame, 0 end of sequence, -1 malformed block */
int movie_next(Movie *m, unsigned char *screen, unsigned int *palette);
/* 1CA1B, 1CA60 with the 1CAD4 tick clock, and 1C9F4. */
int movie_start(Movie *m,unsigned id,unsigned char *screen,unsigned *palette);
int movie_update(Movie *m,unsigned char *screen,unsigned *palette);
int movie_frame_changed(Movie *m,unsigned char *screen,unsigned *palette);
unsigned char *movie_voice(const Movie *m, size_t *length);
/* The sound blocks of flag 80h films (1AA0F, 1A9F4): IRQ 0 of the
   sound driver, its stop (3995h, from 1AC14) and the busy bytes. */
void movie_sound_tick(void);
void movie_sound_stop(void);
int movie_sound_busy(unsigned slot);
#endif

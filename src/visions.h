#ifndef DUNE_VISIONS_H
#define DUNE_VISIONS_H

#include <stdint.h>

/* Record a previously unspoken phrase with an assigned Book topic. */
void visions_record(unsigned actor, unsigned offset);

int visions_append_movies(void);
int visions_begin(void);
void draw_book_transition(void);
/* 1B24E draw_book_page: the page at 11BF (world.history_cursor). */
int visions_redraw(void);
int visions_clip(void);
int visions_film(void);
int visions_play(void);
int visions_tick(unsigned elapsed_ms);
/* 1B1EE play_book_clip: the film in its own loop, then the page. */
int play_book_clip(void);
void visions_close(void);
/* The book's handlers (1AF76, 1AFB5, 1AFC7): the page turn is started
   on the page; 1, <0 on failure, 0 when nothing turns. */
int select_book_topic(int topic);
int next_book_page(void);
int previous_book_page(void);

#endif

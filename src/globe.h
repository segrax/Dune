#ifndef DUNE_GLOBE_H
#define DUNE_GLOBE_H
#include <stdint.h>

int globe_draw(uint8_t *screen, unsigned *palette, int longitude, int latitude);
int publish_globe(uint8_t *screen,unsigned *pal);
int globe_turn(uint8_t *screen,unsigned *pal,int direction);
/* 1BA9E rotate_globe_to_player, all of its steps; each is presented. */
int rotate_globe_to_player(uint8_t *screen,unsigned *pal);
int globe_tick(uint8_t *screen,unsigned *pal,unsigned ticks);
const uint8_t *globe_panel_frame(void);
int globe_toggle(uint8_t *screen,unsigned *pal,int results);
int globe_intro(uint8_t *screen, int longitude, int latitude);
int globe_statistics(uint8_t *screen, unsigned *palette);
int globe_refresh_results(uint8_t *screen);
int globe_bars(uint8_t *screen, unsigned *palette, unsigned ticks);
int globe_results(uint8_t *screen, unsigned *palette, int longitude, int latitude);
int globe_point(int x, int y, int *longitude, int *latitude);
void globe_close(void);
/* 1B999 present_clip_rectangle: the window shows the page at once.
   Without it the caller presents the last step only. */
void globe_set_present(void (*present)(void));

#endif

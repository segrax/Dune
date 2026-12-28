#ifndef DUNE_MENU_MOTION_H
#define DUNE_MENU_MOTION_H

#include <stdint.h>

enum { MENU_SIDE_MS=10*5, MENU_PASS_MS=6*5,
       MENU_MOTION_MS=2*MENU_SIDE_MS+17*MENU_PASS_MS };

/* Capture before changing menus. Begin after drawing the new page.
   The frame covers only y=152..199 so speech can keep moving above it. */
void menu_motion_capture(const uint8_t *page);
int menu_motion_begin(const uint8_t *page,int movie_open);
int menu_motion_advance(unsigned delta_ms);
const uint8_t *menu_motion_frame(void);
void menu_motion_cancel(void);

#endif

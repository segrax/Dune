#ifndef DUNE_FLIGHT_H
#define DUNE_FLIGHT_H

#include <stdint.h>
#include "world.h"
#include "map_wide.h"  /* Port: enhancement */

/* DOS clock is 200 Hz. Flight HNMs use 16 ticks per frame, while
   movement on the planet is timed separately by 14F2E. */
enum { FLIGHT_FRAME_MS=16*5, FLIGHT_STEP_MS=0x300*5, LAUNCH_FRAME_MS=20*5 };
unsigned flight_frame_ms(void);
int flight_clock_due(uint16_t now, uint16_t *last, unsigned ticks);
void flight_next_clip(unsigned terrain);
int flight_worm_frame(uint8_t *screen,unsigned *palette,unsigned frame);
int flight_approach(uint8_t *screen,unsigned *palette,unsigned elapsed_ms);
int flight_landing_animation(void);
/* Call after travel_begin or travel_step while the flight is active. */
MenuEntry *append_flight_commands(MenuEntry *di);
void install_flight_commands(void);
void rebuild_flight_commands(void);
const unsigned *flight_commands(void);
int flight_skip_enabled(void);
int flight_view(uint8_t *screen, unsigned *palette, unsigned elapsed_ms);
int flight_draw(uint8_t *screen, unsigned *palette, unsigned elapsed_ms);
void clear_flight_panel_lock(void);
void suspend_flight_view(void);
int turn_flight_item(int8_t ah,uint8_t buttons);
int flight_toggle(uint8_t *screen, unsigned *palette);
enum { FLIGHT_SELECT = -2 };
int flight_pan(uint8_t *screen, unsigned *palette, int direction);
void flight_restart_film(unsigned elapsed_ms);
void flight_resume(void);
int flight_redraw_map(uint8_t *screen,unsigned *palette);
int flight_map_visible(int longitude,int latitude);
int flight_panel(uint8_t *screen, unsigned *palette, int heading);
int flight_pick(int x, int y);
int flight_heading(int x, int y);
int flight_course(int x,int y);
int flight_blink(uint8_t *screen,unsigned elapsed);
/* Port: enhancement, map_zoom_win.c. The picker's map as draw_panel last
   drew it: its centre (within +-42), and its marks were the panel the
   whole planet, the sites then the aircraft unless 144AB has swapped it
   out; page pixels about 161,89, each sprite's top left corner. Read
   only. flight_wide_recentre is flight_pan's redraw at a given centre. */
void flight_wide_centre(uint16_t *lon,int *lat);
void flight_wide_marks(MapWideVisit *visit,void *context);
int flight_wide_recentre(uint8_t *screen,unsigned *palette,uint16_t lon,int lat);
int prepare_worm(void);
int flight_cabin(uint8_t *screen, unsigned *palette);
int flight_warning(uint8_t *screen, unsigned *palette);
void flight_close(void);
void flight_preload(void);
/* 149EA. */
void clear_flight_trail(void);
int draw_last_flight_marker(void);
void record_flight_position(void);
void close_flight_film(void);

#endif

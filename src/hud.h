#ifndef DUNE_HUD_H
#define DUNE_HUD_H
#include <stdint.h>
#include "world.h"
enum { COMMAND_SELECTED=0x8000, COMMAND_DISABLED=0x4000, COMMAND_ID=0x3fff };

typedef struct { uint8_t pixels[23][20]; } PanelBackdrop;
void hud_restore_book_arrow(uint8_t *screen,unsigned *pal);
int hud_prepare_initial_panel(uint8_t *screen,unsigned *pal);
/* 1D1F2 draw_panel_items, the first COUNT items from 1AE6. */
int hud_draw_panel_items(uint8_t *screen,unsigned *pal,unsigned count);
/* 1D1F2 draw_panel_items, COUNT items from ITEM over a loaded sheet. */
int hud_draw_item_list(const uint8_t *tiles,size_t size,uint8_t *screen,
                       const PanelControl *item,unsigned count);
/* 1D7AD draw_book_panel_controls, then 1D72B set_direction_panel of 1E1A. */
int hud_book_controls(uint8_t *screen,unsigned *pal);
int hud_refresh_clock(uint8_t *screen,unsigned *pal);
void hud_save_panel_background(const uint8_t *screen);
void clear_direction_panel_inset(uint8_t *screen);
void hud_panel_capture(PanelBackdrop *saved,const uint8_t *screen);
int hud_panel_refresh(uint8_t *screen,const PanelBackdrop *saved,unsigned frame,int compact);
int hud_panel_pose(uint8_t *screen,unsigned frame,int compact);
int hud_panel_step(uint8_t *screen,unsigned frame);
int hud_panel_animation(uint8_t *screen,unsigned frame);
/* Capture the visible room or map before rendering the destination.
   These frames are presentation-only, including the panel depth. */
void hud_view_capture(const uint8_t *screen,const unsigned *colors,unsigned depth);
int hud_view_begin(const uint8_t *screen,const unsigned *colors);
int hud_view_advance(unsigned delta_ms);
/* 1C0D5 run_backdrop_effect TYPE on BOUNDS after hud_view_capture. */
int hud_view_effect(unsigned type,const PanelBounds *bounds,const uint8_t *screen,const unsigned *colors);
/* 1181E from pose REWIND, then 1C108 transition TYPE (4 or 2Ah), after hud_view_capture. */
int hud_view_transition(unsigned type,unsigned rewind,const uint8_t *screen,const unsigned *colors);
/* 10EF1 set_direction_panel(1D1E), the blank direction panel. */
int hud_blank_panel(uint8_t *screen,unsigned *palette);
const uint8_t *hud_view_frame(const unsigned **colors);
int hud_view_captured(void);
void hud_view_cancel(void);
int hud_plan(unsigned char *screen,unsigned int *palette);
/* Draw the pause notice over the command panel. */
void draw_pause_notice(uint8_t *screen);
void vga_fill_rect(uint8_t *screen,int left,int top,int right,int bottom,uint8_t colour);
int hud_destination(uint8_t *screen,unsigned *palette);
unsigned hud_cursor_shape(int x,int y);
void hud_cursor(unsigned *pixels,int x,int y,unsigned shape);
void hud_command_label(uint8_t *screen,int row,unsigned command,const char *label);
void hud_commands(unsigned char *screen,const unsigned commands[5]);
/* 1D50F at X,Y, 1D410/1D886 at DC36/DC38 and 1D64E at 0,0. Each redraws
   a changed hover row DCE7 on the page and returns 1. */
int update_command_hover_at(int x,int y);
int update_command_hover(void);
int clear_command_hover(void);
int hud_globe(uint8_t *screen,unsigned *palette);
/* The room HUD with the map's globe button and navigation panel. */
int hud_map(uint8_t *screen,unsigned *palette);
int globe_control_at(int x,int y);
int hud_draw(unsigned char *screen, unsigned int *palette, unsigned int allowed, int location);
/* Absolute 200 Hz timer. Hidden panels count down without redrawing. */
int hud_blink_companions(uint8_t *screen,uint16_t tick,int obscured);
/* 1D763 from 19655/19673: redraw both companion slots on SCREEN. */
int hud_companion_icons(uint8_t *screen);

/* The 200 Hz clock controls auto-repeat independently of pressed art. */
enum { HUD_REPEAT=1, HUD_PRESSED=2 };
int hud_press_control(uint8_t *screen,int x,int y,uint16_t tick);
int hud_repeat_control(int x,int y,uint16_t tick);
int hud_release_control(uint8_t *screen);
uint16_t hud_control_handler(int x,int y);
uint16_t hit_test_panel(int x,int y);
PanelControl *hud_panel_item(uint16_t offset);

/* Hit testing and highlighting use 320x200 game coordinates. */
int arrow_at(int x,int y);
int book_control_at(int x,int y);
PanelBackdrop hud_panel_background(void);
int plan_at(int x,int y);
int flight_control_at(int x,int y);
int destination_control_at(int x,int y);
int command_row(int x,int y);
unsigned room_command(int x,int y);
unsigned conversation_hover(int x,int y);
void highlight_command(unsigned *pixels,int x,int y,unsigned command);
#endif

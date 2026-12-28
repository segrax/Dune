#ifndef DUNE_PANEL_H
#define DUNE_PANEL_H
#include <stdint.h>
#include "world.h"

/* Panel rectangles in the data segment: left, top, right and bottom
   words, then the outline byte and the fill byte. */
typedef struct {
    int16_t left, top, right, bottom;
    uint8_t outline, fill;
} PanelRect;

uint8_t *select_scratch_buffer(void);

/* 1C43E..1C46F. DBDE scene backgrounds and the DC32 scratch page. */
void reset_sprite_clip(PanelBounds *clip);
void reset_secondary_clip_rect(PanelBounds *clip);
int restore_view_from_backdrop(uint8_t *back,const uint8_t *scene);
int restore_clip_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *clip);
int restore_rectangle_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *r);
int copy_scratch_rectangle_to_back(uint8_t *back,const uint8_t *scratch,const PanelBounds *r);
int present_clip_rectangle(uint8_t *front,uint8_t *back,const PanelBounds *clip);
/* 1C4DD presents 1470. 1C4F0 takes the rectangle at DS:SI. */
int present_view_rect(uint8_t *front,uint8_t *back);
int present_screen_rectangle(uint8_t *front,uint8_t *back,const PanelBounds *bounds);
int copy_front_rectangle(uint8_t *back,const uint8_t *front,const PanelBounds *r);
int save_view_to_backdrop(uint8_t *scene,const uint8_t *back);
void draw_masked_line(uint8_t *screen,const PanelBounds *clip,int x,int y,int xe,int ye,
                      uint8_t colour,uint16_t mask);
void draw_panel_line(uint8_t *screen,int x0,int y0,int x1,int y1,uint8_t colour);
void outline_panel_rectangle(uint8_t *screen,const PanelRect *r);
void fill_bordered_panel(uint8_t *screen,const PanelRect *r);
#endif

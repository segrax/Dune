#ifndef DUNE_POINTER_H
#define DUNE_POINTER_H

#include <stdint.h>

/* Signed unit directions. A zero pair releases a free-motion key. */
typedef struct {
    int16_t horizontal,vertical;
    uint8_t carry_x,carry_y,tick;
} PointerMotion;
void pointer_move(PointerMotion *motion,int dx,int dy,unsigned tick,int *x,int *y);

/* 1DFFD..1E11C. A direction key searches the panel controls first, then
   the options (OPTIONS: the active menu is 201A) and the targets of
   VIEW, the 46EB of the session: 80h the map, 1 the picker, where
   BEARINGS stands for 4749. */
int pointer_target(int x,int y,int dx,int dy,int options,int view,int bearings,
                   int *tx,int *ty);

/* Map and cockpit renderers supply their own projected coordinates. */
typedef struct PointerSearch PointerSearch;
void pointer_point(PointerSearch *search,int x,int y);
void pointer_rectangle(PointerSearch *search,int left,int top,int right,int bottom);
void map_pointer_targets(PointerSearch *search,int include_troops);
int flight_pointer_targets(PointerSearch *search);
#endif

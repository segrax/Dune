#ifndef DUNE_LOCATION_H
#define DUNE_LOCATION_H

#include <stdint.h>

int location_desert(uint8_t *screen, unsigned *palette);
/* 138B4. The outdoor lighting and the four room sky strips. */
int location_sky(uint8_t *screen, unsigned *palette, int desert);
int location_rooms(int id);
/* One-based DOS site and room IDs. Zero also selects the exterior.
   Pass -2 for the current cast, -1 for an empty scene or a single ID. */
int location_draw(uint8_t *screen, unsigned *palette, int id, int room, int actor);
/* After travel_begin or travel_explore, before the first travel_step. */
int location_launch(uint8_t *screen, unsigned *palette, unsigned frame);

#endif

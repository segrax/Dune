#ifndef DUNE_HARVESTER_H
#define DUNE_HARVESTER_H

#include <stdint.h>

/* Draw the parked harvester and, when crewed, arm its 16-tick callback. */
int harvester_start(uint8_t *screen,unsigned *palette,unsigned distance,int active);
int harvester_tick(uint8_t *screen,unsigned elapsed_ms);
void harvester_close(void);

#endif

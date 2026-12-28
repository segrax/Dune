#ifndef DUNE_GLOBE_ZOOM_H
#define DUNE_GLOBE_ZOOM_H

#include <stdint.h>

/* 1BC99 animate_globe_zoom from the click DX,BX: eight boxes, each
   pixelated for ten ticks. BACKDROP is a separate 320 by 152 copy of the
   screen (the driver's source page); WAIT is one IRQ 0 tick after each
   VGA pass. Returns 1, or -1 for invalid inputs (port guard). */
int animate_globe_zoom(uint8_t *page,const uint8_t *backdrop,int x,int y,void (*wait)(void));

#endif

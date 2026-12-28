#ifndef DUNE_ZOOM_H
#define DUNE_ZOOM_H

#include <stdint.h>

enum { ZOOM_LONG, ZOOM_SHORT, ZOOM_CHANI };

unsigned zoom_duration(int sequence);
/* Read the 320x200 back page into a separate 320x152 view. Returns
   zero without writing if ineligible or the sequence has ended. */
int zoom_draw(uint8_t *screen,const uint8_t *source,unsigned appearance,
              int sequence,unsigned elapsed_ms);

#endif

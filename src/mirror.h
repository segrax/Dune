#ifndef DUNE_MIRROR_H
#define DUNE_MIRROR_H

#include <stdint.h>

/* elapsed_ms is measured from the first draw. Call mirror_close on exit. */
int mirror_draw(uint8_t *screen, unsigned *palette, unsigned elapsed_ms);
void mirror_close(void);
int portrait_pair_begin(uint8_t *screen,unsigned *palette);
int portrait_pair_step(uint8_t *screen,unsigned *palette,unsigned elapsed_ms);

#endif

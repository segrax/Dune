#ifndef DUNE_STARS_H
#define DUNE_STARS_H
#include <stdint.h>

enum { SHIP_COMPLETE, SHIP_PAN, SHIP_NARRATION, SHIP_LAUNCH, SHIP_COAST };
int stars_draw(uint8_t *page, unsigned *palette, int position, int craft);
int stars_palette(unsigned *palette);
int shipment_frame(unsigned ticks, uint8_t *page, unsigned *palette);

/* 125DD. One tick is 5 ms. Supply the visible communications room with
   its HUD. The return frame defaults to the same room if not replaced. */
enum { SHIP_VOICE = 0x27, SHIP_RELEASE = 0x100 };
int shipment_begin(const uint8_t *room, const unsigned *colors);
void shipment_return_room(const uint8_t *room, const unsigned *colors);
/* Returns 1 while active, 0 after disconnect, -1 on error. The cue
   callback receives an effect ID, SHIP_VOICE or SHIP_RELEASE. */
int shipment_advance(unsigned ticks, int input, int speaking, uint8_t *out,
                     unsigned *palette, void (*cue)(unsigned));
#endif

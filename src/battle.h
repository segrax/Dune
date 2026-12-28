#ifndef DUNE_BATTLE_H
#define DUNE_BATTLE_H
#include <stdint.h>

/* Draw before the HUD. Only the sky and projectiles change on later ticks. */
int battle_draw(uint8_t *screen, unsigned *palette);
int battle_backdrop(uint8_t *screen);
int battle_intro(uint8_t *screen, unsigned *palette);
int battle_begin(void);
int battle_tick(unsigned delta_ms, uint8_t *screen, unsigned *palette);
void battle_close(void);
#endif

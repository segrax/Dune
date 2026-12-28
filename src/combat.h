#ifndef DUNE_COMBAT_H
#define DUNE_COMBAT_H

#include <stdint.h>
#include "dialogue.h"

/* All site and troop arguments are original data segment offsets. */
uint16_t combat_target(uint16_t *source);
void combat_check_attack(void);
void combat_capture(uint16_t site);
void combat_withdraw(unsigned site);
void combat_arrive(uint16_t troop, uint16_t site, unsigned order);
void combat_scout(uint16_t troop);
void combat_round(uint16_t troop);
void combat_battle(void);
void combat_begin_battle(void);
unsigned combat_flash(void);
unsigned combat_flash_draw(unsigned i);
int combat_end_battle(int display);
void combat_refresh(void);
/* 160F8. Returns -1 for a site without an active battle. */
int combat_balance(unsigned site);
void combat_liberate(unsigned site);
int overpower_prisoner(DialogueLine *line);
int combat_overpower(unsigned speaker, DialogueLine *line);
int combat_interrogate(void);

#endif

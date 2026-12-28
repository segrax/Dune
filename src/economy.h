#ifndef DUNE_ECONOMY_H
#define DUNE_ECONOMY_H

#include "world.h"

void deduct_spice(unsigned amount);

/* Returns the number of mining troops operating a harvester. */
unsigned economy_equipment(const Site *site,uint8_t available[7]);

/* DS offsets, not one-based site IDs. */
void economy_location(uint16_t offset);
void economy_strength(uint16_t site);
unsigned troop_strength(unsigned t);
unsigned economy_morale(uint16_t troop_offset);
uint16_t economy_production(Troop *unit,const Site *place,uint16_t elapsed);
void economy_train(Troop *unit,Site *place);
void economy_mine(Troop *unit,Site *place);
/* Checks the current order and updates its blocked bit. */
int economy_work(uint16_t troop_offset);
/* 16B8A, the prospect test used directly by combat. */
int economy_prospect(uint16_t troop_offset);
void economy_update(void);
void economy_daily_work(unsigned t, unsigned site);
void economy_improve_skill(unsigned t, unsigned field, unsigned amount);

#endif

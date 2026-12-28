#ifndef DUNE_STORY_H
#define DUNE_STORY_H

#include "world.h"

void story_reveal(unsigned number);
void story_raise_charisma(unsigned increment);
void story_step(unsigned stage);
void story_day(void);
void story_tick(void);
void story_economy(void);
void story_dismiss(unsigned actor);
void story_contact(unsigned actor);
void ask_about_chani(const Troop *t);
void story_hide_chani(void);
void story_assault(void);
void story_water(int accept);

#endif

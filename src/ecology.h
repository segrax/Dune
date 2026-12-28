#ifndef DUNE_ECOLOGY_H
#define DUNE_ECOLOGY_H

#include "dialogue.h"
#include <stdint.h>

void ecology_reset(void);
uint16_t ecology_seed(void);
void ecology_day(void);
void ecology_work(unsigned t, unsigned site);
int equipment_search(unsigned id, DialogueLine *line);
int equipment_arrive(unsigned t, unsigned site);

#endif

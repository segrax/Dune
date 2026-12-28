#ifndef DUNE_DANGER_H
#define DUNE_DANGER_H

#include "dialogue.h"

void danger_reset(void);
int danger_skip_locked(void);
/* 0 continues, 2 pauses for a warning, 3 ends the flight in defeat. */
int danger_step(DialogueLine *reaction);
void flight_remark_handler(int (*draw)(unsigned));
int flight_message(unsigned event, DialogueLine *reaction);

#endif

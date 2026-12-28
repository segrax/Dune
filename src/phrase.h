#ifndef DUNE_PHRASE_H
#define DUNE_PHRASE_H
#include <stdint.h>
#include "dialogue.h"

/* A6B0, the page 18944 substitutes, and 477F, the suffix of its voice. */
extern char phrase_page[1024];
extern unsigned phrase_suffix;

/* Port: the descriptor 19FF7 holds in SI for a phrase with bit 800h. */
void phrase_select_line(const DialogueLine *line);
/* Port: DBDA, the buffer 18B11 draws into. NULL selects the page.
   Returns the previous one. */
uint8_t *phrase_select_buffer(uint8_t *buffer);

/* Return 0 if a page could not be drawn, 2 for the 180DF prompt, else 1. */
int present_phrase(uint16_t phrase);          /* 188AF */
int present_phrase_section(unsigned section); /* 188D2 */
int draw_phrase(const char *s);               /* 18B11 */
#endif

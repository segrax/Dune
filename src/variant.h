#ifndef DUNE_VARIANT_H
#define DUNE_VARIANT_H

#include <stddef.h>
#include <stdint.h>
#include "dialogue.h"
enum { VOICE_UNSELECTED = 256 };
unsigned voice_command_variant(unsigned flags,unsigned token,unsigned command);
unsigned voice_number_variant(unsigned flags,unsigned field,unsigned value);
int text_spoken(unsigned bank,unsigned number,unsigned section,char *buffer,
                size_t capacity,unsigned flags,unsigned *suffix);
int dialogue_spoken(const DialogueLine *line,unsigned section,char *caption,
                    size_t capacity,unsigned *suffix);
int text_spoken_page(unsigned bank,unsigned number,unsigned section,char *buffer,
                     size_t capacity,unsigned flags,unsigned *suffix,uint16_t *next);
int dialogue_spoken_page(const DialogueLine *line,unsigned section,char *caption,
                         size_t capacity,unsigned *suffix,uint16_t *next);
#endif

#ifndef DUNE_BOOK_TURN_H
#define DUNE_BOOK_TURN_H
#include <stdint.h>
#include <stddef.h>
#include "transition.h"
enum { BOOK_FOLD_MS = 58 * PASS_MS };
void book_fold(unsigned elapsed,int reverse,const uint8_t *previous,uint8_t *next);
void book_capture(int opening,int reverse);
void book_animate(unsigned elapsed_ms);
const uint8_t *book_frame(const unsigned **colors);
void book_cancel(void);
int book_text(uint8_t *screen,unsigned *pal,const uint8_t *book,size_t size,
              unsigned actor,unsigned bank,unsigned phrase,int number,unsigned topic);
#endif

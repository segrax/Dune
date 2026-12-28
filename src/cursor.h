#ifndef DUNE_CURSOR_H
#define DUNE_CURSOR_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    int x, y; /* Port: software pointer in game coordinates. */
    uint8_t tick, remaining;  /* DC4A, DC4B */
    int16_t target_x, target_y; /* DC4C, DC4E */
} Cursor;
_Static_assert(offsetof(Cursor,remaining)==offsetof(Cursor,tick)+1 &&
               offsetof(Cursor,target_x)==offsetof(Cursor,tick)+2 &&
               offsetof(Cursor,target_y)==offsetof(Cursor,tick)+4, "CD glide target");

void cursor_aim(Cursor *cursor, int x, int y, unsigned tick);
int cursor_step(Cursor *cursor, unsigned tick);
#endif

/* Entry points into the static routines of map.c, battle.c, combat.c,
   danger.c and ecology.c for uicall_probe.c. Each uicall_*.c includes its
   source file and replaces the library object. */
#ifndef UICALL_H
#define UICALL_H
#include <stddef.h>
#include <stdint.h>

/* The detail map's moving sprite list (3CBE) and marker table (A5C0). */
void ui_map_open(uint16_t lon, int lat);                 /* 15A86 draw order, 197C/197E */
void ui_map_close(void);                                 /* 15ADF */
void ui_set_marker(unsigned i, unsigned site, int x, unsigned y, unsigned view);
size_t ui_markers(uint8_t *out);                         /* A5C0 with its zero site */
int ui_add_sprite(unsigned id, int x, int y, int focus); /* 1C5CF, 1C60B */
size_t ui_sprite_list(uint8_t *out, unsigned extra);     /* 3CBE count, 3CC0 entries */
uint16_t ui_focus_entry(void);                           /* 4752 */
const uint8_t *ui_onmap(size_t *n);                      /* slot 37 at DBB0 */

void ui_battle_open(unsigned count, int animated);       /* 3CBE, 10B45 callback */
unsigned ui_battle_count(void);
void ui_strike(unsigned t, unsigned site);               /* 173EF */
void ui_lock_skip(uint8_t flag);                         /* 141CC */
int ui_flight_danger(void);                              /* 14182 */
unsigned ui_choose_companion(void);                      /* 1366F */
int ui_spare(unsigned t, unsigned item);                 /* 177D7 */
#endif

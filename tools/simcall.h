/* Entry points into the static routines of troops.c, combat.c, timegame.c,
   economy.c, ecology.c and state.c for simcall_probe.c. Each simcall_*.c includes
   its source file and replaces the library object. */
#ifndef SIMCALL_H
#define SIMCALL_H
#include <stddef.h>
#include <stdint.h>

int call_depart(unsigned t, unsigned target);            /* 184A6 */
void call_finish_march(unsigned t, unsigned site);       /* 183BC */
void call_resume_suspended_orders(unsigned site);        /* 16EBF */
void call_engage(unsigned site);                         /* 183FD */
void call_finish_victory(unsigned site);                 /* 17429 */
void call_update_day(void);                              /* 11C46 */
void call_grow_flagged_troops(void);                     /* 11D10 */
void call_decay_unused_skills(unsigned t);               /* 16D7B */
unsigned call_closest_supply(unsigned home, unsigned item); /* 17F90 */
void call_in_dispatch(int add, uint16_t period, uint16_t handler, uint16_t frame,
                      unsigned *index, unsigned *remaining); /* 1DA25, 1DA5F in 1D9D2 */
void call_dispatch(void);                                /* 1D9D2 */
int call_init_locations(const uint8_t *regions);         /* 10169 */
void call_prospect(unsigned t, unsigned site);           /* 170CC */
size_t call_image_size(void);
void call_assemble_image(uint8_t *image);                /* 1B427 */
void call_restore_image(const uint8_t *image);           /* 1B473 */
size_t call_pack_save_rle(uint8_t *out, const uint8_t *image); /* 1B4EA */
int call_unpack_save_rle(uint8_t *image, const uint8_t *data, size_t n); /* 1B4BB */
const uint8_t *call_attack_sheet(size_t *n);             /* ATTACK.HSQ, slot 43 */
void call_attack_import(const uint8_t *list, unsigned n); /* 4856 record, 3CC0 list */
unsigned call_attack_export(uint8_t *list);
int call_attack_fresh(void);                             /* the 10B21 list is empty */
void call_launch(void);                                  /* 10C3B */
int call_start_attack(void);                             /* 10ACD */
#endif

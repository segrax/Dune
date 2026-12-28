#ifndef DUNE_TROOPS_H
#define DUNE_TROOPS_H

#include "dialogue.h"
#include "world.h"

enum {
    TROOP_MINING = 0, TROOP_PROSPECTING = 1, TROOP_WAITING = 2,
    TROOP_MILITARY = 4, TROOP_ECOLOGY = 8, TROOP_WINDTRAP = 9
};

/* DS:4756 for an independent troop, DS:4758 onward for allied chiefs.
   Use troop_for_actor if both are present in one room. */
unsigned troop_for_actor(unsigned actor);
unsigned troop_current(void);
int troop_select(unsigned id);
/* Returns 1 on acceptance, 0 for a refused order and -1 on invalid input. */
int troop_recruit(DialogueLine *line);
void recruit_troop(unsigned t);
/* The dialogue engine and menu entries of the order and contact routines.
   A probe replaces them to record the calls. check_actor_event and
   event_line return 1 for a chosen line (CF clear), 0 for none and -1 for
   invalid script data; no_reply is the ZF of 1A1E2. */
typedef struct {
    int (*check_actor_event)(unsigned ax, DialogueLine *line); /* 196F1 */
    int (*event_line)(unsigned ax, DialogueLine *line);        /* 1970B */
    void (*start_voice)(const DialogueLine *line);             /* 19EFD */
    int (*no_reply)(void);                                     /* 1A1E2 */
    void (*close_menu)(void);                                  /* 1D2E2 */
    void (*restore_strategy_menu)(void);                       /* 18770 */
} OrderEngine;
extern OrderEngine order_engine;
int chief_event(unsigned id,unsigned event,DialogueLine *line);
/* DOS order entries on a troop record; -1 only for invalid script data. */
int request_specialist_task(unsigned t, unsigned variant, DialogueLine *line); /* 16A35 */
int request_supply_trip(unsigned t, DialogueLine *line);       /* 16A33 */
int request_scouting(unsigned t, DialogueLine *line);          /* 16A45 */
int request_mining(unsigned t, DialogueLine *line);            /* 16A71 */
int request_military(unsigned t, DialogueLine *line);          /* 16A83 */
int request_ecology(unsigned t, DialogueLine *line);           /* 16A87 */
int validate_troop_move(unsigned t, unsigned target, DialogueLine *line); /* 182DA */
int troop_order(unsigned id, unsigned job, DialogueLine *line);
int troop_move(unsigned id, unsigned site_id, DialogueLine *line);
void troop_route_begin(void);
void troop_route_clear(void);
int troop_route_add(unsigned site_id);
int troop_route_commit(DialogueLine *line);
unsigned troop_destination(unsigned id);
void troop_step(unsigned id);
/* Internal order interface uses data segment offsets. */
void arrive_at_site(unsigned t,unsigned site);
void clear_special_task(unsigned t);
int troop_depart(uint16_t troop_offset, uint16_t site_offset);
int troop_detach(unsigned t, unsigned site);
int troop_attach(unsigned t, unsigned site);
void troop_retire(unsigned t, unsigned site);
void troop_reclaim_slot(unsigned t, unsigned site);
void troop_assign(unsigned t, unsigned job);
void mark_territory(unsigned site);
void mark_enemy_territory(unsigned site);
void mark_ecology(unsigned site);

#endif

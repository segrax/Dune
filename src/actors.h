#ifndef DUNE_ACTORS_H
#define DUNE_ACTORS_H

#include "dialogue.h"

void actors_refresh(void);
void actor_end_dialogue(unsigned actor);
/* 197D9..197E5, 19825 and 19849 of 197CF close_conversation. */
void actor_close_dialogue(unsigned actor);
int update_companion_icon(unsigned actor);
void leave_dialogue_closeup(unsigned actor);
/* 136D3 for the event in 23h. */
int actors_room_event(DialogueLine *line);
int actors_in_room(uint8_t ids[16]);
/* Actor commands 120..143 include up to eight Fremen chiefs. */
int actor_commands(unsigned commands[23]);
/* Return the pointed command, or zero on empty space. Hovering never
   changes the selected troop. Resolve a click with actor_from_command. */
unsigned actor_command(int x, int y);
/* 19285 and 192C9 at DX=X, BX=Y: 1 (carry) with the anchor, 2Fh for the
   aircraft or the companion id in *CX. */
int pick_room_actor_or_aircraft(int x, int y, unsigned *cx);
int pick_companion_portrait(int x, int y, unsigned *cx);
int actor_from_command(unsigned command);
/* Directions are up, right, down, left (0..3). Positive destinations are
   one-based rooms, negative destinations are world exits, zero is blocked. */
int actors_exit(unsigned direction);
/* Move Paul and all following characters to a resolved DOS position. */
int actors_relocate(unsigned dx, unsigned bx);
void actors_relocate_followers(unsigned dx, unsigned bx);
/* Return 1 on success, 0 when blocked and -1 for invalid input or data.
   A nonzero line->phrase is an actor reaction, including on refusal. */
int actors_move(unsigned direction, DialogueLine *line);
int actors_depart(DialogueLine *line);
void actors_dismiss_temporary(unsigned actor);
void actors_enter_site(unsigned id);
int actors_arrive(DialogueLine *line);
int check_actor_event(unsigned actor, DialogueLine *line);
int room_event_reaction(unsigned actor, DialogueLine *line);
int invite_follower(unsigned actor, DialogueLine *line);
int dismiss_follower(unsigned actor, DialogueLine *line);
int begin_reactions(void);
/* 13551 show_reaction_menu: 2 when 12FFB follows, -1 without scripts. */
int show_reaction_menu(void);
int actors_enter(DialogueLine *line);
int actor_follow(unsigned actor, int follow, DialogueLine *line);

#endif

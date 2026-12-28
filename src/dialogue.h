#ifndef DUNE_DIALOGUE_H
#define DUNE_DIALOGUE_H

#include <stdint.h>

typedef struct {
    unsigned actor, bank, phrase, voice;
    unsigned action, condition, offset;
} DialogueLine;

void dialogue_place(unsigned site);
void update_reminder(void);
void dialogue_reset(void);
void dialogue_bootstrap(void);
int dialogue_begin(unsigned actor);
void prepare_dialogue_display(void);
/* Returns 1 for a new line, 0 at end, -1 for invalid script data. */
int dialogue_report(DialogueLine *line);
int dialogue_next(DialogueLine *line);
/* Actor event lists 4 to 7 use a separate replay mask. */
int dialogue_event(unsigned actor, unsigned slot, DialogueLine *line);
int dialogue_shared_record(unsigned off);
int dialogue_prepare_next(DialogueLine *line);
void dialogue_finish_page(const DialogueLine *line,int selected);
int dialogue_shared(unsigned actor, unsigned group, DialogueLine *line);
/* The scan entries of 19F31..1A03F and 196D8..19761. SI is a script
   address (AA76-based); 0 is CF set at the end of the list. */
unsigned select_dialogue_group(unsigned slot);
int scan_dialogue_lines(unsigned *si, DialogueLine *line, int present);
int scan_special_dialogue(unsigned *si, DialogueLine *line);
int scan_dialogue_list(unsigned group, DialogueLine *line);
int scan_actor_event_list(unsigned actor, DialogueLine *line);
int scan_actor_final_list(unsigned actor, DialogueLine *line);
int next_telepathic_report(DialogueLine *line);
int flight_companion_event(unsigned actor, DialogueLine *line);
/* A line's voice number is its phrase less this base of the bank. */
void dialogue_voice_bases(void);
unsigned dialogue_phrase_bank(unsigned offset);
unsigned dialogue_voice_base(unsigned actor);
unsigned dialogue_narrator_voice_base(void);
/* One-based CONDIT.HSQ expression number. Returns zero on malformed input. */
int dialogue_condition(unsigned number, uint16_t *result);

#endif

#ifndef DUNE_MESSAGES_H
#define DUNE_MESSAGES_H

#include "dialogue.h"

/* Newest first, zero-based. read=0 for unread, 1 for archived messages. */
unsigned message_count(int read);
int message_actor(int read, unsigned index);
int message_select(int read,unsigned index);
int message_hide_sender(void);
int message_open(int read, unsigned index, DialogueLine *line);
void message_close(void);

/* Deferred location notifications, separate from palace transmissions. */
void message_remove_oldest(void);
void message_clear_reminders(void);
void message_clear_chief(unsigned site);
int message_room_event(unsigned actor, DialogueLine *line);
/* 12AD8 and 12B00. */
int location_message_is_local(DialogueLine *line,int *result);
int local_report(uint8_t event,unsigned actor,uint16_t site,DialogueLine *line);
int message_poll(DialogueLine *line);
int message_mosaic_changed(void);
void message_mosaic(unsigned *pixels);
int remote_report_active(void);
int message_active(void);
int message_background(uint8_t *page,unsigned *palette);
unsigned message_troop(void);
void message_finish(void);

void emperor_begin(void);
int emperor_poll(void);
void check_spice_deadline(void);
unsigned shipment_options(uint16_t amounts[4]);
int shipment_select(unsigned index);
int shipment_commit(void);
int shipment_send(unsigned index);
void shipment_dialogue(unsigned action);

#endif

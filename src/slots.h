#ifndef DUNE_SLOTS_H
#define DUNE_SLOTS_H

#include <stddef.h>
#include <stdint.h>

enum { SLOT_INITIAL, SLOT_LOG1, SLOT_LOG2, SLOT_ENTRY, SLOT_DISCOVERY, SLOT_COUNT };

/* Derive the port's saves directory from the path to data/DUNE.DAT.
   Until slots_open succeeds, movement does not write any files. */
int slots_open_directory(const char *path);
int slots_open(const char *data_path);
void slots_close(void);
/* Port: whether slots_open found the saves directory. */
int slots_available(void);
int slot_save(unsigned id);
int slot_load(unsigned id);
int slot_status(unsigned id, uint16_t *ticks);
/* Copies the localized menu text even for empty slots. Returns presence. */
int slot_label(unsigned id, char *text, size_t capacity);
/* 1B2CD: dates a log label in place from ticks (world.ticks layout). */
void insert_slot_date_and_time(char *text, uint16_t ticks);

#endif

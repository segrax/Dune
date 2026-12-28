#ifndef DUNE_INIT_H
#define DUNE_INIT_H

#include <stddef.h>
#include <stdint.h>

/* 1E4AD. Port: parsed driver requests survive a new game. */
typedef struct {
    uint8_t system, audio, drivers;
    uint16_t xms, joystick[4], music_port, sound[3];
    char saves[116];
} LaunchOptions;
extern LaunchOptions launch_options;
void parse_command_line(const char *args);
int relocate_offset_table(uint8_t *data,size_t length,uint16_t base);

/* DOS stored the first count words as relocated segment offsets. */
typedef struct {
    uint8_t *bytes;
    size_t size, count;
    uint8_t **entries;
} ScriptTable;

extern uint16_t latitude[99][4], reciprocal[99];
extern uint8_t *world_map, *map_origin;
extern size_t world_map_size;
extern ScriptTable dialogue, conditions;

/* ticks is the low word of the BIOS tick count. Call after
   archive_open. game_init only loads the tables and seeds (tests). */
int init_game_data(unsigned short ticks);
int game_init(unsigned short ticks);
int game_restart(void);
void game_shutdown(void);
uint16_t random_masked(uint16_t mask);
uint16_t random_masked_state(void);
uint16_t random_word(void);
uint16_t random_word_state(void);
uint16_t random_range(uint16_t maximum);
uint16_t random_range_state(void);
void random_range_stir(uint16_t value);

#endif

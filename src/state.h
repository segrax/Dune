#ifndef DUNE_STATE_H
#define DUNE_STATE_H

#include <stdint.h>

#include "speech.h"
#include "world.h"
extern uint8_t story_history[0xa2];
/* CS:128F and CS:165A, read-only bytecode and credit dispatch words
   (code_tables.c). */
enum { SCENES_START = 0x128f, SCENES_END = 0x1392 };
extern const uint8_t story_scenes[SCENES_END-SCENES_START], credit_slides[34];

/* 1E594's hardware services. The window supplies them; tests and the
   restart after the ending pass none. */
typedef struct {
    int (*open_archive)(void);                     /* 1E5DC */
    void (*open_video)(void);                      /* 1E5DF..1E613 */
    void (*calibrate_joystick)(void);              /* 1E627 */
    void (*init_mouse)(void);                      /* 1E62F */
    void (*install_timer)(void);                   /* 1E632 */
    void (*init_resource_cache)(void);             /* 1E635 */
    void (*attach_video_timer)(unsigned flags);    /* 1E640 */
    void (*set_cursor_bounds)(unsigned ax,unsigned bx,unsigned cx,unsigned dx); /* 1E659 */
    const SoundPlatform *sound;                    /* 1E665 */
} SystemPlatform;
int init_system(const SystemPlatform *platform);
int init_map_locations(void);
void set_new_game_location(void);
/* Port: a new game from the load image (1E594 without the hardware
   services, then 100B0 on the same random state). Call after game_init. */
int state_init(void);
unsigned movie_flags(unsigned id);
int state_save(const char *path);
int state_load(const char *path);
int state_time(const char *path, uint16_t *ticks);

#endif


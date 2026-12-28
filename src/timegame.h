#ifndef DUNE_TIMEGAME_H
#define DUNE_TIMEGAME_H

#include <stdint.h>

uint16_t game_time(void);
unsigned game_day(void);
unsigned game_phase(void);
unsigned game_sky(void);
/* The room installs a handler after drawing its initial sky. Zero steps
   means apply the whole palette now. Otherwise fade one step toward it. */
typedef void (*SkyHandler)(unsigned bank, unsigned remaining);
void time_sky_handler(SkyHandler render);
/* 13916, also called directly by 14885 outside the timed list. */
void step_sky_transition(void);
void update_outdoor_sky(void);
void pause_game_time(void);
void reset_game_pause(void);
void time_reset(void);
void update_statistics(void);
/* IRQ 0 (1EF6A): CE7A and, with PHASE, the phase countdown. */
void time_interrupt(unsigned ticks, int phase);
/* 11B23 consumes 46DD once, after notifications. */
int run_pending_time_update(int display);
int finish_battle_update(int display);
/* time_interrupt and the clock of one 1D815 pass (1D831..1D84B). */
void time_tick(unsigned ticks);
void time_advance(unsigned slots);
void time_travel_step(void);
int wait_until(unsigned phase, int display);
void time_wait_evening(void);
void time_wait_morning(void);
void queue_message(unsigned code, int location);
void time_location_message(unsigned code, uint16_t offset);

/* The 20-entry timer list at DS:DC66 (runtime.callbacks) is distinct from
   the 16 phases of a day. An entry is named by the CS offset of its DOS
   handler; the port keeps the native function beside it. */
typedef void (*TimerCallback)(void);
enum {
    TIMED_CREDITS_MOVIE = 0x0a16,  /* 10A16 */
    TIMED_ATTACK = 0x0b45,         /* 10B45 */
    TIMED_SCENE_BLINK = 0x176b,    /* 1176B */
    TIMED_SKY_TRANSITION = 0x3916, /* 13916 */
    TIMED_REPORT_SIGNAL = 0x2cc7, /* 12CC7 */
    TIMED_HARVESTER = 0x4bb9,     /* 14BB9 */
    TIMED_MAP_MARKERS = 0x6b34,    /* 16B34 */
    TIMED_DIALOGUE_VOICE = 0xa7c2, /* 1A7C2 */
    TIMED_POOL_RIPPLE = 0xc0b6,    /* 1C0B6 */
};
int add_timed_callback(uint16_t period, uint16_t handler, TimerCallback callback);
void remove_timed_callback(uint16_t handler);
void clear_timed_callbacks(void);
int timed_callback_installed(uint16_t handler);
void dispatch_timed_callbacks(void);
/* Screens whose clock the port does not run (story scenes, the report
   panel, dispatch, speech) still pass through 1D9D2 in DOS. CE7A runs
   on all of them; the game clock does not. */
void time_callbacks_tick(unsigned ticks);

#endif

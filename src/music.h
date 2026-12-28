#ifndef DUNE_MUSIC_H
#define DUNE_MUSIC_H

#include <stddef.h>
#include <stdint.h>
int allocate_music_buffer(void);
void release_music_buffer(void);

/* Packed MIDI status and data bytes, least significant byte first. */
typedef void (*MusicOutput)(uint32_t message);

enum { MUSIC_RELATIVE=0, MUSIC_SEQUENTIAL=1, MUSIC_SHUFFLE=3, MUSIC_OFF=4 };
enum { MUSIC_GAME, MUSIC_GLOBE, MUSIC_BOOK, MUSIC_CREDITS, MUSIC_VIRGIN,
       MUSIC_CRYO, MUSIC_IRULAN, MUSIC_TITLE };

/* DS:DBCA..DBD3 and the playlist cursor at 380E. */
typedef struct {
    uint8_t resident;   /* DBCA: the song in the DBB6 buffer */
    uint8_t playing;    /* DBCB */
    uint8_t pending;    /* DBCC: the next cue, started once the driver idles */
    uint8_t status;     /* DBCD: bit 7 playing, bit 6 fading */
    uint16_t bar;       /* DBCE */
    uint16_t left;      /* DBD0: ticks left in the bar, from 60h */
    uint16_t gap;       /* DBD2: CE7A when the playlist gap began, or 0 */
    uint16_t next;      /* 380E: DS offset of the next entry of 37FA */
} MusicState;
extern MusicState music_state;

/* The far entries 3971..3985 of the loaded music driver (DNMID or DNADP).
   Each returns the driver status that DOS stores in DBCD. */
typedef struct {
    uint8_t (*start)(const uint8_t *song,size_t size,uint8_t once);   /* 3971 */
    uint8_t (*stop)(void);                                            /* 3975 */
    uint8_t (*finish)(void);                                          /* 3979 */
    uint8_t (*fade)(uint16_t duration,uint8_t level,uint8_t pan);     /* 397D */
    uint8_t (*tick)(uint16_t *bar,uint16_t *left);                    /* 3981 */
    void (*volume)(uint8_t level,uint8_t pan);                        /* 3985 */
} MusicDriver;
const MusicDriver *music_driver(void);
/* Port: replace the driver, as the checks do with a recorder. NULL
   selects the driver music_use_fm chose. */
void music_set_driver(const MusicDriver *driver);
void music_set_output(MusicOutput output);
extern unsigned music_loaded_resource; /* Port: the last resource 1AE62 read */

/* Run on one thread. The output callback must not reenter the player. */
int music_play(const char *name, MusicOutput output);
int music_playlist(MusicOutput output);
int music_mode(unsigned mode,MusicOutput output);
void music_shuffle(void);
unsigned music_context(unsigned scene);
int music_cd_ready(uint16_t now,uint16_t *started,int voice,int opening);
int music_scene(unsigned scene,MusicOutput output);
void play_pending_music(void);
void load_music_resource(uint8_t id);
void play_music(uint8_t id);
void select_scene_music(unsigned scene);
void play_credits_music(void);
void play_logo_music(void);
void restart_music_playlist(void);
int check_music_enabled(void);
unsigned music_track(void);
int music_active(void);
int music_cursor(void);
void music_irq(void);
void music_tick(unsigned elapsed_ms);
void music_stop(void);
void music_close(void);
void poll_pending_music(void);
void poll_music(void);
void music_fade_out(void);
void music_use_fm(int enabled);
void music_speech(int active);
int music_speech_active(void);

#endif

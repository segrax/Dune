#ifndef DUNE_EFFECTS_H
#define DUNE_EFFECTS_H

#include <stddef.h>
#include <stdint.h>

enum {
    EFFECT_SHIPMENT=1, EFFECT_BOOK, EFFECT_ATTACK, EFFECT_PANEL,
    EFFECT_EXTERIOR, EFFECT_TAKEOFF, EFFECT_LANDING, EFFECT_WORM,
    EFFECT_DISCONNECT, EFFECT_CONNECT, EFFECT_RATE=22050
};

/* 14937 tests the HNM counter in the montage and during boarding. */
enum { WORM_RELEASE_FRAME=11 };

/* A VOC repeat is a half-open interval in mono sample units. Zero
   passes means indefinite playback. SN6 has two consecutive loops. */
enum { EFFECT_MAX_LOOPS=2 };
typedef struct {
    size_t start, end;
    unsigned passes;
} EffectLoop;

typedef struct {
    uint8_t *pcm;
    size_t length;
    unsigned loop_count;
    EffectLoop loops[EFFECT_MAX_LOOPS];
} Effect;

/* Initialize with {0}. Unsigned mono PCM followed through the loop table. */
int effect_load(Effect *effect, unsigned id);
const Effect *effect_resident(unsigned id);
void effect_discard(void);
void effect_free(Effect *effect);
unsigned effect_exterior(void);

#endif

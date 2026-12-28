#ifndef DUNE_FM_H
#define DUNE_FM_H
#include <stdint.h>
#include <stddef.h>
#include "music.h"

enum { FM_RATE=48000, FM_FRAMES=FM_RATE/200 };
extern const MusicDriver dnadp;
void fm_render(int16_t *stereo);
void music_render(int16_t *stereo);

int fm_open(void);
void fm_pump(int paused);
void fm_flush(void);
void fm_close(void);
#endif

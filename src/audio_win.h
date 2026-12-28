#ifndef DUNE_AUDIO_WIN_H
#define DUNE_AUDIO_WIN_H
#include "speech.h"

/* The WinMM digital driver for speech.h. */
const SpeechDriver *audio_speech_driver(void);
/* Port: stereo PCM is available, queried without claiming the endpoint. */
int audio_probe(void);
/* Port: the effect still queued, for the device test. */
unsigned audio_active_effect(void);
void audio_pause(int paused);
void audio_close(void);
#endif

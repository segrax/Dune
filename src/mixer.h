#ifndef DUNE_MIXER_H
#define DUNE_MIXER_H
#include <stdint.h>
typedef struct {
    uint8_t current, target;
    uint16_t pattern;
} MixerFade;
uint8_t mixer_gain(uint8_t level,uint8_t pan);
void mixer_fade(MixerFade *fade,uint8_t target,unsigned duration);
int mixer_fade_due(MixerFade *fade);
void mixer_step_gain(MixerFade *fade);
void mixer_step_level(MixerFade *fade);
void mixer_step(MixerFade *fade);
int mixer_midi_step(MixerFade *fade);
/* Low byte for speech, high byte for music, as in the CD driver flags. */
enum { MIXER_DEVICE=1, MIXER_GAIN=4, MIXER_PAN=8 };
void mixer_devices(unsigned speech,unsigned music);
int mixer_has_music(void);
int mixer_has_voice(void);
unsigned mixer_device_bits(int music);
void set_speech_volume(void);
void set_music_volume(void);
void lower_music_for_speech(void);
void restore_music_volume(void);
void mixer_default_captions(void);
int mixer_draw(void);
int mixer_drag(int x,int y,int dx,int dy);
/* mixer_click: 0 outside 2886 (close_menu), 1 the panel to redraw from 1A3F9 (1A5DB), 2
   play_voice_test, 3 a press that redraws nothing. */
enum { MIXER_OUTSIDE, MIXER_REDRAW, MIXER_PREVIEW, MIXER_HELD };
int mixer_click(int x, int y);
/* Caption presentation is independent of the voice fader. */
enum { MIXER_SUBTITLES, MIXER_BALLOONS, MIXER_NO_SUBTITLES };
unsigned mixer_caption_mode(unsigned dialogue_offset,unsigned section);
void mixer_pcm(unsigned char *dst,const unsigned char *src,unsigned length,int channel);
#endif

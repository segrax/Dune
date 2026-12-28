#include "fm.h"
#include "adlib.h"
#include "mixer.h"
#include "music.h"
#include "opl3.h"

/* DNADP, the AdLib music driver, behind the entries at 3971..3985.
   Comments give its file offsets; adlib.c holds the sequencer. The
   packed nibble gain stands for the Sound Blaster mixer register 26h
   that 0882 writes. */
static opl3_chip chip;
static uint8_t status;                      /* 009A: bit 7 playing, bit 6 fading */
static uint8_t level=0xee;                  /* 009E: the gain 0248 sets */
static MixerFade volume={0xee,0xee,1};      /* 009C current, 009D target, 009F pattern */

static void write_register(unsigned reg,unsigned value)
{
    OPL3_WriteRegBuffered(&chip,(uint16_t)reg,(uint8_t)value);
}

/* 01FE. */
static uint8_t fm_stop(void)
{
    adlib_stop();
    return status=0;
}

/* 02B2. The song plays at the gain last set by 0248. */
static uint8_t fm_start(const uint8_t *song,size_t size,uint8_t once)
{
    /* DNADP drives the OPL2 register bank. Leave extended mode off. */
    OPL3_Reset(&chip,FM_RATE);
    volume.current=level;
    volume.target=volume.current;
    if (!adlib_start(song,size,write_register,once)) return status=0;
    return status=0x80;
}

/* 029C. */
static uint8_t fm_finish(void)
{
    adlib_finish();
    return status;
}

/* 025B. Both sides move towards the gain packed from level and pan. */
static uint8_t fm_fade(uint16_t duration,uint8_t target,uint8_t pan)
{
    mixer_fade(&volume,mixer_gain(target,pan),duration);
    if (status&0x80) status|=0x40;
    return status;
}

/* 0248. */
static void fm_volume(uint8_t target,uint8_t pan)
{
    level=mixer_gain(target,pan);
    volume.target=level;
    volume.pattern=0xffff;
}

/* 082D. Arrival ends the fade; a fade to silence stops the song. */
static void fm_fade_step(void)
{
    if (volume.current==volume.target) {
        volume.pattern=1;
        status&=0xbf;
        return;
    }
    mixer_step_gain(&volume);
    if (!volume.current) fm_stop();
}

/* 0373, from the 200 Hz interrupt. */
static uint8_t fm_tick(uint16_t *bar,uint16_t *left)
{
    if (status&0x80) {
        if (!adlib_tick()) status=0;
        if (mixer_fade_due(&volume)) fm_fade_step();
    }
    unsigned b,l;
    adlib_position(&b,&l);
    *bar=(uint16_t)b;
    *left=(uint16_t)l;
    return status;
}

const MusicDriver dnadp={fm_start,fm_stop,fm_finish,fm_fade,fm_tick,fm_volume};

void fm_render(int16_t *stereo)
{
    int left=volume.current>>4, right=volume.current&15;
    OPL3_GenerateStream(&chip,stereo,FM_FRAMES);
    for (int i=0;i<FM_FRAMES*2;i+=2) {
        stereo[i]=(int16_t)(stereo[i]*left/15);
        stereo[i+1]=(int16_t)(stereo[i+1]*right/15);
    }
}

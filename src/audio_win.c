#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "audio_win.h"
#include "effects.h"
#include "mixer.h"
#include <stdlib.h>
#include <string.h>

/* The WinMM digital driver behind speech.h, in place of DNSBP's 3991..39A5
   entries. Speech arrives as the 3811/3819 blocks of the 3813 buffer; an
   effect block (376A 1..10) plays the VOC blocks 1ABE9 left in the 3813
   buffer, decoded with their loops by effect_resident. The
   completion callback writes the block state, as the DMA interrupt does:
   3 after the block tagged last, else 0. Keep the endpoint open between
   lines. Port: the device needs interleaved stereo, so each header owns
   a converted copy. */
enum { HEADERS=2*EFFECT_MAX_LOOPS+3 };
static HWAVEOUT device;
static unsigned sample_rate;
static WAVEHDR headers[HEADERS];
static VoiceBlock *pending[2];
static unsigned pending_count;
static int started;
/* Port: the samples left in the VOC sound block a 1AB75 stream opened
   with, which the DOS driver parses itself. */
static uint32_t voc_left;
static unsigned current_effect, repeating;
static int indefinite;

static void CALLBACK done(HWAVEOUT out,UINT message,DWORD_PTR instance,DWORD_PTR p1,DWORD_PTR p2)
{
    (void)out,(void)instance,(void)p2;
    if (message!=WOM_DONE) return;
    VoiceBlock *block=(VoiceBlock *)((WAVEHDR *)p1)->dwUser;
    if (block) block->state=block->tag&0x80 ? 3 : 0;
}

/* Port: use a query without claiming the endpoint. */
int audio_probe(void)
{
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,22050,44100,2,8,0};
    return waveOutOpen(NULL,WAVE_MAPPER,&format,0,0,WAVE_FORMAT_QUERY)==MMSYSERR_NOERROR;
}

static int queued(void)
{
    for (int i=0;i<HEADERS;++i)
        if (headers[i].dwFlags&WHDR_INQUEUE) return 1;
    return 0;
}

unsigned audio_active_effect(void)
{
    return queued() ? current_effect : 0;
}

/* Do not free PCM while the device still owns a prepared header. */
static void release_header(WAVEHDR *h)
{
    if (h->dwFlags&WHDR_PREPARED) waveOutUnprepareHeader(device,h,sizeof *h);
    free(h->lpData);
    ZeroMemory(h,sizeof *h);
}

/* 3995. */
static void stop(void)
{
    if (device && queued()) waveOutReset(device);
    /* The reset completes every queued header through done(); blocks
       never submitted are free again. */
    for (unsigned i=0;i<pending_count;++i) pending[i]->state=0;
    for (int i=0;i<HEADERS;++i) release_header(headers+i);
    pending_count=0;
    started=0;
    current_effect=repeating=0;
    indefinite=0;
}

static int open_device(unsigned rate)
{
    if (device && rate!=sample_rate) {
        waveOutClose(device);
        device=NULL;
    }
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,rate,rate*2,2,8,0};
    /* Retry the Windows mapper once if the previous endpoint went away. */
    for (int attempt=0;!device && attempt<2;++attempt)
        if (waveOutOpen(&device,WAVE_MAPPER,&format,(DWORD_PTR)done,0,CALLBACK_FUNCTION))
            device=NULL;
    if (device) sample_rate=rate;
    return device!=NULL;
}

/* One mono run to a free header, marking BLOCK when it completes. */
static int submit(const uint8_t *pcm,size_t length,VoiceBlock *block,unsigned loop,unsigned passes)
{
    WAVEHDR *h=NULL;
    for (int i=0;i<HEADERS && !h;++i)
        if (!(headers[i].dwFlags&WHDR_INQUEUE)) h=headers+i;
    if (!h || !length || length>MAXDWORD/2) return 0;
    release_header(h);
    h->lpData=malloc(2*length);
    if (!h->lpData) return 0;
    mixer_pcm((unsigned char *)h->lpData,pcm,(unsigned)length,0);
    h->dwBufferLength=(DWORD)(2*length);
    h->dwUser=(DWORD_PTR)block;
    MMRESULT error=waveOutPrepareHeader(device,h,sizeof *h);
    if (!error && loop) {
        h->dwFlags|=WHDR_BEGINLOOP|WHDR_ENDLOOP;
        h->dwLoops=passes ? passes : MAXDWORD;
    }
    if (error || waveOutWrite(device,h,sizeof *h)) {
        release_header(h);
        return 0;
    }
    return 1;
}

/* A stream block: the first at its offset, refills past their head.
   Port: a 1AB75 or 1A86C first block starts at a VOC sound block (type
   1, three length bytes, rate and pack), whose length bounds the
   samples. 1AB75 keeps the length 1A93F read from the buffer start,
   1A86C subtracts the offset; either ends within the 2000h read. */
static void submit_block(VoiceBlock *block,unsigned head)
{
    const uint8_t *data=speech_state.buffer ? speech_state.buffer+block->offset+head : NULL;
    uint32_t count=block->length;
    if (data && speech_state.voc) {
        if (!head) {
            uint32_t size=data[1]|data[2]<<8|(uint32_t)data[3]<<16;
            voc_left=data[0]==1 && size>=2 ? size-2 : 0;
            data+=VOICE_HEADER;
            uint32_t room=VOICE_READ>block->offset ? VOICE_READ-block->offset : 0;
            if (count>room) count=room;
            count=count>VOICE_HEADER ? count-VOICE_HEADER : 0;
        }
        if (count>voc_left) count=voc_left;
        voc_left-=count;
    }
    if (count && data && submit(data,count,block,0,0)) return;
    block->state=block->tag&0x80 ? 3 : 0;
}

/* SN6 has two consecutive loops; only the tail marks the block. */
static void play_effect(const Effect *sound,VoiceBlock *block)
{
    size_t start=0;
    for (unsigned i=0;i<sound->loop_count;++i) {
        const EffectLoop *loop=&sound->loops[i];
        if (loop->start>start) submit(sound->pcm+start,loop->start-start,NULL,0,0);
        if (submit(sound->pcm+loop->start,loop->end-loop->start,NULL,1,loop->passes)) ++repeating;
        indefinite=!loop->passes;
        start=loop->end;
    }
    if (start>=sound->length || !submit(sound->pcm+start,sound->length-start,block,0,0))
        block->state=block->tag&0x80 ? 3 : 0;
}

/* 3991. Port keeps an active indefinite loop on a repeated request. */
static void play(VoiceBlock *block)
{
    unsigned id=speech_state.resident;
    if (id && id<=10) {
        if (id==current_effect && repeating && indefinite && queued()) return;
        stop();
        const Effect *sound=effect_resident(id);
        if (!sound || !open_device(EFFECT_RATE)) return;
        current_effect=id;
        play_effect(sound,block);
        return;
    }
    if (!block->state) return;
    VoiceBlock *later[2];
    unsigned n=pending_count;
    memcpy(later,pending,sizeof later);
    stop();
    if (!speech_state.rate || !open_device(speech_state.rate)) return;
    effect_discard();
    started=1;
    submit_block(block,0);
    for (unsigned i=0;i<n;++i) submit_block(later[i],VOICE_HEADER);
}

/* 39A1. Before 3991 the refill waits for the first block. */
static void queue(VoiceBlock *block)
{
    if (started) submit_block(block,VOICE_HEADER);
    else if (pending_count<2) pending[pending_count++]=block;
}

/* 3999. Finish the active pass, then play the queued tail. */
static void release(void)
{
    if (repeating && !waveOutBreakLoop(device)) --repeating;
}

/* 39A5. mixer_pcm applies 288E and 28A6 at each submission. */
static void volume(uint8_t level,uint8_t pan)
{
    (void)level,(void)pan;
}

static const SpeechDriver winmm={ play,stop,release,queue,volume };

const SpeechDriver *audio_speech_driver(void)
{
    return &winmm;
}

void audio_pause(int paused)
{
    if (!queued()) return;
    if (paused) waveOutPause(device);
    else waveOutRestart(device);
}

void audio_close(void)
{
    stop();
    if (device) waveOutClose(device);
    device=NULL;
    effect_discard();
}

/* The game's side of the digital driver: the two block headers at
   3811/3819 in the 3813 buffer, the 3821 stream that refills them, the
   resident effect 376A and the far entries 3991..39A5 of the driver
   1E76A loads. The Windows build installs a WinMM driver behind them. */
#include "speech.h"
#include "archive.h"
#include "init.h"
#include "mixer.h"
#include "music.h"
#include "play.h"
#include "portrait.h"
#include "timegame.h"
#include <stdlib.h>
#include <string.h>

/* Port: the 4E20h bytes 1AE54 carves, present from the start for the
   builds that run no 1E76A (the default device). */
static uint8_t digital_buffer[VOICE_BUFFER];
SpeechState speech_state={ { { 0,0,0,0 },{ VOICE_SECOND,0,0,0 } },digital_buffer };
uint16_t sound_driver_message;

/* Port: the default device, a model of DNSBP for the builds without a
   sound card. 3991 plays a streamed block, 39A1 queues the next (held
   until 3991 when the device has not started) and each CE7A tick plays
   22050/200 samples. A drained block is free again, or in state 3 when
   it was the last (tag 80h). The effects are not modelled. A first block
   left at a VOC sound block (voc) plays that block's samples. */
static VoiceBlock *device_block,*device_next;
static int device_started;
static uint32_t device_left,device_voc;  /* samples*200 left; VOC samples left */

static uint32_t device_samples(const VoiceBlock *block,unsigned head)
{
    const SpeechState *s=&speech_state;
    uint32_t count=block->length;
    if (s->voc) {
        if (!head) {
            const uint8_t *data=s->buffer ? s->buffer+block->offset : NULL;
            uint32_t size=data ? data[1]|data[2]<<8|(uint32_t)data[3]<<16 : 0;
            device_voc=data && data[0]==1 && size>=2 ? size-2 : 0;
            uint32_t room=VOICE_READ>block->offset ? VOICE_READ-block->offset : 0;
            if (count>room) count=room;
            count=count>VOICE_HEADER ? count-VOICE_HEADER : 0;
        }
        if (count>device_voc) count=device_voc;
        device_voc-=count;
    }
    return count*200;
}

static void device_end(VoiceBlock *block)
{
    block->state=block->tag&0x80 ? 3 : 0;
}

static void device_start(VoiceBlock *block,unsigned head)
{
    device_block=block;
    device_left=device_samples(block,head);
    if (!device_left) {
        device_block=NULL;
        device_end(block);
    }
}

static void device_play(VoiceBlock *block)
{
    VoiceBlock *next=device_next;
    device_block=device_next=NULL;
    device_started=0;
    if (speech_state.resident!=VOICE_STREAMED || !block->state) return;
    device_started=1;
    device_start(block,0);
    if (next) {
        if (device_block) device_next=next;
        else device_start(next,VOICE_HEADER);
    }
}

static void device_stop(void)
{
    device_block=device_next=NULL;
    device_started=0;
}

static void device_queue(VoiceBlock *block)
{
    if (device_block || !device_started) device_next=block;
    else device_start(block,VOICE_HEADER);
}

static void ignore(void) { }
static void ignore_volume(uint8_t level,uint8_t pan) { (void)level,(void)pan; }
static const SpeechDriver device={ device_play,device_stop,ignore,device_queue,ignore_volume };
static const SpeechDriver *driver=&device;

void speech_set_driver(const SpeechDriver *next)
{
    device_stop();
    driver=next ? next : &device;
}

/* Port: the model device's share of TICKS 200 Hz interrupts. */
void speech_device_ticks(unsigned ticks)
{
    if (driver!=&device) return;
    uint32_t budget=ticks*22050u;
    while (budget && device_block) {
        if (device_left>budget) {
            device_left-=budget;
            return;
        }
        budget-=device_left;
        VoiceBlock *done=device_block;
        device_block=NULL;
        device_end(done);
        if (device_next) {
            VoiceBlock *next=device_next;
            device_next=NULL;
            device_start(next,VOICE_HEADER);
        }
    }
}

const SpeechDriver *speech_driver(void)
{
    return driver;
}

/* Port: the model of 1A87E's device. DNSBP plays the block in state 3
   and the first 200 Hz interrupt at or after its final 22,050 Hz sample
   ends it. */
static uint16_t model_now,model_left;
static void model_play(VoiceBlock *block)
{
    const SpeechState *s=&speech_state;
    model_left=s->buffer ? freq_ticks(s->buffer,(size_t)block->offset+block->length) : 0;
    if (!model_left) model_left=1;
    block->state=3;
}
static uint16_t model_ticks(void) { return model_now; }
static void model_poll(void)
{
    if (!model_left) return;
    ++model_now;
    if (!--model_left) speech_state.block[0].state=speech_state.block[1].state=0;
}
static const SpeechClock model={ model_play,model_ticks,model_poll };
static const SpeechClock *clock=&model;
static uint32_t calibrated;

void speech_set_clock(const SpeechClock *next)
{
    clock=next ? next : &model;
}

uint32_t calibrated_speech_step(void)
{
    return calibrated;
}

/* 1A87E calibrate_speech_ticks. FREQ.HSQ (effect 11) plays from 3811 and
   the CE7Ah ticks until neither block is in state 3, times 800h, are the
   cue step 2882:2884 of 1A7C2. */
void calibrate_speech_ticks(void)
{
    if (!mixer_has_voice()) return;                          /* 1A880 */
    stop_digital_output();                                   /* 1A885 */
    load_sound_effect(11);                                   /* 1A88A */
    clock->play(&speech_state.block[0]);                     /* 1A890 */
    uint16_t start=clock->ticks();                           /* 1A894 */
    do clock->poll(); while (voice_block_playing());          /* 1A898 */
    uint32_t step=(uint32_t)(uint16_t)(clock->ticks()-start)*0x800; /* 1A8A3 */
    ui.cue_ticks=(uint16_t)(step>>16);                       /* 2882 */
    ui.cue_fraction=(uint16_t)step;                          /* 2884 */
    calibrated=step;
}

/* 1ABA3. */
int is_voice_active(void)
{
    return speech_state.stream!=0;
}

/* 1A9A1. Port: the recording is never the DBBA archive handle. */
void close_voice_stream(void)
{
    uint16_t handle=speech_state.stream;
    speech_state.stream=0;
    if (handle) {
        free(speech_state.recording);
        speech_state.recording=NULL;
        speech_state.recording_size=0;
    }
}

/* 1A93F, reading the retained recording at DBC0 for 2000h bytes, the
   last block one byte past DBC4. */
static void read_voice_block(VoiceBlock *block,uint8_t *data)
{
    SpeechState *s=&speech_state;
    uint32_t count=VOICE_READ, prior=s->remaining;
    s->remaining-=count;                                    /* 1A956 */
    if (prior<count) count=prior+1;                        /* 1A961 */
    uint32_t left=s->position<s->recording_size ? s->recording_size-s->position : 0;
    if (count>left) count=left;
    if (count) memcpy(data,s->recording+s->position,count);  /* 1A968 */
    block->length=(uint16_t)count;
    s->position+=count;
    s->resident=VOICE_STREAMED;                             /* 1A97A */
    block->state=1;
    uint8_t tag=s->sequence;
    if (tag<0x3f) tag=++s->sequence;
    block->tag=tag;
    if (s->remaining&0x80000000u) {                         /* 1A995 */
        block->tag|=0x80;
        close_voice_stream();
    }
}

/* 1A9B9. Refill the first free header past its 6-byte block head. */
void refill_voice_buffer(void)
{
    if (!is_voice_active()) return;
    VoiceBlock *block=&speech_state.block[0];
    if (speech_state.block[0].state) {                      /* 1A9C1 */
        if (speech_state.block[1].state) return;
        block=&speech_state.block[1];
    }
    read_voice_block(block,speech_state.buffer+block->offset+VOICE_HEADER);
    driver->queue(block);                                   /* 1A9E2 */
}

/* 1A9E7: ZF while the device plays a block (state 3). */
int voice_block_playing(void)
{
    return speech_state.block[0].state==3 || speech_state.block[1].state==3;
}

/* 1AC14. */
void stop_digital_output(void)
{
    remove_timed_callback(0xab92);
    close_voice_stream();
    driver->stop();                                         /* 1AC24 */
}

/* 1AC30. */
void release_sound_loop(void)
{
    driver->release();
}

/* 1ABE9. Read resource AEh plus the effect number over the buffer and
   queue it past its 1Ah-byte VOC header as the last block. Returns the
   carry of 1AC06's subtraction. */
int load_sound_effect(uint8_t id)
{
    SpeechState *s=&speech_state;
    s->block[0].offset=0;
    unsigned index=0xaeu+id;
    s->resident=id;                                          /* 1AC00 */
    s->loaded_resource=index;                                /* F0B9 */
    size_t size=0;
    uint8_t *data=index<210 ? load_resource(index,&size) : NULL;
    if (data && s->buffer) memcpy(s->buffer,data,size<VOICE_BUFFER ? size : VOICE_BUFFER);
    free(data);
    s->block[0].offset=0x1a;
    s->block[0].length=(uint16_t)(size-0x1a);                /* 1AC09 */
    s->block[0].state=1, s->block[0].tag=0x81;               /* 1AC0D */
    return size<0x1a;
}

/* 1ABDB. Carry (0 here) without music or a voice device; otherwise close
   the stream and fall into 1ABE9. */
int preload_sound_effect(uint8_t id)
{
    if (!check_music_enabled()) return 0;                    /* 1ABDE */
    if (!mixer_has_voice()) return 0;                        /* 1ABE4 */
    close_voice_stream();                                    /* 1ABE6 */
    return !load_sound_effect(id);
}

/* 1AB15. Dialogue (DC2B) and the device gate even a stop. */
void play_sound_effect(uint8_t id)
{
    if (test_voice_active() || !mixer_has_voice()) return;
    if (id!=speech_state.resident) {
        stop_digital_output();                               /* 1AB29 */
        if (!id) return;
        load_sound_effect(id);
    }
    driver->play(&speech_state.block[0]);                    /* 1AB3C */
}

/* 1AE54. F0F6 carves 4E20h bytes from the arena at 39B7:39B9, whose
   offset is always 0. */
void allocate_digital_buffer(void)
{
    if (!mixer_has_voice()) return;
    speech_state.block[0].offset=0;                         /* 1F0FA */
    if (!speech_state.buffer) speech_state.buffer=digital_buffer;
}

/* 1E7A2 clears 3813 when the arena is short. */
void release_digital_buffer(void)
{
    speech_state.buffer=NULL;
}

/* 1AB92, the 0AB92h timed callback. */
void update_special_voice(void)
{
    refill_voice_buffer();
    if (is_voice_active()) return;
    restore_music_volume();                                  /* 1AB9A */
    remove_timed_callback(0xab92);
}

/* 1A553 play_voice_test. Port: open_voice replaces 1A8BC's name for
   line 4 of speaker 5 and 1A83F's open, which may fail. */
void play_voice_preview(void (*open_voice)(void))
{
    if (!mixer_has_voice()) return;
    if (open_voice) open_voice();
    lower_music_for_speech();                                /* 1A564 */
    begin_film_voice();                                      /* 1A567 DC2B */
    driver->play(&speech_state.block[0]);                    /* 1A56F */
    wait_special_voice();                                    /* 1A573 */
}

/* 1A90B open_voice_stream: clear the headers, open the 3821 stream and
   read the first block at 3811 (1A93D). Port: the 3821 stream is the
   retained recording at the rate the WinMM driver opens. */
int open_voice_stream(const uint8_t *data,size_t length,unsigned rate)
{
    SpeechState *s=&speech_state;
    s->block[0].offset=0;                                    /* 1A90E */
    s->block[0].state=s->block[0].tag=0;
    s->block[1].state=s->block[1].tag=0;
    s->sequence=0;
    s->voc=0;
    if (!data || !length || length>0x7fffffffu || !rate || !s->buffer) return 0; /* 1A91F */
    uint8_t *copy=malloc(length);
    if (!copy) return 0;
    memcpy(copy,data,length);
    s->recording=copy;
    s->recording_size=(uint32_t)length;
    s->rate=rate;
    s->stream=1;                                             /* 1A921 */
    s->remaining=(uint32_t)length-1;                         /* 1A925 */
    s->position=0;                                           /* 1A933 */
    read_voice_block(&s->block[0],s->buffer);                /* 1A93D */
    return 1;
}

/* 1A84A..1A879 on a retained recording: stop, open the 3821 stream
   (1A90B) and queue the second block (1A9B9).
   Port: the recording has no VOC header for 1A853 to skip. */
int speech_open_recording(const uint8_t *pcm,size_t length,unsigned rate)
{
    stop_digital_output();                                   /* 1A84A */
    if (!open_voice_stream(pcm,length,rate)) return 0;       /* 1A84D */
    refill_voice_buffer();                                   /* 1A879 */
    return 1;
}

/* Port: open, then 3991, as 1A87E and 1AB86 do. */
int speech_play_recording(const uint8_t *pcm,size_t length,unsigned rate)
{
    if (!speech_open_recording(pcm,length,rate)) return 0;
    driver->play(&speech_state.block[0]);
    return 1;
}

int speech_finished(void)
{
    if (is_voice_active()) return 0;
    if (speech_state.resident!=VOICE_STREAMED) return 1;
    return speech_state.block[0].state!=1 && speech_state.block[1].state!=1;
}

/* 1E76A. Load and open the digital driver (index 7 plus the high nibble
   of 2944), retrying with the PC speaker one when the arena is short,
   then the music driver (2 plus the low nibble) the same way. */
void init_sound_drivers(const SoundPlatform *p)
{
    for (;;) {
        p->load(0,(launch_options.drivers>>4)+7u);             /* 1E773 */
        unsigned bits=p->open(0,launch_options.sound[0]);      /* 1E779 */
        mixer_devices(bits&255,bits>>8);
        set_speech_volume();                                   /* 1E789 */
        allocate_digital_buffer();
        if (p->memory()) break;                                /* 1E792 */
        if (!(launch_options.drivers&0xf0)) { p->fatal(); return; }
        launch_options.drivers&=0x0f;                          /* 1E79E */
        release_digital_buffer();
        mixer_devices(0,0);
        p->release(0);
        sound_driver_message=0x3624;
    }
    calibrate_speech_ticks();                                /* 1E7C2 */
    for (;;) {
        p->load(1,(launch_options.drivers&15)+2u);             /* 1E7CF */
        unsigned bits=p->open(1,launch_options.music_port);    /* 1E7DB */
        mixer_devices(mixer_device_bits(0)|(bits&255),mixer_device_bits(1)|bits>>8);
        set_music_volume();                                    /* 1E7E8 */
        allocate_music_buffer();
        if (p->memory()) break;
        if (!(launch_options.drivers&0x0f)) { p->fatal(); return; }
        launch_options.drivers&=0xf0;                          /* 1E7FC */
        release_music_buffer();
        mixer_devices(mixer_device_bits(0),0);
        p->release(1);
        sound_driver_message=0x364b;
    }
    if (!mixer_has_music()) return;                            /* 1E818 */
    refresh_archive_entries();
    ui.audio_flags&=0xef;
}

#ifndef DUNE_SPEECH_H
#define DUNE_SPEECH_H
#include <stddef.h>
#include <stdint.h>

/* DS:3811 and DS:3819, the digital driver's two block headers. The far
   pointer at +0 is an offset in the 3813 buffer here; +4 holds the byte
   count, +6 the state (0 free, 1 queued, 3 the last block played) and
   +7 the tag (the stream sequence, 80h on the last block). */
typedef struct {
    uint16_t offset;
    uint16_t length;
    volatile uint8_t state;
    volatile uint8_t tag;
} VoiceBlock;

enum { VOICE_BUFFER=0x4e20, VOICE_READ=0x2000, VOICE_SECOND=0x2800,
       VOICE_HEADER=6, VOICE_STREAMED=0xff };

/* The digital side of DS: 3811..3823, DBC0 and DBC4 and 376A. */
typedef struct {
    VoiceBlock block[2];  /* 3811, 3819 */
    uint8_t *buffer;      /* 3813 and 381B: 1AE54's 4E20h allocation */
    uint16_t stream;      /* 3821: the open recording's handle */
    uint8_t sequence;     /* 3823 */
    uint32_t position;    /* DBC0 */
    uint32_t remaining;   /* DBC4: bytes left minus one */
    uint8_t resident;     /* 376A: the effect in the buffer, FFh speech */
    /* Port: the recording behind 3821 is the decoded mono PCM, with its
       rate in place of the VOC block header the DOS driver parses. */
    uint8_t *recording;
    uint32_t recording_size;
    unsigned rate;
    /* Port: 1AB75 left the first block at a VOC sound block for the
       driver to parse. */
    uint8_t voc;
    unsigned loaded_resource; /* Port: the SI of 1ABE9's F0B9 */
} SpeechState;
extern SpeechState speech_state;

/* The far entries of the loaded digital driver (DNSBP, DNSDB, DNPCS2). */
typedef struct {
    void (*play)(VoiceBlock *block);              /* 3991 */
    void (*stop)(void);                           /* 3995 */
    void (*release)(void);                        /* 3999 */
    void (*queue)(VoiceBlock *block);             /* 39A1 */
    void (*volume)(uint8_t level,uint8_t pan);    /* 39A5 */
} SpeechDriver;
/* NULL selects the port's model of the device, which plays a streamed
   block at 22050 Hz on speech_device_ticks and ignores the effects. */
void speech_set_driver(const SpeechDriver *driver);
const SpeechDriver *speech_driver(void);
void speech_device_ticks(unsigned ticks);

/* Port: the device clock of 1A87E. play is 3991 for the FREQ.HSQ block
   at 1A890, ticks reads CE7Ah (1A894, 1A89D) and poll runs the 200 Hz
   interrupts and the driver's completion between two 1A898 reads. NULL
   selects the port's model of the device: a WinMM queue's latency is not
   DNSBP's. */
typedef struct {
    void (*play)(VoiceBlock *block);
    uint16_t (*ticks)(void);
    void (*poll)(void);
} SpeechClock;
void speech_set_clock(const SpeechClock *clock);
void calibrate_speech_ticks(void);
/* Port: the step the last 1A87E measured, 0 before one. */
uint32_t calibrated_speech_step(void);

int is_voice_active(void);
void close_voice_stream(void);
void refill_voice_buffer(void);
int voice_block_playing(void);
void stop_digital_output(void);
void release_sound_loop(void);
int load_sound_effect(uint8_t id);
int preload_sound_effect(uint8_t id);
void play_sound_effect(uint8_t id);
void allocate_digital_buffer(void);
void release_digital_buffer(void);
void update_special_voice(void);
void play_voice_preview(void (*open_voice)(void));
/* 1A90B open_voice_stream on a retained recording. */
int open_voice_stream(const uint8_t *data,size_t length,unsigned rate);
/* Port: open decoded PCM as the 3821 stream (1A90B), then start it. */
int speech_open_recording(const uint8_t *pcm,size_t length,unsigned rate);
int speech_play_recording(const uint8_t *pcm,size_t length,unsigned rate);
/* Port: both blocks drained after the stream closed. */
int speech_finished(void);

/* 1E76A's loader hooks: E57B loads a driver resource, the entries
   3989/396D open it and return the device bits, E851 tests the arena
   (nonzero: enough), the arena drops a driver at 39B9 and F131 exits
   with the message at 3CBC. */
typedef struct {
    void (*load)(int music,unsigned index);
    unsigned (*open)(int music,uint16_t port);
    int (*memory)(void);
    void (*release)(int music);
    void (*fatal)(void);
} SoundPlatform;
extern uint16_t sound_driver_message; /* 3CBC */
void init_sound_drivers(const SoundPlatform *platform);
#endif

/* Direct calls for check_soundcall.py: the game's side of the digital
   driver (speech.c: 1ABA3, 1AC30, 1AC14, 1AE54, 1A9B9, 1AB92, 1AB15,
   1ABDB, 1ABE9, 1A553) and the driver loader 1E76A, on constructed block headers
   3811/3819, streams 3821, effects 376A, devices DBC8 and arenas 39B9.
   check_soundcall.py points the far entries 396D..39A5 at recording
   stubs and serves the 3821 stream from the probe's recording through
   INT 21h; the recorders below log the same records from the C drivers.
   The records follow check_simcall.py's protocol. */
#include "sim_state.h"
#include "archive.h"
#include "init.h"
#include "mixer.h"
#include "music.h"
#include "play.h"
#include "portrait.h"
#include "speech.h"
#include "timegame.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 8, CASES = 15, PER_EPISODE = 13,
       /* DS:F606 the size F0B9 returns, F608 its SI, F60E the log size and
          F610 the log: per call {entry, 0, word, word}. F6E0/F6E2 the
          device bits 396D/3989 return, F6E8 the 1A898 polls until the
          1A87E block ends,
          F6F8 the size of the stream at STREAM_FILE, F6FC whether F1FB
          finds the 37DA name and F6FD set for no 1A8BC record. */
       LOG = 0x2f60e, LOG_SIZE = 2 + 6 * 16, STREAM_FILE = 0x90000, SEGMENT = 0x8000,
       RECORDING = 0x5000, HANDLE = 5, ARENA = 0x1010 };

/* Log entries: the far entry index j of 396D+4j, then E57B, F131,
   1A8BC and 1A83F. */
enum { MUSIC_OPEN = 0, MUSIC_FADE = 4, MUSIC_VOLUME = 6, SPEECH_OPEN = 7, PLAY = 9,
       STOP = 10, RELEASE = 11, QUEUE = 13, SPEECH_VOLUME = 14, LOAD = 15, FATAL = 16,
       NAME = 17, OPEN = 18 };

static uint8_t log_bytes[LOG_SIZE];

static void record(unsigned k, unsigned w2, unsigned w4)
{
    unsigned n = log_bytes[0] | log_bytes[1] << 8;
    if (n + 6 > LOG_SIZE - 2)
        exit(1);
    uint8_t *r = log_bytes + 2 + n;
    r[0] = (uint8_t)k, r[1] = 0;
    r[2] = (uint8_t)w2, r[3] = (uint8_t)(w2 >> 8);
    r[4] = (uint8_t)w4, r[5] = (uint8_t)(w4 >> 8);
    n += 6;
    log_bytes[0] = (uint8_t)n, log_bytes[1] = (uint8_t)(n >> 8);
}

static unsigned header(const VoiceBlock *block)
{
    return block == &speech_state.block[1] ? 0x3819 : 0x3811;
}
static void record_play(VoiceBlock *block) { record(PLAY, header(block), 0); }
static void record_stop(void) { record(STOP, 0, 0); }
static void record_release(void) { record(RELEASE, 0, 0); }
static void record_queue(VoiceBlock *block) { record(QUEUE, header(block), 0); }
static void record_speech_volume(uint8_t level, uint8_t pan)
{
    record(SPEECH_VOLUME, (unsigned)(level | pan << 8), 0);
}
static const SpeechDriver speech_recorder = { record_play, record_stop, record_release,
                                              record_queue, record_speech_volume };
/* 1A87E's device as check_soundcall.py scripts it: 3991 records the play,
   the block is in state 3 from 1A894, and each 1A898 poll advances CE7Ah
   until the clock_polls-th clears both block states. */
static uint16_t clock_now, clock_left, clock_polls;
static void clock_play(VoiceBlock *block)
{
    record_play(block);
    block->state = 3;
    clock_left = clock_polls;
}
static uint16_t clock_ticks(void) { return clock_now; }
static void clock_poll(void)
{
    if (!clock_left)
        return;
    ++clock_now;
    if (!--clock_left)
        speech_state.block[0].state = speech_state.block[1].state = 0;
}
static const SpeechClock clock_script = { clock_play, clock_ticks, clock_poll };

/* Only 397D and 3985 are reached from these routines. */
static uint8_t music_start(const uint8_t *song, size_t size, uint8_t once)
{
    (void)song, (void)size, (void)once;
    record(1, 0, 0);
    return 0;
}
static uint8_t music_idle(void) { record(2, 0, 0); return 0; }
static uint8_t music_fade(uint16_t duration, uint8_t level, uint8_t pan)
{
    record(MUSIC_FADE, duration, (unsigned)(level | pan << 8));
    return 0;
}
static uint8_t music_poll(uint16_t *bar, uint16_t *left)
{
    (void)bar, (void)left;
    record(5, 0, 0);
    return 0;
}
static void music_volume(uint8_t level, uint8_t pan)
{
    record(MUSIC_VOLUME, (unsigned)(level | pan << 8), 0);
}
static const MusicDriver music_recorder = { music_start, music_idle, music_idle,
                                            music_fade, music_poll, music_volume };

/* 1E76A's loader. E57B loads the driver at the arena (the stub points its
   entries at segment 1000h), E851 compares 39B9 plus 2F13h with CE68,
   1AE54 and 1AE3F carve 4E2h and 9C4h paragraphs, and a short arena drops
   39B9 back to the driver segment plus 10h. */
static uint16_t arena, top, voice_segment, music_segment;
static int music_stage, music_carved;
static unsigned open_bits[2];
static void platform_load(int music, unsigned index)
{
    music_stage = music;
    record(LOAD, index, music ? 0x396f : 0x398b);
}
static unsigned platform_open(int music, uint16_t port)
{
    record(music ? MUSIC_OPEN : SPEECH_OPEN, port, 0);
    return open_bits[music != 0];
}
static int platform_memory(void)
{
    if (!music_stage && speech_state.buffer) {
        voice_segment = arena;
        arena += 0x4e2;
    } else if (music_stage && mixer_has_music()) {
        music_segment = arena, music_carved = 1;
        arena += 0x9c4;
    }
    return (uint16_t)(arena + 0x2f13) < top;
}
static void platform_release(int music)
{
    arena = ARENA;
    if (music)
        music_carved = 0;
}
static void platform_fatal(void) { record(FATAL, 0, 0); }
static const SoundPlatform platform = { platform_load, platform_open, platform_memory,
                                        platform_release, platform_fatal };

/* 1A553's 1A8BC names line 4 of speaker 5 and 1A83F opens it. */
static void record_open_voice(void)
{
    record(NAME, 4, 5);
    record(OPEN, 0, 0);
}

static uint8_t file[RECORDING];
static uint32_t file_size;
static uint16_t devices, image_segment[2] = { SEGMENT, SEGMENT };
static uint8_t voice;
static uint16_t effect_size[36];

static uint16_t random_devices(void)
{
    static const uint8_t device[] = { 0, 1, 5, 9, 13 };
    unsigned speech = rnd(6) ? device[1 + rnd(4)] : 0, music = rnd(5) ? 1 + 4 * rnd(4) : 0;
    return (uint16_t)(speech | music << 8);
}

static void set_devices(uint16_t bits)
{
    devices = bits;
    mixer_devices(bits & 255, bits >> 8);
}

/* The 3811..3823 image with the probe's buffer segments, or those
   1AE54 and 1E76A set. */
static void voice_image(uint8_t out[19])
{
    const SpeechState *s = &speech_state;
    for (unsigned b = 0; b < 2; ++b) {
        uint8_t *p = out + 8 * b;
        const VoiceBlock *v = &s->block[b];
        p[0] = (uint8_t)v->offset, p[1] = (uint8_t)(v->offset >> 8);
        uint16_t segment = image_segment[b];
        p[2] = (uint8_t)segment, p[3] = (uint8_t)(segment >> 8);
        p[4] = (uint8_t)v->length, p[5] = (uint8_t)(v->length >> 8);
        p[6] = v->state, p[7] = v->tag;
    }
    out[16] = (uint8_t)s->stream, out[17] = (uint8_t)(s->stream >> 8);
    out[18] = s->sequence;
}

static void stream_image(uint8_t out[8])
{
    memcpy(out, &speech_state.position, 4);
    memcpy(out + 4, &speech_state.remaining, 4);
}

/* Up to NARRATED PZ lines that exist, for 1AB4F and 1AB45. */
enum { NARRATED = 64, NARRATION = 0xf000 };
static uint16_t narrated[NARRATED];
static unsigned narrated_count;

static void find_narration(void)
{
    for (unsigned id = 0; id < 0x400 && narrated_count < NARRATED; ++id) {
        char name[24];
        snprintf(name, sizeof name, "PZ\\PZ%03XI.VOC", id);
        size_t n = 0;
        uint8_t *voc = archive_voice(name, &n);
        if (voc && n && n <= NARRATION)
            narrated[narrated_count++] = (uint16_t)id;
        free(voc);
    }
}

/* A constructed digital state: devices, faders, the dialogue flag, both
   block headers, the stream with its recording and position, and the
   0AB92h timed callback. */
static void construct(void)
{
    SpeechState *s = &speech_state;
    set_devices(random_devices());
    for (unsigned i = 0; i < 3; ++i) {
        ui.volume[i].level = (uint8_t)(rnd(4) ? rnd(256) : rnd(6));
        ui.pan[i].level = (uint8_t)rnd(256);
    }
    if (rnd(5) == 0)
        begin_film_voice();
    else
        clear_voice_active();
    voice = (uint8_t)test_voice_active();
    if (!s->buffer)
        s->buffer = malloc(VOICE_BUFFER);
    free(s->recording);
    s->recording = NULL, s->recording_size = 0;
    file_size = 1 + rnd(rnd(3) ? RECORDING : 64);
    for (unsigned i = 0; i < file_size; ++i)
        file[i] = (uint8_t)rnd(256);
    s->stream = rnd(4) ? HANDLE : 0;
    if (s->stream) {
        s->recording = malloc(file_size);
        memcpy(s->recording, file, file_size);
        s->recording_size = file_size;
    }
    s->position = rnd(file_size + 1);
    s->remaining = rnd(4) ? file_size - s->position - 1 : rnd(0x8000);
    if (s->position == file_size && s->remaining == 0xffffffffu)
        s->remaining = 0;
    static const uint8_t states[] = { 0, 1, 3 };
    for (unsigned b = 0; b < 2; ++b) {
        VoiceBlock *v = &s->block[b];
        v->offset = (uint16_t)(b ? VOICE_SECOND : rnd(2) ? 0 : 0x1a);
        v->length = (uint16_t)rnd(65536);
        v->state = states[rnd(3)];
        v->tag = (uint8_t)rnd(256);
    }
    s->sequence = (uint8_t)(rnd(4) ? rnd(0x40) : 0x3f + rnd(3));
    s->resident = (uint8_t)(rnd(3) ? VOICE_STREAMED : rnd(3) ? rnd(36) : rnd(256));
    s->loaded_resource = 0;
    remove_timed_callback(0xab92);
    if (rnd(2))
        add_timed_callback((uint16_t)(1 + rnd(4)), 0xab92, update_special_voice);
    memset(log_bytes, 0, sizeof log_bytes);
}

static uint8_t image[19], stream[8], resident, faders[sizeof ui.volume + sizeof ui.pan];

static void call_with(uint32_t entry, unsigned ax, unsigned extra, const Reg *more)
{
    static const uint8_t zero[LOG_SIZE] = { 0 };
    voice_image(image);
    stream_image(stream);
    resident = speech_state.resident;
    memcpy(faders, ui.volume, sizeof ui.volume);
    memcpy(faders + sizeof ui.volume, ui.pan, sizeof ui.pan);
    Reg regs[28] = { { AX, (uint16_t)ax, 0 },
        { DATA, sizeof image, 0, image, 0x23811 },
        { DATA, sizeof stream, 0, stream, 0x2dbc0 },
        { DATA, 1, 0, &resident, 0x2376a },
        { DATA, 1, 0, &voice, 0x2dc2b },
        { DATA, sizeof faders, 0, faders, 0x2288e },
        { MEM, devices, 0xdbc8 }, { MEM, 0, 0xdbba },
        { MEM, 0, 0xf608 }, { MEM, 0, 0xf6fc },
        { DATA, LOG_SIZE, 0, zero, LOG } };
    memcpy(regs + 11, more, extra * sizeof *more);
    begin(entry, 11 + extra, regs);
}

static void finish(unsigned extra, const Reg *more)
{
    voice_image(image);
    stream_image(stream);
    resident = speech_state.resident;
    voice = (uint8_t)test_voice_active();
    Reg checks[20] = {
        { DATA, sizeof image, 0, image, 0x23811 },
        { DATA, sizeof stream, 0, stream, 0x2dbc0 },
        { DATA, 1, 0, &resident, 0x2376a },
        { DATA, 1, 0, &voice, 0x2dc2b },
        { DATA, LOG_SIZE, 0, log_bytes, LOG } };
    memcpy(checks + 5, more, extra * sizeof *more);
    end(5 + extra, checks);
}

/* 1A9B9 and 1AB92: the stream file at STREAM_FILE and the block 1A93F fills,
   cleared beforehand on both sides. */
static void refill_case(uint32_t entry)
{
    static const uint8_t zero[VOICE_READ] = { 0 };
    SpeechState *s = &speech_state;
    unsigned b = s->block[0].state ? 1 : 0;
    unsigned target = s->block[b].offset + VOICE_HEADER;
    memset(s->buffer + target, 0, VOICE_READ);
    uint8_t size[4];
    memcpy(size, &file_size, 4);
    call_with(entry, 0, 3, (Reg[]){ { DATA, (uint16_t)file_size, 0, file, STREAM_FILE },
        { DATA, 4, 0, size, 0x2f6f8 },
        { DATA, VOICE_READ, 0, zero, (uint32_t)(SEGMENT << 4) + target } });
    if (entry == 0x1a9b9)
        refill_voice_buffer();
    else
        update_special_voice();
    finish(1, (Reg[]){ { DATA, VOICE_READ, 0, s->buffer + target, (uint32_t)(SEGMENT << 4) + target } });
}

/* 1AE54 carves 4E20h bytes at 39B7:39B9 for 3811 on a voice device. */
static void buffer_case(void)
{
    uint16_t a0 = (uint16_t)(ARENA + rnd(0x800));
    release_digital_buffer();
    call_with(0x1ae54, 0, 3, (Reg[]){ { MEM, 0, 0x39b7 }, { MEM, a0, 0x39b9 },
        { MEM, 0xf000, 0xce68 } });
    allocate_digital_buffer();
    int carved = speech_state.buffer != NULL;
    image_segment[0] = carved ? a0 : SEGMENT;
    finish(1, (Reg[]){ { MEM, (uint16_t)(a0 + (carved ? 0x4e2 : 0)), 0x39b9 } });
    image_segment[0] = SEGMENT;
    if (!speech_state.buffer)
        speech_state.buffer = malloc(VOICE_BUFFER);
}

/* 1AB15 with an effect number: F0B9 returns the size at F606 and records
   its SI at F608. */
static void effect_case(void)
{
    unsigned id = rnd(4) ? rnd(36) : rnd(3) ? speech_state.resident : rnd(256);
    uint16_t size = id < 36 ? effect_size[id] : 0;
    call_with(0x1ab15, id, 1, (Reg[]){ { MEM, size, 0xf606 } });
    play_sound_effect((uint8_t)id);
    finish(1, (Reg[]){ { MEM, (uint16_t)speech_state.loaded_resource, 0xf608 } });
}

/* 1ABE9 directly and 1ABDB with 2943 bit 4 random: the 3811 block, 376A,
   F0B9's SI and the carry (1AC06's borrow, or 1ABDB's refusal). */
static void load_case(uint32_t entry)
{
    unsigned id = rnd(4) ? rnd(36) : rnd(256);
    uint16_t size = id < 36 ? effect_size[id] : 0;
    if (entry == 0x1abdb && rnd(3) == 0)
        ui.audio_flags ^= 16;
    uint8_t flags = ui.audio_flags;
    call_with(entry, id, 2, (Reg[]){ { MEM, size, 0xf606 }, { DATA, 1, 0, &flags, 0x22943 } });
    int carry = entry == 0x1abe9 ? load_sound_effect((uint8_t)id) : !preload_sound_effect((uint8_t)id);
    finish(2, (Reg[]){ { MEM, (uint16_t)speech_state.loaded_resource, 0xf608 },
        { CF, (uint16_t)carry, 1 } });
}

/* 1E76A on a released arena: the driver requests at 2944, the ports
   39B5/39B3, CE68 and the device bits both opens return. */
static void loader_case(void)
{
    LaunchOptions saved = launch_options;
    uint16_t message = (uint16_t)rnd(65536);
    release_digital_buffer();
    release_music_buffer();
    launch_options.drivers = (uint8_t)(rnd(3) ? rnd(256) : rnd(16) << 4 * rnd(2));
    launch_options.sound[0] = (uint16_t)rnd(65536);
    launch_options.music_port = (uint16_t)rnd(65536);
    open_bits[0] = random_devices(), open_bits[1] = random_devices();
    arena = (uint16_t)(ARENA + rnd(0x800));
    top = (uint16_t)(0x2800 + rnd(0x3800));
    voice_segment = music_segment = 0;
    music_stage = music_carved = 0;
    sound_driver_message = message;
    ui.cue_ticks = (uint16_t)rnd(65536), ui.cue_fraction = (uint16_t)rnd(65536);
    uint8_t drivers = launch_options.drivers, flags = ui.audio_flags;
    uint16_t a0 = arena;
    image_segment[0] = image_segment[1] = 0;
    clock_polls = (uint16_t)(1 + rnd(64));
    call_with(0x1e76a, 0, 15, (Reg[]){ { MEM, 0, 0xdbb6 }, { MEM, 0, 0xdbb8 }, { DATA, 1, 0, &drivers, 0x22944 },
        { DATA, 1, 0, &flags, 0x22943 },
        { MEM, launch_options.sound[0], 0x39b5 }, { MEM, launch_options.music_port, 0x39b3 },
        { MEM, (uint16_t)open_bits[1], 0xf6e0 }, { MEM, (uint16_t)open_bits[0], 0xf6e2 },
        { MEM, clock_polls, 0xf6e8 }, { MEM, effect_size[11], 0xf606 },
        { MEM, ui.cue_ticks, 0x2882 }, { MEM, ui.cue_fraction, 0x2884 },
        { MEM, message, 0x3cbc }, { MEM, top, 0xce68 }, { MEM, a0, 0x39b9 } });
    init_sound_drivers(&platform);
    uint16_t segment = speech_state.buffer ? voice_segment : 0;
    image_segment[0] = segment, image_segment[1] = music_stage ? segment : 0;
    memcpy(faders, ui.volume, sizeof ui.volume);
    memcpy(faders + sizeof ui.volume, ui.pan, sizeof ui.pan);
    finish(10, (Reg[]){ { DATA, 1, 0, &launch_options.drivers, 0x22944 },
        { DATA, 1, 0, &ui.audio_flags, 0x22943 },
        { MEM, (uint16_t)(mixer_device_bits(0) | mixer_device_bits(1) << 8), 0xdbc8 },
        { MEM, ui.cue_ticks, 0x2882 }, { MEM, ui.cue_fraction, 0x2884 },
        { MEM, sound_driver_message, 0x3cbc }, { MEM, arena, 0x39b9 },
        { MEM, music_carved ? music_segment : 0, 0xdbb8 }, { MEM, 0, 0xdbb6 },
        { DATA, sizeof faders, 0, faders, 0x2288e } });
    image_segment[0] = image_segment[1] = SEGMENT;
    launch_options = saved;
    if (!speech_state.buffer)
        speech_state.buffer = malloc(VOICE_BUFFER);
}

/* 1AB4F and 1AB45 on a PZ line or a missing one: the real 1A90B,
   1A93F, 1A9B9 and DA25 run and F1FB opens the line from STREAM_FILE. The first two blocks of the buffer and the
   faders 1ADE0 lowers are compared; DS:F6FD quiets the 1A8BC record. */
static void narrator_case(uint32_t entry)
{
    enum { SPAN = VOICE_SECOND + VOICE_HEADER + VOICE_READ };
    static uint8_t zero[SPAN], voc[NARRATION];
    unsigned id = rnd(5) ? narrated[rnd(narrated_count)] : 0x3f0 + rnd(16);
    char name[24];
    snprintf(name, sizeof name, "PZ\\PZ%03XI.VOC", id);
    size_t n = 0;
    uint8_t *data = archive_voice(name, &n);
    uint8_t found = data && n && n <= NARRATION;
    uint32_t size = found ? (uint32_t)n : 1;
    memset(voc, 0, sizeof voc);
    if (found)
        memcpy(voc, data, n);
    free(data);
    memset(speech_state.buffer, 0, SPAN);
    uint8_t bytes[4];
    memcpy(bytes, &size, 4);
    session.phrase_mode = (uint8_t)rnd(2);
    call_with(entry, id, 4, (Reg[]){ { DATA, (uint16_t)size, 0, voc, STREAM_FILE },
        { DATA, 4, 0, bytes, 0x2f6f8 }, { MEM, (uint16_t)(found | 0x100), 0xf6fc },
        { DATA, SPAN, 0, zero, (uint32_t)SEGMENT << 4 } });
    if (entry == 0x1ab4f)
        narrator_voice(id);
    else
        special_voice(id);
    memcpy(faders, ui.volume, sizeof ui.volume);
    memcpy(faders + sizeof ui.volume, ui.pan, sizeof ui.pan);
    finish(2, (Reg[]){ { DATA, SPAN, 0, speech_state.buffer, (uint32_t)SEGMENT << 4 },
        { DATA, sizeof faders, 0, faders, 0x2288e } });
}

/* 1A87E: FREQ.HSQ (F0B9 returns its size) plays for the scripted polls. */
static void calibrate_case(void)
{
    clock_polls = (uint16_t)(1 + rnd(rnd(4) ? 64 : 2000));
    ui.cue_ticks = (uint16_t)rnd(65536), ui.cue_fraction = (uint16_t)rnd(65536);
    call_with(0x1a87e, 0, 4, (Reg[]){ { MEM, clock_polls, 0xf6e8 },
        { MEM, effect_size[11], 0xf606 },
        { MEM, ui.cue_ticks, 0x2882 }, { MEM, ui.cue_fraction, 0x2884 } });
    calibrate_speech_ticks();
    finish(3, (Reg[]){ { MEM, ui.cue_ticks, 0x2882 }, { MEM, ui.cue_fraction, 0x2884 },
        { MEM, (uint16_t)speech_state.loaded_resource, 0xf608 } });
}

static void sound_case(unsigned k)
{
    Interface saved = ui;
    construct();
    speech_set_driver(&speech_recorder);
    music_set_driver(&music_recorder);
    switch (k) {
    case 0:
        call_with(0x1aba3, 0, 0, NULL);
        finish(1, (Reg[]){ { ZF, (uint16_t)!is_voice_active(), 1 } });
        break;
    case 1: call_with(0x1ac30, 0, 0, NULL); release_sound_loop(); finish(0, NULL); break;
    case 2: call_with(0x1ac14, 0, 0, NULL); stop_digital_output(); finish(0, NULL); break;
    case 3: buffer_case(); break;
    case 4: refill_case(0x1a9b9); break;
    case 5: refill_case(0x1ab92); break;
    case 6: effect_case(); break;
    case 7: loader_case(); break;
    case 9: narrator_case(0x1ab4f); break;
    case 10: narrator_case(0x1ab45); break;
    case 12: calibrate_case(); break;
    case 13: load_case(0x1abe9); break;
    case 14: load_case(0x1abdb); break;
    case 11:
        call_with(0x1a9e7, 0, 0, NULL);
        finish(1, (Reg[]){ { ZF, (uint16_t)voice_block_playing(), 1 } });
        break;
    default: /* 1A553 up to its 1ABA9 tail jump: wait_special_voice
                returns at once without PlayWaits. */
        call_with(0x1a553, 0, 0, NULL);
        play_voice_preview(record_open_voice);
        finish(0, NULL);
    }
    speech_set_driver(NULL);
    music_set_driver(NULL);
    ui = saved;
    clear_voice_active();
    remove_timed_callback(0xab92);
    mixer_devices(MIXER_DEVICE | MIXER_GAIN | MIXER_PAN, MIXER_DEVICE | MIXER_GAIN | MIXER_PAN);
}

int main(void)
{
    if (!sim_begin())
        return 1;
    size_t n = 0;
    uint8_t *regions = archive_load("MAP2.HSQ", &n);
    if (!regions || n != MAP_SIZE)
        return 1;
    put_word(MAP_SIZE);
    put(regions, MAP_SIZE);
    free(regions);
    for (unsigned id = 0; id < 36; ++id) {
        size_t size = 0;
        free(load_resource(0xae + id, &size));
        effect_size[id] = (uint16_t)size;
    }
    find_narration();
    if (!narrated_count)
        return 1;
    speech_set_clock(&clock_script);
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        time_advance(1 + rnd(24));
        for (unsigned k = 0; k < PER_EPISODE * CASES; ++k)
            sound_case(k % CASES);
    }
    putchar(0);
    release_digital_buffer();
    music_close();
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

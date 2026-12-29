/* Direct calls for check_musiccall.py: the game's side of the music driver
   (1ACE6..1AEC6, 1DE0C, 1EFBA) on constructed DBCA..DBD3, playlist, mode,
   device and voice states. check_musiccall.py points the far entries
   3971..3985 at recording stubs; the recorder below logs the same records
   from music.c's MusicDriver calls. The records follow check_simcall.py's
   protocol. */
#include "sim_state.h"
#include "mixer.h"
#include "music.h"
#include "play.h"
#include "portrait.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 24, PLAYLIST = 0x37fa,
       /* DS:F600+k the status entry k returns, F608 the SI of F0B9,
          F60A/F60C the bar and ticks 3981 returns, F60E the log size and
          F610 the log: per call {k, AL, word, word}. */
       RESULTS = 0x2f600, LOG = 0x2f60e, LOG_SIZE = 2 + 6 * 10 };

static uint8_t results[14];
static uint8_t log_bytes[LOG_SIZE];

static void record(unsigned k, unsigned al, unsigned w2, unsigned w4)
{
    unsigned n = log_bytes[0] | log_bytes[1] << 8;
    if (n + 6 > LOG_SIZE - 2)
        exit(1);
    uint8_t *r = log_bytes + 2 + n;
    r[0] = (uint8_t)k, r[1] = (uint8_t)al;
    r[2] = (uint8_t)w2, r[3] = (uint8_t)(w2 >> 8);
    r[4] = (uint8_t)w4, r[5] = (uint8_t)(w4 >> 8);
    n += 6;
    log_bytes[0] = (uint8_t)n, log_bytes[1] = (uint8_t)(n >> 8);
}

/* DBB6 holds 3000:0000, so the start entry sees SI 0. */
static uint8_t record_start(const uint8_t *song, size_t size, uint8_t once)
{
    (void)song, (void)size;
    record(0, once, 0, 0);
    return results[0];
}
static uint8_t record_stop(void) { record(1, 0, 0, 0); return results[1]; }
static uint8_t record_finish(void) { record(2, 0, 0, 0); return results[2]; }
static uint8_t record_fade(uint16_t duration, uint8_t level, uint8_t pan)
{
    record(3, 0, duration, (unsigned)(level | pan << 8));
    return results[3];
}
static uint8_t record_tick(uint16_t *bar, uint16_t *left)
{
    record(4, 0, 0, 0);
    *bar = (uint16_t)(results[10] | results[11] << 8);
    *left = (uint16_t)(results[12] | results[13] << 8);
    return results[4];
}
static void record_volume(uint8_t level, uint8_t pan) { record(5, 0, (unsigned)(level | pan << 8), 0); }
static const MusicDriver recorder = { record_start, record_stop, record_finish,
                                      record_fade, record_tick, record_volume };

static uint8_t random_status(void)
{
    static const uint8_t status[] = { 0, 0x80, 0xc0, 0x40, 0x81 };
    return rnd(4) ? status[rnd(sizeof status)] : (uint8_t)rnd(256);
}

static uint8_t voice, globe, mode_byte, flags_byte, opening_byte;
static uint8_t playlist[10];
static uint16_t devices;

/* A constructed music state: the driver fields, the playlist with its FFh
   end, the mode, the devices, mute, the opening and a voice. */
static void construct(void)
{
    static const uint8_t device[] = { 0, 1, 5, 13 };
    unsigned speech = device[rnd(sizeof device)], music = rnd(5) ? 1 + 4 * rnd(4) : 0;
    mixer_devices(speech, music);
    devices = (uint16_t)(speech | music << 8);
    music_state.resident = (uint8_t)rnd(11);
    music_state.playing = (uint8_t)(rnd(3) ? rnd(11) : music_state.resident);
    music_state.pending = (uint8_t)(rnd(4) ? rnd(11) : 0);
    music_state.status = random_status();
    music_state.bar = (uint16_t)rnd(rnd(2) ? 64 : 65536);
    music_state.left = (uint16_t)rnd(rnd(4) ? 97 : 65536);
    music_state.gap = (uint16_t)(rnd(3) ? 0 : rnd(65536));
    uint8_t ids[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    for (unsigned i = 8; i; --i) {
        unsigned j = rnd(i + 1);
        uint8_t t = ids[i];
        ids[i] = ids[j], ids[j] = t;
    }
    unsigned end = rnd(3) ? 9 : 1 + rnd(9);
    for (unsigned i = 0; i < 10; ++i)
        ui.playlist[i] = i < end ? ids[i] : 0xff;
    music_state.next = (uint16_t)(PLAYLIST + rnd(end + 1));
    ui.music_mode = (uint8_t)rnd(4);
    ui.audio_flags = (uint8_t)(rnd(256) & (rnd(3) ? 0xef : 0xff));
    ui.opening = (uint8_t)(rnd(4) ? 0 : 1);
    runtime.ticks = (uint16_t)rnd(65536);
    if (rnd(4) == 0) {
        uint16_t gap = (uint16_t)(runtime.ticks - 190 - rnd(20));
        music_state.gap = gap ? gap : 1;
    }
    runtime.globe = (uint8_t)(rnd(8) ? 0 : 1);
    if (rnd(5) == 0)
        begin_film_voice();
    else
        clear_voice_active();
    voice = (uint8_t)test_voice_active();
    globe = runtime.globe;
    mode_byte = ui.music_mode, flags_byte = ui.audio_flags, opening_byte = ui.opening;
    memcpy(playlist, ui.playlist, sizeof playlist);
    for (unsigned k = 0; k < 6; ++k)
        results[k] = random_status();
    for (unsigned k = 6; k < sizeof results; ++k)
        results[k] = (uint8_t)rnd(256);
    results[8] = results[9] = 0;
    memset(log_bytes, 0, sizeof log_bytes);
    music_loaded_resource = 0;
}

static void call_with(uint32_t entry, unsigned ax, unsigned bx, unsigned extra, const Reg *more)
{
    static const uint8_t zero[LOG_SIZE] = { 0 };
    Reg regs[21] = { { AX, (uint16_t)ax, 0 }, { BX, (uint16_t)bx, 0 },
        { DATA, 10, 0, (const uint8_t *)&music_state, 0x2dbca },
        { MEM, music_state.next, 0x380e },
        { DATA, 10, 0, playlist, 0x237fa },
        { DATA, 1, 0, &mode_byte, 0x23810 },
        { DATA, 1, 0, &flags_byte, 0x22943 },
        { DATA, 1, 0, &opening_byte, 0x2227d },
        { DATA, 1, 0, &voice, 0x2dc2b },
        { DATA, 1, 0, &globe, 0x2dd03 },
        { MEM, devices, 0xdbc8 },
        { MEM, (uint16_t)runtime.ticks, 0xce7a },
        { MEM, 0, 0xdbb6 }, { MEM, 0x3000, 0xdbb8 }, { MEM, 0x4000, 0xce68 },
        { MEM, 0x0101, 0xcee8 },
        { DATA, sizeof results, 0, results, RESULTS },
        { DATA, LOG_SIZE, 0, zero, LOG } };
    memcpy(regs + 18, more, extra * sizeof *more);
    begin(entry, 18 + extra, regs);
}

static void call(uint32_t entry, unsigned ax, unsigned bx)
{
    call_with(entry, ax, bx, 0, NULL);
}

/* 1DE0C's simulated IRQ: check_musiccall.py's stub for its call of 1DD63
   puts a make code in CEE8 on pass F6F2, and after a pass without a skip
   moves CE7A, DBCE and DBD0 and counts the tick at F6F0. */
static unsigned cue_limit, cue_passes;
static void cue_tick(void)
{
    ++cue_passes;
    ++runtime.ticks;
    ++music_state.bar;
    music_state.left = (uint16_t)(music_state.left - 5);
    if (cue_passes == cue_limit)
        runtime.scan_code = 0x39;
}
static int cue_no_press(void) { return 0; }
static const PlayWaits cue_waits = { .tick = cue_tick, .skip_input = cue_no_press };

static void finish(unsigned extra, const Reg *more)
{
    Reg checks[12] = {
        { DATA, 10, 0, (const uint8_t *)&music_state, 0x2dbca },
        { MEM, music_state.next, 0x380e },
        { DATA, 10, 0, ui.playlist, 0x237fa },
        { DATA, 1, 0, &ui.music_mode, 0x23810 },
        { DATA, 1, 0, &ui.audio_flags, 0x22943 },
        { MEM, (uint16_t)music_loaded_resource, 0xf608 },
        { DATA, LOG_SIZE, 0, log_bytes, LOG } };
    memcpy(checks + 7, more, extra * sizeof *more);
    end(7 + extra, checks);
}

static const uint32_t entries[] = { 0x1ace6, 0x1ad43, 0x1ad50, 0x1ad57, 0x1ad5e, 0x1ad95,
                                    0x1adbe, 0x1ae04, 0x1ae62, 0x1aeb7, 0x1aec6, 0x1efba,
                                    0x1de0c, 0x1ae3f };
enum { ENTRIES = sizeof entries / sizeof entries[0] };

/* 1AE3F requests 40000 bytes for DBB6 from the arena (F0F6, which here
   records CX at F608) only with a music device and no buffer yet. */
static void buffer_case(void)
{
    int held = rnd(2);
    if (held) {
        mixer_devices(0, MIXER_DEVICE);
        held = allocate_music_buffer();
    } else
        music_close();
    construct();
    begin(0x1ae3f, 4, (Reg[]){ { MEM, devices, 0xdbc8 }, { MEM, 0, 0xdbb6 },
        { MEM, held ? 0x3000 : 0, 0xdbb8 }, { MEM, 0, 0xf608 } });
    int requested = !held && mixer_has_music();
    allocate_music_buffer();
    end(1, (Reg[]){ { MEM, requested ? 40000 : 0, 0xf608 } });
}

static void music_case(unsigned k)
{
    Interface saved = ui;
    unsigned saved_ticks = runtime.ticks;
    uint8_t saved_globe = runtime.globe;
    if (entries[k] == 0x1ae3f)
        buffer_case();
    else
        construct();
    music_set_driver(&recorder);
    unsigned id = rnd(3) ? 1 + rnd(10) : rnd(2) ? music_state.resident : music_state.playing;
    switch (entries[k]) {
    case 0x1ace6: call(0x1ace6, 0, 0); poll_music(); finish(0, NULL); break;
    case 0x1ad43: call(0x1ad43, 0, 0); play_pending_music(); finish(0, NULL); break;
    case 0x1ad50: call(0x1ad50, 0, 0); play_credits_music(); finish(0, NULL); break;
    case 0x1ad57: call(0x1ad57, 0, 0); play_logo_music(); finish(0, NULL); break;
    case 0x1ad5e: call(0x1ad5e, 0, 0); select_scene_music(MUSIC_GAME); finish(0, NULL); break;
    case 0x1ad95: call(0x1ad95, id, 0); play_music((uint8_t)id); finish(0, NULL); break;
    case 0x1adbe: call(0x1adbe, 0, 0); music_fade_out(); finish(0, NULL); break;
    case 0x1ae04: call(0x1ae04, 0, 0); poll_pending_music(); finish(0, NULL); break;
    case 0x1ae62: call(0x1ae62, id, 0); load_music_resource((uint8_t)id); finish(0, NULL); break;
    case 0x1aeb7: call(0x1aeb7, 0, 0); music_stop(); finish(0, NULL); break;
    case 0x1aec6: {
        call(0x1aec6, 0, 0);
        int enabled = check_music_enabled();
        finish(1, (Reg[]){ { CF, (uint16_t)!enabled, 1 } });
        break;
    }
    case 0x1efba: call(0x1efba, 0, 0); music_irq(); finish(0, NULL); break;
    case 0x1ae3f: break;
    default: { /* 1DE0C, the whole wait: an idle driver returns at once;
                  otherwise 1DD63 and the simulated tick run until the
                  cursor of 1DE20 reaches the cue or pass F6F2 skips. */
        int cursor = music_cursor();
        cue_limit = 1 + rnd(6);
        cue_passes = 0;
        unsigned bx = cursor < 0 || rnd(4) == 0 ? rnd(65536) :
            (uint16_t)(cursor + (int)rnd(16 * cue_limit + 32) - 16);
        runtime.callbacks.count = 0;
        runtime.scan_code = 1, runtime.escape_key = 1;
        /* 2942: bit 6 set skips 1DD72's pointer test and bit 7 clear the
           joystick at 1DD89, so 1DD63 sees no press, as cue_no_press. */
        static const uint8_t no_pointer = 0x40;
        call_with(0x1de0c, 0, bx, 3, (Reg[]){ { MEM, 0, 0xf6f0 }, { MEM, (uint16_t)cue_limit, 0xf6f2 },
            { DATA, 1, 0, &no_pointer, 0x22942 } });
        play_set_waits(&cue_waits);
        int skip = wait_for_music_cue((uint16_t)bx);
        play_set_waits(NULL);
        finish(4, (Reg[]){ { CF, (uint16_t)skip, 1 },
            { MEM, (uint16_t)(runtime.escape_key << 8 | runtime.scan_code), 0xcee8 },
            { MEM, (uint16_t)cue_passes, 0xf6f0 }, { MEM, (uint16_t)runtime.ticks, 0xce7a } });
    }
    }
    music_set_driver(NULL);
    ui = saved;
    runtime.ticks = saved_ticks;
    runtime.globe = saved_globe;
    clear_voice_active();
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
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        time_advance(1 + rnd(24));
        for (unsigned k = 0; k < 8 * ENTRIES; ++k)
            music_case(k % ENTRIES);
    }
    putchar(0);
    music_close();
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

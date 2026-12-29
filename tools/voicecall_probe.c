/* Direct calls for check_voicecall.py: the dialogue voice streams of
   portrait.c. 1A6CC prepare_actor_voice (with 1A8BC, 1A7A5, 19123 and
   1A83F, the real 1A90B, 1A93F and 1A9B9 underneath), its FFFFh
   obituary form, which flips the immediate at CS:1A6D3, 1A75C, the
   1A7C2 timed callback (with 1A9E7, 1A789 chaining the DC30h place name
   and 1A814/1A82E), 1A789 itself, 1A7A5 and 1A553 up to its 1ABA9 tail
   jump. check_voicecall.py serves the 37DA name from DUNE.DAT at F1FB
   and the 3821 stream through INT 21h, points the far entries 396D+4j
   at recording stubs and returns from 19DE3, the mouth draw: the probe's
   47C4h is FFFFh or past the faces, so the C draws nothing either. The
   records follow check_simcall.py's protocol.

   The probe includes portrait.c for its statics, as talk_probe does. */
#include "sim_state.h"
#include "../src/portrait.c"
#include "music.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 12, ROUNDS = 200, SEGMENT = 0x8000, LOG = 0x2f60e,
       LOG_SIZE = 2 + 6 * 24, MENU_WORD = 0xf6f0,
       SPAN = VOICE_SECOND + VOICE_HEADER + VOICE_READ };

/* Log entries: the far entry index j of 396D+4j. */
enum { MUSIC_FADE = 4, PLAY = 9, STOP = 10, RELEASE = 11, QUEUE = 13, SPEECH_VOLUME = 14 };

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

static unsigned header(const VoiceBlock *b)
{
    return b == &speech_state.block[1] ? 0x3819 : 0x3811;
}
static void record_play(VoiceBlock *b) { record(PLAY, header(b), 0); }
static void record_stop(void) { record(STOP, 0, 0); }
static void record_release(void) { record(RELEASE, 0, 0); }
static void record_queue(VoiceBlock *b) { record(QUEUE, header(b), 0); }
static void record_speech_volume(uint8_t level, uint8_t pan)
{
    record(SPEECH_VOLUME, (unsigned)(level | pan << 8), 0);
}
static const SpeechDriver speech_recorder = { record_play, record_stop, record_release,
                                              record_queue, record_speech_volume };

static uint8_t music_start(const uint8_t *song, size_t n, uint8_t once)
{
    (void)song, (void)n, (void)once;
    record(1, 0, 0);
    return 0;
}
static uint8_t music_idle(void) { record(2, 0, 0); return 0; }
static uint8_t music_fade(uint16_t duration, uint8_t level, uint8_t pan)
{
    record(MUSIC_FADE, duration, (unsigned)(level | pan << 8));
    return 0;
}
static uint8_t music_poll(uint16_t *bar, uint16_t *remain)
{
    (void)bar, (void)remain;
    record(5, 0, 0);
    return 0;
}
static void music_volume(uint8_t level, uint8_t pan)
{
    record(6, (unsigned)(level | pan << 8), 0);
}
static const MusicDriver music_recorder = { music_start, music_idle, music_idle,
                                            music_fade, music_poll, music_volume };

static uint16_t devices;

static void set_devices(void)
{
    static const uint8_t device[] = { 1, 5, 9, 13 };
    unsigned speech = rnd(8) ? device[rnd(4)] : 0, music = rnd(5) ? 1 + 4 * rnd(4) : 0;
    devices = (uint16_t)(speech | music << 8);
    mixer_devices(devices & 255, devices >> 8);
}

/* The 3811..3823 image with the buffer at SEGMENT. */
static void voice_image(uint8_t out[19])
{
    const SpeechState *s = &speech_state;
    for (unsigned b = 0; b < 2; ++b) {
        uint8_t *p = out + 8 * b;
        const VoiceBlock *v = &s->block[b];
        p[0] = (uint8_t)v->offset, p[1] = (uint8_t)(v->offset >> 8);
        p[2] = SEGMENT & 255, p[3] = SEGMENT >> 8;
        p[4] = (uint8_t)v->length, p[5] = (uint8_t)(v->length >> 8);
        p[6] = v->state, p[7] = v->tag;
    }
    out[16] = (uint8_t)s->stream, out[17] = (uint8_t)(s->stream >> 8);
    out[18] = s->sequence;
}

static uint8_t image[19], stream[8], faders[sizeof ui.volume + sizeof ui.pan];
static uint8_t name[sizeof voice_file], voice[sizeof line_voice], resident, high;
static uint16_t bases[17];

static void capture(void)
{
    voice_image(image);
    memcpy(stream, &speech_state.position, 4);
    memcpy(stream + 4, &speech_state.remaining, 4);
    resident = speech_state.resident;
    memcpy(faders, ui.volume, sizeof ui.volume);
    memcpy(faders + sizeof ui.volume, ui.pan, sizeof ui.pan);
    memcpy(name, dialogue_voice_name(), sizeof name);
    memcpy(voice, &line_voice, sizeof voice);
    high = obituary_voice_high;
    /* 19173 stores the appearance at 47D0h, a static here. */
    session.reserved_47ca[6] = (uint8_t)appearance;
}

static void call_with(uint32_t entry, unsigned ax, unsigned bx)
{
    static const uint8_t zero[LOG_SIZE] = { 0 };
    capture();
    for (unsigned i = 0; i < 15; ++i)
        bases[i] = (uint16_t)dialogue_voice_base(i);
    bases[15] = 0;
    bases[16] = (uint16_t)dialogue_narrator_voice_base();
    Reg regs[] = { { AX, (uint16_t)ax, 0 }, { BX, (uint16_t)bx, 0 },
        { DATA, sizeof image, 0, image, 0x23811 },
        { DATA, sizeof stream, 0, stream, 0x2dbc0 },
        { DATA, 1, 0, &resident, 0x2376a },
        { DATA, sizeof voice, 0, voice, 0x2dc26 },
        { DATA, sizeof name, 0, name, 0x237da },
        { DATA, sizeof faders, 0, faders, 0x2288e },
        { DATA, sizeof bases, 0, (const uint8_t *)bases, 0x2d7f4 },
        { DATA, 1, 0, &high, 0x1a6d3 },
        { DATA, 1, 0, &ui.opening, 0x2227d },
        { DATA, SPAN, 0, speech_state.buffer, (uint32_t)SEGMENT << 4 },
        { MEM, devices, 0xdbc8 }, { MEM, 0, 0xdbba },
        { MEM, (uint16_t)runtime.ticks, 0xce7a },
        { MEM, ui.cue_ticks, 0x2882 }, { MEM, ui.cue_fraction, 0x2884 },
        { MEM, ui.portrait_id, 0x22a6 },
        { MEM, ui.conversation_menu[0].text, 0x1f80 },
        { MEM, MENU_WORD, 0x21da }, { MEM, get_active_menu_table(), MENU_WORD },
        { DATA, LOG_SIZE, 0, zero, LOG } };
    begin(entry, sizeof regs / sizeof *regs, regs);
}

static void finish(int carry, unsigned cf)
{
    capture();
    Reg checks[] = {
        { DATA, sizeof image, 0, image, 0x23811 },
        { DATA, sizeof stream, 0, stream, 0x2dbc0 },
        { DATA, 1, 0, &resident, 0x2376a },
        { DATA, sizeof voice, 0, voice, 0x2dc26 },
        { DATA, sizeof name, 0, name, 0x237da },
        { DATA, sizeof faders, 0, faders, 0x2288e },
        { DATA, 1, 0, &high, 0x1a6d3 },
        { DATA, SPAN, 0, speech_state.buffer, (uint32_t)SEGMENT << 4 },
        { MEM, ui.conversation_menu[0].text, 0x1f80 },
        { DATA, LOG_SIZE, 0, log_bytes, LOG },
        { CF, (uint16_t)cf, 1 } };
    end(sizeof checks / sizeof *checks - !carry, checks);
    memset(log_bytes, 0, sizeof log_bytes);
}

/* A speaker 19123 resolves from records that exist: the faces, the
   merchant at a site, the Fremen and chief troops and Paul. */
static unsigned random_speaker(void)
{
    for (;;) {
        unsigned speaker = rnd(4) ? rnd(17) : 0x11 + rnd(0xef);
        if (speaker == 13) {
            const Site *site = site_at(world.location);
            if (!site || site->region / 2u > 5)
                continue;
        } else if (speaker == 14) {
            const Troop *t = troop_at(session.fremen);
            if (!t || !t->id)
                continue;
        } else if ((speaker == 15 || speaker == 16) && world.stage != 200) {
            const Troop *t = session.chief_slot < 8 ? troop_at(session.chiefs[session.chief_slot]) : NULL;
            if (!t || !t->id)
                continue;
        }
        return speaker;
    }
}

/* The recordings of banks PA..PO in DUNE.DAT: the line with its suffix
   letter as the section nibble. */
enum { LINES = 1024 };
static uint16_t lines[15][LINES];
static unsigned line_count[15];

static void find_lines(void)
{
    for (int i = 0; i < archive_count(); ++i) {
        const char *s = archive_name(i);
        unsigned bank = (unsigned)(s[1] - 'A'), id;
        char place, suffix = 0;
        if (s[0] != 'P' || bank >= 15 || s[2] != '\\' || s[3] != 'P' ||
            sscanf(s + 5, "%3x%c%c", &id, &place, &suffix) < 2 || line_count[bank] == LINES)
            continue;
        unsigned section = suffix >= 'B' && suffix <= 'P' ? (unsigned)(suffix - 'A') : 0;
        lines[bank][line_count[bank]++] = (uint16_t)(id | section << 12);
    }
}

/* The phrase word 1A6CC rebases to a line of the bank, mostly one that
   exists, with the section nibble and bits 10 and 11 that 1A6EE drops. */
static unsigned random_phrase(unsigned speaker)
{
    unsigned bank = speaker < 14 ? speaker : 14;
    unsigned id = rnd(bank == 14 ? 0x300 : 0x40), section = rnd(3) ? 0 : rnd(4);
    if (line_count[bank] && rnd(4)) {
        unsigned line = lines[bank][rnd(line_count[bank])];
        id = line & 0xfff, section = line >> 12;
        session.phrase_mode = 0;
    }
    if (bank == 14 && rnd(8) == 0)
        id = 0x2c + rnd(2);
    unsigned ax = id;
    if (session.shared_voice)
        ax = id + dialogue_narrator_voice_base() - 0x3e7;
    else if (!ui.opening)
        ax = id + dialogue_voice_base(bank);
    ax &= 0x3ff;
    ax |= section << 12 | rnd(4) << 10;
    return ax;
}

static void randomize(void)
{
    static const uint8_t contacts[] = { 0, 1, 0x80, 0xff }, modes[] = { 0x80, 0, 0x40 };
    set_devices();
    for (unsigned i = 0; i < 3; ++i) {
        ui.volume[i].level = (uint8_t)(rnd(4) ? rnd(256) : rnd(6));
        ui.pan[i].level = (uint8_t)rnd(256);
    }
    world.contact_mode = contacts[rnd(4)];
    world.room = (uint8_t)(rnd(2) ? 1 : rnd(8));
    world.mode = modes[rnd(3)];
    session.phrase_mode = (uint8_t)rnd(2);
    session.shared_voice = (uint8_t)(rnd(4) == 0);
    session.speaker = 0xffff;
    ui.opening = (uint8_t)(rnd(4) == 0);
    ui.conversation_menu[0].text = rnd(2) ? 0x90 : 0x9f;
    ui.cue_ticks = (uint16_t)(1 + rnd(6)), ui.cue_fraction = (uint16_t)rnd(65536);
    ui.portrait_id = (uint16_t)rnd(17);
    face_speaker = 0xfffe;
    voice_page = NULL;
    report_inset = 0;
    if (rnd(3) == 0) {
        line_voice.started = (uint8_t)rnd(2);
        line_voice.cue = 0;
    }
    line_voice.place = 0;
    if (rnd(3) == 0)
        add_timed_callback(0, TIMED_DIALOGUE_VOICE, update_dialogue_voice);
}

/* A place name for 1A789, mostly a PO line, other than the captive's
   2Ch and 2Dh, which would reload the speaker sheet. */
static unsigned random_place(void)
{
    unsigned place;
    do place = line_count[14] && rnd(4) ? lines[14][rnd(line_count[14])] & 0x3ff : 1 + rnd(0x300);
    while (!place || (place & 0xfe) == 0x2c);
    return place;
}

/* The device as it drains: blocks the driver finished go back to 0,
   the one playing is in state 3. */
static void drain(void)
{
    for (unsigned b = 0; b < 2; ++b) {
        VoiceBlock *v = &speech_state.block[b];
        unsigned r = rnd(4);
        if (r == 0)
            v->state = 0;
        else if (r == 1 && v->state == 1)
            v->state = 3;
    }
}

static void round_case(void)
{
    randomize();
    if (get_active_menu_table() == MENU_CONVERSATION)
        return;
    unsigned kind = rnd(10);
    int opened;
    /* 1A79C sets only BL: 1A70A indexes the bases with the BH that
       1A7A5 left, which 1ADED loads with the music pan 28AEh. The C
       takes BH as 0, so rounds that chain a place name set that pan
       to 0. */
    int chain = rnd(3) == 0;
    if (chain)
        ui.pan[1].level = 0;
    if (kind == 8) {
        /* 1A553 up to 1ABA9: 1A8BC and 1A83F name and open line 4 of
           speaker 5. */
        call_with(0x1a553, 0, 0);
        play_voice_preview(open_voice_test_line);
        finish(0, 0);
        clear_voice_active();
        return;
    }
    if (kind == 9) {
        line_voice.place = (uint16_t)(chain ? random_place() : 0);
        call_with(0x1a789, 0, 0);
        finish_or_chain_voice();
        finish(0, 0);
        opened = test_voice_active();
    } else {
        unsigned speaker = kind == 7 ? 0xffff : random_speaker();
        unsigned ax = kind == 7 ? rnd(65536) : random_phrase(speaker);
        if (kind == 7 && rnd(2)) {
            /* 19EFD for the obituary: 47C4h FFFFh skips 19F1C (compared
               by check_speech.py) and 1A75C's 19197 sheet reload. Half
               the calls enter at 19EF1 with AL the shared flag, which
               19EFD copies to 47DDh and 19EF7 clears from 47DCh. */
            session.speaker = (uint16_t)speaker;
            session.phrase = (uint16_t)ax;
            session.replay_shared_voice = (uint8_t)rnd(2);
            if (rnd(2)) {
                unsigned shared = rnd(2);
                call_with(0x19ef1, shared, 0);
                opened = replay_dialogue_voice(shared, speaker, ax, ui.portrait_id);
            } else {
                call_with(0x19efd, 0, 0);
                opened = start_dialogue_voice(speaker, ax, ui.portrait_id);
            }
            finish(0, 0);
            if (!opened)
                session.speaker = 0xffff;
        } else {
            call_with(0x1a6cc, ax, speaker);
            opened = prepare_actor_voice(speaker, ax, ui.portrait_id);
            finish(1, (unsigned)opened);
            if (!opened || session.speaker != 0xffff) {
                session.speaker = 0xffff;
                return;
            }
            call_with(0x1a75c, 0, 0);
            begin_dialogue_voice();
            finish(0, 0);
        }
    }
    for (unsigned step = 0; opened && step < 8 && test_voice_active(); ++step) {
        runtime.ticks += rnd(4) ? rnd(24) : rnd(400);
        if (rnd(3) == 0)
            drain();
        if (chain && rnd(3) == 0)
            line_voice.place = (uint16_t)random_place();
        call_with(0x1a7c2, 0, 0);
        update_dialogue_voice();
        finish(0, 0);
    }
    if (rnd(3) == 0) {
        call_with(0x1a7a5, 0, 0);
        stop_dialogue_voice();
        finish(0, 0);
    }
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
    find_lines();
    speech_state.buffer = calloc(1, VOICE_BUFFER);
    if (!speech_state.buffer)
        return 1;
    speech_set_driver(&speech_recorder);
    music_set_driver(&music_recorder);
    for (unsigned e = 0; e < CALL_EPISODES; ++e) {
        if (!sim_episode(e))
            return 1;
        time_advance(1 + rnd(24));
        for (unsigned k = 0; k < ROUNDS; ++k)
            round_case();
        remove_timed_callback(TIMED_DIALOGUE_VOICE);
        close_voice_stream();
        clear_voice_active();
    }
    putchar(0);
    speech_set_driver(NULL);
    music_set_driver(NULL);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

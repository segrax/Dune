#include "music.h"
#include "fm.h"
#include "archive.h"
#include "init.h"
#include "mixer.h"
#include "portrait.h"
#include "state.h"

#include <stdlib.h>
#include <string.h>

enum { STREAMS = 9, TICKS_PER_BAR = 96, TIMER_MS = 5, PLAYLIST = 0x37fa };

MusicState music_state={.next=PLAYLIST};
unsigned music_loaded_resource;

static MusicOutput midi_output;
static int fm, speaking;
static const MusicDriver *override;

/* ---- DNMID, the General MIDI driver behind 3971..3985 ----
   Comments give its file offsets. It supports nine independent event
   streams; the CD's M32 resources each put all channels into the first. */
typedef struct {
    size_t next;
    uint16_t delay;
} Stream;

static struct {
    const uint8_t *song;
    size_t size;
    Stream stream[STREAMS], saved[STREAMS];  /* 0042, positions at 0054 */
    size_t start[STREAMS];                   /* 0066 */
    unsigned count;                          /* 0040 */
    uint16_t phase, bar, left, repeats;      /* 001D, 001F, 0021, 0023 */
    uint8_t status, once;                    /* 0039, 003A */
    MixerFade gain;                          /* 003D current, 003E target, 003B pattern */
    uint8_t level;                           /* 003F: the gain 012B sets */
    uint8_t volume[16];                      /* 009C: CC7 per channel */
} midi={.gain={0xe6,0xe6,0},.level=0xe6,.volume={[9]=0x4d}};

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

static void midi_send(uint32_t message)
{
    if (midi_output) midi_output(message);
}

/* 042F. Release the ten channels and recenter pitch bend. */
static void midi_silence(void)
{
    for (unsigned i=0; i<10; ++i) {
        midi_send(0x7bb0+i);
        midi_send(0x4000e0+i);
    }
}

/* 00E1. */
static uint8_t midi_stop(void)
{
    midi_silence();
    return midi.status=0;
}

/* 039B. Delta times are most-significant group first. */
static int midi_read_delay(Stream *s)
{
    unsigned delta=0;
    for (int i=0; i<4 && s->next<midi.size; ++i) {
        unsigned b=midi.song[s->next++];
        delta = delta*128+(b&127);
        if (!(b&128)) {
            s->delay = (uint16_t)(delta>65535 ? 65535 : delta);
            return s->next<midi.size;
        }
    }
    return 0;
}

/* 01E0. Every stream starts again, one tick after its first delay. */
static int midi_seed(void)
{
    midi.bar=1;
    midi.left=TICKS_PER_BAR;
    for (unsigned i=0; i<STREAMS; ++i) {
        Stream *s=&midi.stream[i];
        s->next=midi.start[i];
        s->delay=0xffff;
        if (midi.start[i]) {
            if (!midi_read_delay(s)) return 0;
            ++s->delay;
        }
    }
    return 1;
}

/* 01AE. Port: reject offsets inside the header. */
static int midi_load(void)
{
    midi.count=0;
    for (unsigned i=0; i<STREAMS; ++i) {
        unsigned offset=word(midi.song+2+i*2);
        if (offset && offset<50) return 0;
        midi.start[i]=offset ? offset+2 : 0;
        if (offset) ++midi.count;
    }
    memset(midi.volume,0x60,STREAMS);
    return midi_seed();
}

/* 02C7. A repeat restores both the event offsets and the remaining
   delay on each stream, including sustained notes. */
static void midi_repeat(void)
{
    const uint8_t *h=midi.song;
    if (!midi.repeats) {
        if (word(h+44)==midi.bar && midi.left==TICKS_PER_BAR) {
            memcpy(midi.saved,midi.stream,sizeof midi.saved);
            midi.repeats=(uint16_t)(word(h+48)-1);
        }
    } else if (word(h+46)==midi.bar) {
        --midi.repeats;
        memcpy(midi.stream,midi.saved,sizeof midi.stream);
        midi.bar=(uint16_t)word(h+44);
    }
}

/* 035D. Stream zero ends the pass: the last pass stops the driver,
   otherwise the song starts again on the same tick. */
static int midi_end(unsigned i)
{
    Stream *s=&midi.stream[i];
    s->delay=0xffff;
    --s->next;
    if (i) return 1;
    if (!--midi.once) {
        for (unsigned j=0; j<STREAMS; ++j) midi.stream[j].delay=0xffff;
        midi_stop();
        return 1;
    }
    if (midi.once&0x80) ++midi.once;
    if (!midi_seed()) return 0;
    midi_repeat();
    --s->delay;
    return 1;
}

/* 0289 and the handlers at 0129. Port: reject malformed events. */
static int midi_event(unsigned i)
{
    Stream *s=&midi.stream[i];
    if (s->next>=midi.size) return 0;
    unsigned status=midi.song[s->next++];
    if (status==255) return midi_end(i);
    if (status<128 || status>=240 || s->next>=midi.size) return 0;
    unsigned a=midi.song[s->next++], b=0;
    if ((status&0xe0)!=0xc0) {
        if (s->next>=midi.size) return 0;
        b=midi.song[s->next++];
    }
    if (a>=128 || b>=128 || !midi_read_delay(s)) return 0;
    if ((status&0xf0)==0xb0 && a==7) {
        midi.volume[status&15]=(uint8_t)b;
        b=b*midi.gain.current/256;
    }
    midi_send(status | (a<<8) | (b<<16));
    return 1;
}

/* 026F. */
static int midi_advance(void)
{
    midi.phase=(uint16_t)(midi.phase+word(midi.song+50));
    midi_repeat();
    for (unsigned i=0; i<midi.count; ++i) {
        Stream *s=&midi.stream[i];
        if (--s->delay || !s->next) continue;
        while (!s->delay)
            if (!midi_event(i)) return 0;
    }
    if (!--midi.left) {
        midi.left=TICKS_PER_BAR;
        ++midi.bar;
    }
    return 1;
}

/* 0150. Once is 1 for a single pass, 0 to loop. Port: reject a song
   whose header does not describe the resource. */
static uint8_t midi_start(const uint8_t *song,size_t size,uint8_t once)
{
    midi.once=once;
    midi.song=song;
    midi.size=size;
    if (!song || size<54 || word(song)!=size || !word(song+2) ||
        word(song+50)<256 || word(song+50)>0x7fff) {
        midi.song=NULL;
        return midi.status=0;
    }
    midi_silence();
    if (!midi_load()) return midi_stop();
    midi.gain.current=midi.gain.target=midi.level;
    midi.phase=0;
    midi.repeats=0;
    if (!midi_advance()) return midi_stop();
    return midi.status=0x80;
}

/* 013B. The song ends after its current pass. */
static uint8_t midi_finish(void)
{
    midi.once=1;
    return midi.status;
}

/* 00EE. The MIDI driver has no balance. */
static uint8_t midi_fade(uint16_t duration,uint8_t level,uint8_t pan)
{
    (void)pan;
    mixer_fade(&midi.gain,level,duration);
    if (midi.status&0x80) midi.status|=0x40;
    return midi.status;
}

/* 012B. */
static void midi_volume(uint8_t level,uint8_t pan)
{
    (void)pan;
    midi.level=level;
    midi.gain.target=level;
    midi.gain.pattern=0xffff;
}

/* 03D7. Each step rescales the ten channel volumes. A fade to silence
   ends the song without releasing its notes. */
static void midi_fade_step(void)
{
    if (midi.gain.current==midi.gain.target) {
        midi.gain.pattern=1;
        midi.status&=0xbf;
        return;
    }
    mixer_step_level(&midi.gain);
    for (unsigned i=0; i<10; ++i)
        midi_send(0x7b0+i+((uint32_t)(midi.volume[i]*midi.gain.current>>8)<<16));
    if (!midi.gain.current) midi.status=0;
}

/* 020F. The 8.8 accumulator underflows after one more tick than its
   integer part. */
static uint8_t midi_tick(uint16_t *bar,uint16_t *left)
{
    if (midi.status&0x80) {
        midi.phase=(uint16_t)(midi.phase-256);
        if ((midi.phase&0x8000) && !midi_advance()) midi_stop();
        if (mixer_fade_due(&midi.gain)) midi_fade_step();
    }
    *bar=midi.bar;
    *left=midi.left;
    return midi.status;
}

static const MusicDriver dnmid={midi_start,midi_stop,midi_finish,midi_fade,midi_tick,midi_volume};

const MusicDriver *music_driver(void)
{
    return override ? override : fm ? &dnadp : &dnmid;
}

/* Port: the MIDI sink for songs that 1AD50 and friends start. */
void music_set_output(MusicOutput output)
{
    midi_output=output;
}

void music_set_driver(const MusicDriver *driver)
{
    override=driver;
}

/* ---- The game's side: DS:DBB6 and DBCA..DBD3 ---- */

/* 1AE3F. DBB6 holds the same allocation until the driver is closed. */
static uint8_t *music_buffer;
static size_t resident_size;

int allocate_music_buffer(void)
{
    if (!mixer_has_music()) return 0;
    if (!music_buffer) music_buffer=malloc(40000);
    return music_buffer!=NULL;
}

/* 1E802 clears DBB8 when the arena is short. */
void release_music_buffer(void)
{
    free(music_buffer);
    music_buffer=NULL;
    resident_size=0;
}

/* 1AEC6. The mute flag is independent of device presence. */
int check_music_enabled(void)
{
    return !(ui.audio_flags&16) && mixer_has_music();
}

/* 1AEB7. Clear DBCB and stop the driver, preserving DBCA. */
void music_stop(void)
{
    music_state.playing=0;
    music_state.status=music_driver()->stop();            /* 3975 */
}

void music_close(void)
{
    music_stop();
    free(music_buffer);
    music_buffer=NULL;
    resident_size=0;
    music_state.resident=0;
}

/* Port: the window picks the driver, as the setup program does. */
void music_use_fm(int enabled)
{
    music_stop();
    fm=enabled;
    music_state.resident=0;
}

/* Port stand-in for 1A754 and 1A7BF, which duck the music around a
   voice (1ADE0) and restore it once the voice closes (1ADED). */
void music_speech(int active)
{
    if (!active==!speaking) return;
    speaking=active;
    if (active) lower_music_for_speech();
    else restore_music_volume();
}

/* Port: whether a voice plays (the window's music_speech). */
int music_speech_active(void)
{
    return speaking;
}

/* 1AE6E. The driver chooses the filename extension. Track IDs
   index the same resource directory as the artwork and speech. */
static int track_name(unsigned id,int use_fm,char name[17])
{
    if (!id || id>10) return 0;
    const char *entry=resource_name(0xa4+id);
    if (!entry) return 0;
    const char *ext=strrchr(entry,'.');
    if (!ext || ext-entry>12) return 0;
    size_t length=(size_t)(ext-entry);
    memcpy(name,entry,length);
    memcpy(name+length,use_fm ? ".HSQ" : ".M32",5);
    return 1;
}

/* 1AE62. DBCA identifies the resident resource, independently of
   the currently playing cue. Port: archive_load unpacks into separate
   storage so 1AE85 never borrows the active sprite sheet, and a failed
   read leaves an empty song that the driver refuses. */
void load_music_resource(uint8_t id)
{
    if (id==music_state.resident) return;
    music_stop();
    music_state.resident=id;
    music_loaded_resource=0xa4u+id;                       /* F0B9 */
    resident_size=0;
    char resource[17];
    if (!allocate_music_buffer() || !track_name(id,fm,resource)) return;
    archive_music_extension(fm ? "HSQ" : "M32");
    size_t size=0;
    uint8_t *data=archive_load(resource,&size);
    if (!data || !size) { free(data); return; }
    /* Port: retain larger driver resources without truncation. */
    if (size>40000) {
        uint8_t *grown=realloc(music_buffer,size);
        if (!grown) { free(data); return; }
        music_buffer=grown;
    }
    memcpy(music_buffer,data,size);
    free(data);
    resident_size=size;
}

/* 1AD95. A playlist plays each song once; a scene cue loops. */
void play_music(uint8_t id)
{
    if (!check_music_enabled() || id==music_state.playing) return;
    load_music_resource(id);
    music_state.playing=id;
    music_state.status=music_driver()->start(resident_size ? music_buffer : NULL,
                                             resident_size,ui.music_mode&1); /* 3971 */
    music_state.gap=0;
}

/* Port: play one song once by its resource name. */
int music_play(const char *name, MusicOutput output)
{
    char resource[17];
    if (!name || !output) return 0;
    midi_output=output;
    for (unsigned id=1;id<=10;++id)
        if (track_name(id,0,resource) && !strcmp(resource,name)) {
            music_stop();
            load_music_resource((uint8_t)id);
            music_state.playing=(uint8_t)id;
            music_state.status=music_driver()->start(resident_size ? music_buffer : NULL,
                                                     resident_size,1);
            return (music_state.status&0x80)!=0;
        }
    return 0;
}

/* Port: the song the driver is playing. */
unsigned music_track(void)
{
    return (music_state.status&0x80) ? music_state.playing : 0;
}

int music_active(void)
{
    return (music_state.status&0x80)!=0;
}

/* 1DE20. DBCE is the current measure, DBD0 counts down from 96.
   Port: -1 when the driver is idle, where 1DE0C does not wait. */
int music_cursor(void)
{
    if (!(music_state.status&0x80)) return -1;
    unsigned fraction=((96u-music_state.left)&255)/6;
    return (int)(((unsigned)music_state.bar<<4|(fraction&15))&0xffff);
}

/* 1AD43. Clear the playing ID before testing the pending ID. */
void play_pending_music(void)
{
    uint8_t id=music_state.pending;
    music_state.playing=0;
    if (id) play_music(id);
}

/* 1AD50. */
void play_credits_music(void)
{
    music_stop();
    play_music(3);
}

/* 1AD57. */
void play_logo_music(void)
{
    music_stop();
    play_music(6);
}

/* 1ACBF. Eighteen transpositions, both endpoints inclusive. */
void music_shuffle(void)
{
    for (unsigned remaining=18; remaining; --remaining) {
        int a=random_range(8);
        random_range_stir((uint16_t)(runtime.ticks^remaining));
        int b=random_range(8);
        uint8_t tmp=ui.playlist[a];
        ui.playlist[a]=ui.playlist[b];
        ui.playlist[b]=tmp;
    }
}

/* 1AD21. A shuffled playlist is reordered before each pass. */
void restart_music_playlist(void)
{
    if (ui.music_mode&2) music_shuffle();
    music_state.next=PLAYLIST+1;
    play_music(ui.playlist[0]);
}

/* 1AD18. The FFh entry ends the pass. */
static void next_playlist_track(void)
{
    unsigned index=(uint16_t)(music_state.next-PLAYLIST);
    uint8_t id=index<sizeof ui.playlist ? ui.playlist[index] : 0xff;
    if (id&0x80) {
        restart_music_playlist();
        return;
    }
    music_state.next=(uint16_t)(PLAYLIST+index+1);
    play_music(id);
}

/* 1AA96. The result indexes the context table at DS 375C. */
unsigned music_context(unsigned scene)
{
    if (session.scripted_scene) return world.stage==72 ? 10 : 0;
    if (session.defeat) return 13;
    if (scene==MUSIC_GLOBE || runtime.globe) return 1;
    if (world.current_view&128) return 2;
    if (scene==MUSIC_BOOK || world.book_enabled) return 3;
    if ((int8_t)world.contact_mode>0) return 4;
    if (world.mode!=128 || world.room==1) {
        unsigned travel=world.flight&3;
        return travel<2 ? 5+travel : 7;
    }
    if (world.type<32) {
        if (world.stage>=72) return 10;
        return world.type<7 ? 8 : 9;
    }
    if (world.type!=32) return 12;
    return world.room==3 ? 10 : 11;
}

/* 1ADBE fade_out_music: not with the music off, a playlist (3810 bit 0)
   or a fade already running (DBCD bit 6); the driver fades over 12Ch. */
void music_fade_out(void)
{
    if (!check_music_enabled() || (ui.music_mode&1) || (music_state.status&0x40)) return;
    music_state.status=music_driver()->fade(0x12c,0,0);  /* 397D */
}

/* 1AD5E. A high bit requests an early fade. Otherwise the driver
   completes the current pass before 1ACE6 starts the pending cue. */
void select_scene_music(unsigned scene)
{
    if (!check_music_enabled()) return;
    unsigned context=music_context(scene);
    if (ui.music_mode) {
        if (!(music_state.status&0x80)) next_playlist_track();
        return;
    }
    uint8_t cue=music_cues[context];
    if (!cue) return;
    if (!(cue&0x80)) {
        music_state.pending=cue;
        music_driver()->finish();                          /* 3979 */
        return;
    }
    music_state.pending=cue&0x3f;
    if (music_state.pending!=music_state.playing) music_fade_out();
}

/* Port: the window maps its scenes to the DOS callers. */
int music_scene(unsigned scene,MusicOutput output)
{
    if (!output || scene>MUSIC_TITLE) return 0;
    midi_output=output;
    if (scene==MUSIC_IRULAN || !check_music_enabled()) {
        music_stop();
        return 1;
    }
    switch (scene) {
    case MUSIC_CREDITS: play_credits_music(); break;
    case MUSIC_VIRGIN: case MUSIC_TITLE: play_logo_music(); break;
    case MUSIC_CRYO: music_stop(); play_music(10); break; /* 10643, 1064D */
    default: select_scene_music(scene);
    }
    return 1;
}

/* 1ACAE. */
static void start_music_playlist(void)
{
    music_stop();
    ui.audio_flags&=0xef;
    restart_music_playlist();
}

/* The music menu: 1AEAF off, 1AC6E relative, 1AC97 sequential and
   1AC90 shuffle. Relative music leaves the current song playing. */
int music_mode(unsigned mode,MusicOutput output)
{
    if ((mode!=MUSIC_RELATIVE && mode!=MUSIC_SEQUENTIAL &&
         mode!=MUSIC_SHUFFLE && mode!=MUSIC_OFF) || (!output && mode!=MUSIC_OFF))
        return 0;
    if (output) midi_output=output;
    switch (mode) {
    case MUSIC_OFF:
        ui.audio_flags|=16;
        music_stop();
        break;
    case MUSIC_RELATIVE:
        ui.audio_flags&=0xef;
        ui.music_mode=0;
        select_scene_music(MUSIC_GAME);
        break;
    case MUSIC_SEQUENTIAL:
        ui.music_mode=(uint8_t)((ui.music_mode|1)&~2);
        memcpy(ui.playlist,original_playlist,9);
        start_music_playlist();
        break;
    default:
        ui.music_mode|=3;
        start_music_playlist();
    }
    return 1;
}

int music_playlist(MusicOutput output)
{
    return music_mode(MUSIC_SEQUENTIAL,output);
}

/* 1ACE6. Wait until the first idle poll to start the CD gap.
   A voice that begins later delays the next start but does not stop
   the IRQ clock. Zero is the DOS sentinel for an unset timestamp. */
int music_cd_ready(uint16_t now,uint16_t *started,int voice,int opening)
{
    if (voice || opening) return 0;
    if (!*started) *started=now;
    return (uint16_t)(now-*started)>=200;
}

/* 1AE04. A scene boundary can consume DBCC while the previous
   driver is fading. */
void poll_pending_music(void)
{
    if (!check_music_enabled() || (ui.music_mode&1)) return;
    if ((music_state.status&0x80) && !(music_state.status&0x40)) return;
    play_pending_music();
}

/* 1ACE6 update_music_playlist. A playlist waits one second of CE7A
   after each song; scene music starts its pending cue once the driver
   idles (1AD37). */
void poll_music(void)
{
    if (test_voice_active()) return;
    if (!(ui.music_mode&1)) {
        if (check_music_enabled() && !(music_state.status&0x80)) play_pending_music();
        return;
    }
    if (ui.opening || (music_state.status&0x80)) return;
    if (!music_cd_ready((uint16_t)runtime.ticks,&music_state.gap,0,0)) return;
    next_playlist_track();
}

/* 1EFBA, from the 200 Hz interrupt. */
void music_irq(void)
{
    if (ui.audio_flags&16) return;
    music_state.status=music_driver()->tick(&music_state.bar,&music_state.left); /* 3981 */
}

/* Port: the interrupt clock, at 5 ms a tick. An idle driver only
   reports its last position, so the ticks stop with the song. */
void music_tick(unsigned elapsed_ms)
{
    static unsigned ms;
    uint64_t elapsed=(uint64_t)ms+elapsed_ms;
    ms=(unsigned)(elapsed%TIMER_MS);
    for (; elapsed>=TIMER_MS && (music_state.status&0x80); elapsed-=TIMER_MS)
        music_irq();
}

void music_render(int16_t *stereo)
{
    if (fm && (music_state.status&0x80)) fm_render(stereo);
    else memset(stereo,0,FM_FRAMES*2*sizeof *stereo);
    if (fm) music_tick(TIMER_MS);
}

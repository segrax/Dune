/* Emit the native montage loop 10592 for check_montage.py.

   The probe includes intro.c and runs play_rows (10592) over the synthetic
   rows below, as DNCDPRG reads them from CS:03AFh, with a recording
   MusicDriver whose 3981 tick returns the scripted status, bar and
   ticks left of check_montage.py. It writes DNVGA.HSQ, then per
   scenario its number, CE7Ah, [0] and the random words D824h and
   D826h, and at every wait for
   IRQ 0, 'T' with CE7Ah, the row pointer CS:4854h, [0] and CEE8h, and
   at the end 'E' with the result, the same words, [2], CEE9h and the
   count of 3981 calls. Each tick is IRQ 0 (time_interrupt without the
   phase) and 1EFBA (music_irq); after it the scripted voice ([3821h],
   1ABA3) and key (CEE8h) for that tick apply. */
#include "../src/intro.c"
#include "init.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

/* Keep in step with check_montage.py. */
static const uint16_t rows[]={
    0x0010,0x0f66,0x0012,0xffff,0x0f66,0x0001,
    0x0020,0x0f66,0x0000,0x0010,0x0f66,0x0010,
    0x0000,0x0f66,0x0021,0x003a,0x0f66,0x0000,
    0x0031,0x0f66,0x0034,0x0038,0x0f66,0x0005,
    0x0080,0x0f66,0x0090,0xffff,0x0f66,0x0030,
    0x0090,0x0f66,0x0000,0x0036,0x0f66,0x0020,
    0xffff
};
enum { ROWS=0x03af, FILM_KEY=20000, CREDITS_KEY=600 };
static const struct { unsigned music_end, voice_from, voice_to, key; } scenarios[]={
    {0x60*4+17,0,0,0},           /* the song ends before row five */
    {0x60*4+17,1060,1100,0},     /* a voice outlasts row five's wait */
    {0x60*16,0,0,0},             /* the song outlasts every cue */
    {0x60*4+17,0,0,150},         /* Enter during row three */
    {0x60*4+17,0,0,460},         /* Enter during row five's voice-free wait */
};
static unsigned scenario, start, irq_calls;

static unsigned now(void)
{
    return (uint16_t)((uint16_t)runtime.ticks-start);
}

static uint8_t record_tick(uint16_t *bar,uint16_t *left)
{
    unsigned n=now(), end=scenarios[scenario].music_end;
    ++irq_calls;
    if (n>end) n=end;
    *bar=(uint16_t)(n/0x60);
    *left=(uint16_t)(0x60-n%0x60);
    return n<end ? 0x80 : 0;
}
static uint8_t record_status(void)
{
    return 0;
}
static uint8_t record_start(const uint8_t *song,size_t length,uint8_t once)
{
    (void)song; (void)length; (void)once;
    return 0;
}
static uint8_t record_fade(uint16_t duration,uint8_t level,uint8_t pan)
{
    (void)duration; (void)level; (void)pan;
    return 0;
}
static void record_volume(uint8_t level,uint8_t pan)
{
    (void)level; (void)pan;
}
static const MusicDriver recorder={record_start,record_status,record_status,
                                   record_fade,record_tick,record_volume};

static void put16(unsigned v)
{
    putchar(v&255);
    putchar((v>>8)&255);
}

static unsigned pointer(void)
{
    return ROWS+2u*(unsigned)(montage_word-rows);
}

static void probe_tick(void)
{
    putchar('T');
    put16(runtime.ticks);
    put16(pointer());
    put16(world.combat_cycle);
    putchar(runtime.scan_code);
    time_interrupt(1,0);                                  /* 1EF6A */
    music_irq();                                          /* 1EFBA */
    if (now()==scenarios[scenario].key) runtime.scan_code=0x1c;
}

/* The films: the real rows from CS:0337h to the montage, whose first
   cue is FFFFh here as at CS:03AFh in DNCDPRG, so that 1059F goes back
   to 10580, with Music Off (2943h bit 4) and the voice device on. Each
   wait for IRQ 0 gives 'F' with CE7Ah, CS:4854h, DBE8h, CEE8h and the
   CRC-32 of the front page and the DAC; after it the film sound blocks
   play 10000/180 samples (movie_sound_tick). Then the credits: 10309
   (intro_credits) over CREDITS.HNM to its end or Enter at 600 IRQs,
   with 0 for CS:4854h. Keep in step with check_montage.py. */
static const unsigned film_keys[]={0,FILM_KEY};
static const unsigned credits_keys[]={0,CREDITS_KEY};
static unsigned film_key, film_rows;
static uint32_t crc_table[256];

static uint32_t crc_bytes(uint32_t c,const uint8_t *p,size_t n)
{
    while (n--) c=crc_table[(c^*p++)&255]^(c>>8);
    return c;
}

static uint32_t screen_crc(void)
{
    uint32_t c=crc_bytes(0xffffffffu,page,sizeof page);
    for (int i=0;i<256;++i) {
        uint8_t rgb[3]={(uint8_t)((palette[i]>>18)&63),(uint8_t)((palette[i]>>10)&63),
                        (uint8_t)((palette[i]>>2)&63)};
        c=crc_bytes(c,rgb,3);
    }
    return ~c;
}

static void put32(uint32_t v)
{
    put16(v&0xffff);
    put16(v>>16);
}

static unsigned script_pointer(void)
{
    return 0x0337u+2u*(unsigned)(montage_word-&intro_script.virgin.prepare_at);
}

static void film_tick(void)
{
    putchar('F');
    put16(runtime.ticks);
    put16(film_rows ? script_pointer() : 0);
    put16((unsigned)movie.frame);
    putchar(runtime.scan_code);
    put32(screen_crc());
    time_interrupt(1,0);                                  /* 1EF6A */
    music_irq();                                          /* 1EFBA */
    if (film_key && now()==film_key) runtime.scan_code=0x1c;
}

static int play_films(void)
{
    for (unsigned i=0;i<256;++i) {
        uint32_t c=i;
        for (int k=0;k<8;++k) c=c&1 ? 0xedb88320u^(c>>1) : c>>1;
        crc_table[i]=c;
    }
    ui.audio_flags|=16;
    uint16_t cue=intro_script.montage[0].prepare_at;
    intro_script.montage[0].prepare_at=0xffff;
    static const PlayWaits hooks={film_tick};
    play_set_waits(&hooks);
    int ok=1;
    film_rows=1;
    for (unsigned s=0;s<sizeof film_keys/sizeof *film_keys;++s) {
        putchar(0x10+(int)s);
        film_key=film_keys[s];
        start=(unsigned)runtime.ticks;
        put16(start);
        put16(world.combat_cycle);
        put16(random_word_state());
        put16(random_masked_state());
        memset(page,0,sizeof page);
        memset(palette,0,sizeof palette);
        runtime.scan_code=0;
        runtime.escape_key=0;
        world.ticks=0;
        if (!open_montage()) return 0;
        memset(frame,0,sizeof frame);
        int result=run_opening(montage_pass);
        if (result<0) ok=0;
        putchar('E');
        putchar(result);
        put16(runtime.ticks);
        put16(script_pointer());
        put16(world.combat_cycle);
        putchar(runtime.scan_code);
        put16(world.ticks);
        putchar(runtime.escape_key);
        put32(screen_crc());
        put16(view_row);
        intro_close();
    }
    film_rows=0;
    for (unsigned s=0;s<sizeof credits_keys/sizeof *credits_keys;++s) {
        putchar(0x20+(int)s);
        film_key=credits_keys[s];
        start=(unsigned)runtime.ticks;
        put16(start);
        put16(world.combat_cycle);
        put16(random_word_state());
        put16(random_masked_state());
        memset(page,0,sizeof page);
        memset(palette,0,sizeof palette);
        memset(colors,0,sizeof colors);
        runtime.scan_code=0;
        runtime.escape_key=0;
        int result=intro_credits();
        if (result<0) ok=0;
        putchar('E');
        putchar(result);
        put16(runtime.ticks);
        put16(0);
        put16(world.combat_cycle);
        putchar(runtime.scan_code);
        put16(world.ticks);
        putchar(runtime.escape_key);
        put32(screen_crc());
        put16(view_row);
    }
    play_set_waits(NULL);
    intro_script.montage[0].prepare_at=cue;
    ui.audio_flags&=(uint8_t)~16;
    return ok;
}

static int probe_voice(void)
{
    unsigned n=now();
    return n>=scenarios[scenario].voice_from && n<scenarios[scenario].voice_to;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    size_t n;
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init()) return 1;
    time_reset();
    unsigned char *driver=archive_load("DNVGA.HSQ",&n);
    if (!driver) return 1;
    uint32_t length=(uint32_t)n;
    fwrite(&length,4,1,stdout);
    fwrite(driver,1,n,stdout);
    free(driver);
    music_set_driver(&recorder);
    ui.audio_flags&=(uint8_t)~16;
    ui.opening=1;
    world.room=1;
    world.type=0;
    static const PlayWaits hooks={probe_tick,NULL,probe_voice};
    play_set_waits(&hooks);
    int input=play_set_input_wait(WAIT_SKIP);
    int ok=1;
    for (scenario=0;scenario<sizeof scenarios/sizeof *scenarios;++scenario) {
        putchar((int)scenario);
        start=(unsigned)runtime.ticks;
        put16(start);
        put16(world.combat_cycle);
        put16(random_word_state());
        put16(random_masked_state());
        irq_calls=0;
        music_state.status=0x80;
        music_state.bar=0;
        music_state.left=0x60;
        memset(page,0,sizeof page);
        memset(frame,0,sizeof frame);
        memset(colors,0,sizeof colors);
        memset(palette,0,sizeof palette);
        runtime.scan_code=0;
        runtime.escape_key=0;
        world.ticks=0;
        montage_word=rows;
        int result=play_rows();
        if (result<0) ok=0;
        putchar('E');
        putchar(result);
        put16(runtime.ticks);
        put16(pointer());
        put16(world.combat_cycle);
        putchar(runtime.scan_code);
        put16(world.ticks);
        putchar(runtime.escape_key);
        put16(irq_calls);
        intro_close();
    }
    play_set_input_wait(input);
    play_set_waits(NULL);
    if (!play_films()) ok=0;
    music_set_driver(NULL);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0 || !ok;
}

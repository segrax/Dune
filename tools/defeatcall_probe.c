/* Direct calls of 10D8E for check_defeatcall.py, up to its tail jump to
   1DBEC show_cursor, against events.c's event_defeat up to the defeat
   menu. check_defeatcall.py points the presentation calls at recording
   stubs; events.c is compiled here with the same calls redirected to the
   recorder below, which logs the same {k, AL, word, word} records at
   DS:F610 (count at F60E). Run for real on both sides: 10D8E's tests and
   stores, 10DC5 11CA, 19F40 prepare_dialogue_display, 47C4, 46D9, 19901,
   188AF up to 188CA, 1DA53, the 225Dh test, 4727 and 47A7. The records
   follow check_simcall.py's protocol. */
#include "sim_state.h"
#include "dispatch.h"
#include "hud.h"
#include "play.h"
#include "phrase.h"
#include "portrait.h"
#include "text.h"

#include "simcall_proto.h"

enum { CALL_EPISODES = 24, CASES = 40,
       LOG = 0x2f60e, LOG_SIZE = 2 + 6 * 16 };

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

/* The record numbers of check_defeatcall.py's stubs. */
enum { HIDE_CURSOR, ENTER_GAME_VIEW, UNWIND_MENUS, FLASH_SKY, PORTRAIT_CLOSE, FILM,
       LAY_OUT_PHRASE, MAP_PHRASE, FILL_PANEL, SPEAKER_SHEET, VOICE, DIRECTION_INSET,
       COMMAND_MENU };

static void record_hide_cursor(void) { record(HIDE_CURSOR, 0, 0, 0); }
static int record_enter_game_view(uint8_t buttons)
{
    (void)buttons;
    record(ENTER_GAME_VIEW, 0, 0, 0);
    return 1;
}
static void record_unwind_menus(void) { record(UNWIND_MENUS, 0, 0, 0); }
static void record_portrait_close(void) { record(PORTRAIT_CLOSE, 0, 0, 0); }
static void record_play_reset(void) {}
/* 188CA has AX the phrase; the text itself is not compared. The page
   stays empty and 47B6 and the voice section keep their values, so
   phrase.c's 188D2..188F0 store nothing that DOS would not. */
static int record_spoken_page(unsigned bank, unsigned number, unsigned section,
                              char *buffer, size_t capacity, unsigned flags,
                              unsigned *suffix, uint16_t *next)
{
    (void)bank, (void)section, (void)flags;
    record(LAY_OUT_PHRASE, 0, number, 0);
    if (capacity)
        buffer[0] = 0;
    if (suffix)
        *suffix = phrase_suffix;
    if (next)
        *next = session.phrase_next;
    return 1;
}
static void record_text_obituary(uint8_t *screen, const char *s) { (void)screen, (void)s; }
static int record_map_phrase(uint8_t *screen, unsigned *pal, const char *s)
{
    (void)screen, (void)pal, (void)s;
    return 1;
}
static int record_march(uint8_t *screen, unsigned *pal, uint16_t phrase)
{
    (void)screen, (void)pal;
    record(MAP_PHRASE, 0, phrase, 0);
    return 1;
}
static int record_obituary_frame(uint8_t *screen)
{
    (void)screen;
    record(FILL_PANEL, 0, 0x2254, 0);
    return 1;
}
static int record_obituary(unsigned actor, uint8_t *screen, unsigned *pal)
{
    (void)screen, (void)pal;
    record(SPEAKER_SHEET, actor, 0, 0);
    return 1;
}
static int record_obituary_voice(unsigned actor)
{
    (void)actor;
    record(VOICE, 0, 0, 0);
    return 1;
}
static void record_direction_inset(uint8_t *screen) { (void)screen; record(DIRECTION_INSET, 0, 0, 0); }
static void record_command_menu(uint16_t table, uint16_t close) { record(COMMAND_MENU, 0, table, close); }

/* events.c with its presentation calls redirected. The two static steps,
   10D45 and 10E66, are told apart from their definitions by the argument
   list: the definition's (void) keeps the native function, a call's ()
   records. */
#define hide_cursor record_hide_cursor
#define return_to_game_view record_enter_game_view
#define unwind_menus_without_transition record_unwind_menus
#define portrait_close record_portrait_close
#define play_reset record_play_reset
#define text_obituary record_text_obituary
#define portrait_obituary_frame record_obituary_frame
#define portrait_obituary record_obituary
#define portrait_obituary_voice record_obituary_voice
#define clear_direction_panel_inset record_direction_inset
#define show_command_menu record_command_menu
#define flash_sky_three_times(...) DEFEAT_FLASH_##__VA_ARGS__
#define DEFEAT_FLASH_void native_flash_sky_three_times(void)
#define DEFEAT_FLASH_ (record(FLASH_SKY, 0, 0, 0), 1)
#define play_defeat_movie(...) DEFEAT_FILM_##__VA_ARGS__
#define DEFEAT_FILM_void native_play_defeat_movie(void)
#define DEFEAT_FILM_ (record(FILM, 0, 0, 0), 1)
#include "../src/events.c"
#define text_spoken_page record_spoken_page
#define map_phrase record_map_phrase
#define map_scene_march_prompt record_march
#include "../src/phrase.c"
#undef text_spoken_page
#undef map_phrase
#undef map_scene_march_prompt

/* A loss in a mixed state: a pending interruption, a loss already shown
   (bit 7), FB negative with a map up, and the speaker before 19F40. The
   46EBh bit 6 form of 188AF (180DF) is not constructed. */
static void defeat_case(void)
{
    static const uint8_t causes[] = { 2, 3, 4, 5, 6, 7 };
    session.interruption = (uint8_t)(rnd(10) ? 0 : 1 + rnd(255));
    session.defeat = (uint8_t)(causes[rnd(sizeof causes)] | (rnd(8) ? 0 : 0x80));
    world.current_view = (uint8_t)(rnd(6) ? rnd(128) : 0x80 | rnd(128));
    session.display_flags = (uint8_t)(rnd(3) ? 0 : rnd(256) & ~0x40);
    if (world.current_view & 0x80)
        session.display_flags |= 0x80;
    session.combat_flags = (uint8_t)rnd(256);
    session.map_changes = (uint8_t)rnd(256);
    session.flight_updates = (uint8_t)rnd(2);
    session.reaction = (uint8_t)rnd(256);
    unsigned actor = rnd(5) ? rnd(16) : 0xffff;
    if (actor == 2 && world.final_assault_stage == 4)
        actor = 3; /* 19F51 story_contact is not constructed */
    session.speaker = (uint16_t)actor;
    session.phrase_shown = (uint16_t)rnd(3);
    /* The port keeps the width table elsewhere: 47A0 holds the large
       font's CEECh that 19F88's 1D068 stores. */
    session.reserved_47a0[0] = 0xec, session.reserved_47a0[1] = 0xce;
    memset(log_bytes, 0, sizeof log_bytes);
    begin(0x10d8e, 1, (Reg[]){ { DATA, LOG_SIZE, 0, log_bytes, LOG } });
    event_defeat();
    end(1, (Reg[]){ { DATA, LOG_SIZE, 0, log_bytes, LOG } });
}

int main(void)
{
    (void)native_flash_sky_three_times, (void)native_play_defeat_movie;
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
        for (unsigned k = 0; k < CASES; ++k)
            defeat_case();
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout) != 0;
}

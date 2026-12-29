#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "archive.h"
#include "game.h"
#include "intro.h"
#include "transition.h"
#include "stars.h"
#include "room.h"
#include "hud.h"
#include "input_win.h"
#include "map_zoom_win.h"
#include "enhance.h"
#include "actors.h"
#include "harvester.h"
#include "ripple.h"
#include "events.h"
#include "effects.h"
#include "battle.h"
#include "combat.h"
#include "audio_win.h"
#include "speech.h"
#include "finale.h"
#include "flight.h"
#include "portrait.h"

#include <commdlg.h>
#include "dialogue.h"
#include "messages.h"
#include "transmission.h"
#include "menu_motion.h"
#include "map.h"
#include "globe.h"
#include "mirror.h"
#include "mixer.h"
#include "music.h"
#include "fm.h"
#include "visions.h"
#include "book_turn.h"
#include "state.h"
#include "slots.h"
#include "settings.h"
#include "play.h"

/* The sequences that DOS runs in a loop of their own (the HNM player
   1C8FB, the defeat flash 10D45, the sun 13723, the rescue 10E77, the
   ending's scenes), which drop game input. */
static int running_sequence(void)
{
    return play_sequence();
}

/* The game's own input: not under a sequence, the book clip or the
   obituary. */
static int game_input(void)
{
    return !running_sequence() && !book_replaying() && !defeat_open();
}
#include "dispatch.h"
#include "text.h"
#include "init.h"
#include "timegame.h"
#include "travel.h"

static ULONGLONG last_tick, menu_tick;
/* Port: elapsed host time, 0 when a mid-pass present_play has moved the
   base past the pass's now (an unsigned wrap once added ~6041 phases). */
static unsigned since(ULONGLONG now, ULONGLONG then) { return now>then ? (unsigned)(now-then) : 0; }
static int closing_action, pending_answer;
static int testing, credits, ending;
/* Port: the smoke test keeps a clock of its own, which only window_elapse
   moves, so its passes and their random draws do not follow the host. */
static ULONGLONG test_clock;
#ifdef DUNE_WINDOW_TEST
static int real_waits;
#endif
static ULONGLONG clock_ms(void) { return testing ? test_clock : GetTickCount64(); }
/* Port: enhancement. When the last WM_TIMER ran (clock_ms), and how late
   the next may be before the message loop runs it itself: well past the
   15 ms timer's own jitter, well inside fm_win.c's 90 ms of queued music. */
static ULONGLONG timer_handled;
enum { TIMER_OVERDUE=40 };
/* 11771's select_scene_music has run for the scene on screen. */
static int finale_entered;
static char data_path[MAX_PATH];


static HMIDIOUT midi;
static int fm_enabled;
static ULONGLONG music_time;
static int muted;
static int attacking;

static void midi_message(uint32_t message)
{
    if (midi) midiOutShortMsg(midi,message);
}

static void music_mix(int speech)
{
    music_speech(speech);
}

static void mute_music(void)
{
    music_mode(MUSIC_OFF,NULL);
    fm_flush();
}

/* 1AB15 play_sound_effect tests DC2B and the device itself. */
static void effect(unsigned id)
{
    if (!testing) play_sound_effect((uint8_t)id);
}

static void soundtrack(void)
{
    /* The opening makes its own 1AD95 calls. */
    if ((!midi && !fm_enabled) || muted || intro_active()) return;
    if (!music_active()) music_time=clock_ms();
    unsigned scene=MUSIC_GAME;
    if (!playing()) scene=MUSIC_TITLE;
    else if (book_shown() && visions_clip()==20 && !(ui.music_mode&1))
        scene=MUSIC_CREDITS; /* 109FB. A playlist keeps running. */
    else if (book_open()) scene=MUSIC_BOOK;
    else if (globe_open()) scene=MUSIC_GLOBE;
    else if (rescue_running()) scene=MUSIC_CREDITS;
    else if (finale_running() && credits) scene=MUSIC_CREDITS;
    unsigned previous=music_track();
    music_scene(scene,midi_message);
    if (fm_enabled && previous!=music_track()) fm_flush();
}

static int speaking, special_voice_active, hosting_line;
static int paused, fullscreen;
/* A pause whose keys did not arrive (the window tests post them). */
static int pause_stuck;
static ULONGLONG start_ms, pause_ms;
static WINDOWPLACEMENT placement = {sizeof(WINDOWPLACEMENT)};

/* 1AC14 stop_digital_output. Port: speaking also restores the music
   level the line lowered. A dialogue line is the game's to stop (1A7A5,
   which leaves the driver to drain); the window only lets it go. */
static void stop_voice(void)
{
    if (speaking) {
        if (!hosting_line) stop_digital_output();
        speaking=special_voice_active=hosting_line=0;
        music_mix(0);
    }
}

/* Port: the line has ended once 1A9B9 has nothing left to refill and
   the driver has drained both blocks. */
static int speech_done(void)
{
    refill_voice_buffer();
    return speech_finished();
}

/* 1AB92 update_special_voice, also polled during modal waits and from
   the window timer. Port: speaking ends once both blocks drained. */
static void poll_special_voice(void)
{
    if (!special_voice_active) return;
    if (is_voice_active()) update_special_voice();
    if (speech_finished()) stop_voice();
}

static void play_pcm(unsigned char *pcm,size_t length,unsigned rate)
{
    if (!pcm) return;
    stop_voice();
    int started=speech_play_recording(pcm,length,rate);
    free(pcm);
    if (!started) return;
    speaking=1;
    music_mix(1);
}

/* Port: the window's speaking state around 1AB45 and 1AB4F, which
   register 1AB92 themselves; their 1AB6D stop also ends a line the
   window was playing. */
static void narrate(int (*start)(unsigned),unsigned id)
{
    if (testing || !start(id)) return;
    if (!speaking) music_mix(1);
    speaking=special_voice_active=1;
}

/* Port: the window's speaking state around 1A75C, whose 1A770 has
   started the line 1A90B and 1A9B9 stream to the driver, as narrate is
   for 1AB4F. A film's voice is the movie's PCM. */
static void start_voice(void)
{
    if (intro_active() && movie.descriptor==0x19) {
        /* 1CEFC. IRULAN.HNM's SD chunks at the 11111 Hz of their VOC
           header, which paces the film (1CAF0). */
        size_t length=0;
        unsigned char *pcm=movie_voice(&movie,&length);
        play_pcm(pcm,length,11111);
        return;
    }
    if (book_replaying()) {
        size_t length=0;
        unsigned char *pcm=movie_voice(&movie,&length);
        play_pcm(pcm,length,11025);
        return;
    }
    if (!test_voice_active() || !is_voice_active()) return;
    if (!speaking) music_mix(1);
    speaking=hosting_line=1;
    special_voice_active=0;
}

static void start_music(HWND window,unsigned order);

/* Port: DUNE.CFG's speech mode and music order over the defaults that
   10083 play_new and mixer_default_captions set, the order started as
   the music menu would. */
static void restore_settings(HWND window)
{
    int order=settings_restore();
    if (order>=0) start_music(window,(unsigned)order);
}

/* Port: enhancement. The window title, " [enhanced]" after it while the
   enhancements are on; the picture is untouched. */
static char window_title[160];

static void set_title(HWND window,const char *text)
{
    char shown[sizeof window_title+96];
    if (text!=window_title) snprintf(window_title,sizeof window_title,"%s",text);
    snprintf(shown,sizeof shown,"%s%s%s",window_title,enhancements_enabled() ? " [enhanced]" : "",
             map_zoom_title());   /* Port: enhancement, map_zoom_win.c's group */
    SetWindowTextA(window,shown);
}

/* Port: enhancement. F2 turns the enhancements on or off and keeps the
   choice in DUNE.CFG (settings_save_enhancements). Off, the map zoom
   goes back to 1x. The tests leave them off. */
static void toggle_enhancements(HWND window)
{
    if (testing) return;
    if (!enhancements_toggle()) map_zoom_reset();
    settings_save_enhancements();
    set_title(window,window_title);
    InvalidateRect(window,NULL,FALSE);
}

static void change_scene(HWND window,int index)
{
    int returning=(play_on_map() || book_open()) && index==PALACE;
    book_cancel();
    if (returning) hud_view_capture(page,palette,world.panel_frame);
    closing_action=0;
    char title[160];
    /* A preview that exceeded 1ABA9's timeout may still be playing. */
    if (!options_open() || index!=PALACE) stop_voice();
    else if (paused) audio_pause(0);
    intro_close();
    attacking=0;
    play_reset();
    /* 10013..1002C. Start gameplay and write the restart slot only
       after leaving the opening, including the Escape shortcut. */
    int starting=index==PALACE && ui.opening;
    if (starting) {
        music_stop();                                 /* 10016 */
        if (fm_enabled) fm_flush();
        last_tick=clock_ms();
    }
    paused = 0;
    if (!scene_open_view(index,starting)) {
        MessageBoxA(window,scene_name(),"Could not decode resource",MB_ICONERROR);
        PostQuitMessage(1);
        return;
    }
    if (starting) begin_game_event_loop();              /* 10037 */
    if (starting) restore_settings(window);
    effect(playing() ? effect_exterior() : 0);
    soundtrack();
    if (returning) hud_view_begin(page,palette);
    start_ms = last_tick = clock_ms();
    sprintf(title,"Dune CD  |  %s  |  F1 controls",scene_name());
    set_title(window,title);                          /* Port: enhancement */
    InvalidateRect(window,NULL,FALSE);
}

static int quitting;

/* 1000D..10013: the montage, the credits and the prologue run blocking
   on the window's wait tick (IRQ 0), then the game starts. */
static void play_opening(HWND window)
{
    stop_voice();
    paused=0;
    set_title(window,"Dune CD  |  Enter - Credits     Esc - Start"); /* Port: enhancement */
    music_set_output(midi_message);
    last_tick=music_time=clock_ms();
    int result=intro_opening();
    stop_voice();
    if (fm_enabled) fm_flush();
    if (quitting) return;
    if (result<0 && !testing) MessageBoxA(window,"Could not play the opening.","Dune CD",MB_ICONERROR);
    change_scene(window,PALACE);
}

static void present_play(HWND window,int status)
{
    closing_action=0;
    if (!play_farewell() || session.flight_progress) stop_voice();
    paused=0;
    if (rescue_running() || book_shown() || (globe_open() && !globe_results_shown()) || play_in_room() || flying()) soundtrack();
    /* A line's action held its scene (1A216 start_story_scene), a click
       ran the scene that 11771 marked, or 14078 began the ending. */
    if (finale_running() && !finale_entered) {
        finale_entered=1;
        credits=0;
        ending=world.stage==200;
    }
    /* 1AD5E, which 11771 and 12DB1 call. */
    if (finale_music()) soundtrack();
    if (play_speaking() || play_flight_remark() || finale_running()) effect(0);
    if (destination_open() && status>0 && !testing) {
        narrate(narrator_voice,0x2bc);
    }
    /* 1453A plays the destination before the departure dialogue. 147F6's
       1AB15 play_sound_effect does nothing while a farewell's voice
       (1A0D3) plays. */
    if (flying() && !session.flight_progress && (world.flight&3)==1 &&
        !speaking && !test_voice_active())
        effect(EFFECT_TAKEOFF);
    else if (flying() && world.flight==10) effect(0); /* 147CA */
    else if (play_in_room()) effect(effect_exterior());
    if (status<0) {
        if (testing) exit(2);
        MessageBoxA(window,"Could not display this game event.","Dune CD",MB_ICONWARNING);
        if (!defeat_open()) play_room();
    }
    if ((play_speaking() || defeat_open() || play_flight_remark() ||
         dispatch_open() || finale_running() ||
         (play_actor_menu() && play_reporting())) && !testing) start_voice();
    if (transmissions_open()) {
        unsigned id=transmission_voice();
        if (id) narrate(narrator_voice,id);
    }
    /* 1A757: the voice has opened. */
    if (play_speaking() && speaking && !play_transmitting()) show_emphasized_talk_command();
    last_tick=clock_ms();
    start_ms=last_tick;
    InvalidateRect(window,NULL,FALSE);
}

static void repeat_voice(HWND window)
{
    if (defeat_open()) {
        if (event_repeat() && !testing) start_voice();
    } else if (play_repeat()) {
        present_play(window,1);
        if (!testing) start_voice();
    } else if (play_speaking() || play_flight_remark()) present_play(window,1);
}

/* 11707's first test: a click on row 1 of 1FAE is 19ED5, on any screen
   that shows the scene's rows. The scene's own pages replay through
   finale.c; elsewhere the last line is the one play.c spoke. */
static int scene_repeat(HWND window,int x,int y)
{
    if (finale_running()) {
        int repeat=finale_repeat(x,y);
        if (repeat) present_play(window,repeat);
        return repeat;
    }
    if (get_active_menu_table()!=MENU_SCENE_DIALOGUE || command_row(x,y)!=1) return 0;
    repeat_voice(window);
    return 1;
}

/* 11707 advance_story_scene. BEGIN is the first click after 11771
   marked a scene while the port showed another mode. */
static void advance_scene(HWND window,int begin)
{
    int result;
    int scripted=session.scripted_scene;
    if (begin) {
        play_reset();
        finale_enter(); /* Port: over play_reset's base state. */
        credits=0;
        ending=world.stage==200;
        finale_entered=1;
    }
    result=finale_next();
    /* 11736 scene_restore_after_script. With DS:FB negative, 11762
       reopens the troop contact and draws nothing else. */
    if (!result && !ending && (world.current_view&128)) {
        int on_map=finale_on_map();
        unsigned age=finale_elapsed();
        finale_close();
        finale_entered=0;
        soundtrack();   /* 11762 select_scene_music */
        result=play_restore_troop_contact();
        if (result>0) {
            /* The report face keeps speaking the last phrase. A
               Continue with no scene active leaves the reply's clock. */
            if (on_map && scripted) start_ms=clock_ms()-age;
            last_tick=clock_ms();
            InvalidateRect(window,NULL,FALSE);
            return;
        }
    }
    if (result<=0) {
        finale_close();
        finale_entered=0;
        if (result<0 && !testing) MessageBoxA(window,"Could not display the story scene.","Dune CD",MB_ICONERROR);
        if (ending) {
            if (!state_init()) { PostQuitMessage(1); return; }
            if (!mixer_has_music()) ui.audio_flags|=16;
            settings_load(); /* Port: state_init put back the image's mixer. */
            text_language(runtime.language);
        }
        if (ending) play_opening(window);
        else change_scene(window,PALACE);
        return;
    }
    if (!credits && finale_credits()) {
        credits=1;
        soundtrack();
    }
    present_play(window,1);
}

static int lower_panel(HWND window,int answer)
{
    if (closing_action) return 1;
    if (!portrait_finish_action(0,page,palette)) return 0;
    closing_action=1;
    pending_answer=answer;
    stop_voice();
    start_ms=last_tick=clock_ms();
    InvalidateRect(window,NULL,FALSE);
    return 1;
}

static void talk(HWND window)
{
    if (!playing()) return;
    if (closing_action) return;
    if (play_choice_pending()) return; /* 19471 */
    if (play_speaking() && lower_panel(window,-1)) return;
    int actor=speaker;
    if (play_in_room()) {
        for (int i=0;i<5;++i)
            if (menu[i]>=120 && menu[i]<=143) { actor=actor_from_command(menu[i]); break; }
        if (actor<0) return;
    } else if (!play_actor_menu() && !play_speaking()) return;
    present_play(window,play_speak(actor));
}

static void pause_movie(void);

static void save_dialog(HWND window,int save)
{
    /* The room's state, without the overlays that run in it. */
    int room=!play_in_flight() && !play_sequence() && !play_map_screen() && !globe_open() &&
             !destination_open();
    if (!room && !options_open() && !play_on_map()
        && !globe_open() && (save || !defeat_open())) return;
    if (save && !playing()) return;
    char path[MAX_PATH] = "";
    OPENFILENAMEA file = {0};
    file.lStructSize = sizeof file;
    file.hwndOwner = window;
    file.lpstrFilter = "Dune CD saves (*.sav)\0*.sav\0";
    file.lpstrDefExt = "sav";
    file.lpstrFile = path;
    file.nMaxFile = MAX_PATH;
    file.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                 (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    int resume=!paused;
    if (resume) pause_movie();
    BOOL selected=save ? GetSaveFileNameA(&file) : GetOpenFileNameA(&file);
    if (resume) pause_movie();
    last_tick=clock_ms();
    if (!selected) return;
    if (save && (strlen(path)<4 || _stricmp(path+strlen(path)-4,".sav"))) {
        MessageBoxA(window,"Select a .sav file.","Dune CD",MB_ICONWARNING);
        return;
    }
    int ok = save ? state_save(path) : state_load(path);
    if (!ok) {
        MessageBoxA(window,save ? "Could not write the save." : "Invalid or unreadable save.",
                    "Dune CD",MB_ICONERROR);
        return;
    }
    if (!save) {
        /* F9 is also available during the opening. A restored game
           already has its equipment, dialogue progress and party. */
        ui.opening=0;
        time_reset();
        if (defeat_open()) {
            present_play(window,event_restore());
            return;
        }
    }
    change_scene(window,PALACE);
}

static void finish_attack(HWND window)
{
    attacking=0;
    effect(0);
    present_play(window,combat_end_battle(1));
}

/* 135E0's 12566 runs before 135E3's room reaction, which play_move
   holds until the sequence ends. */
static int shipment_phase;
static uint8_t shipment_page[64000];
static unsigned shipment_palette[256];

static void shipment_cue(unsigned id)
{
    if (testing) return;
    if (id==SHIP_VOICE) narrate(narrator_voice,id);
    else if (id==SHIP_RELEASE) release_sound_loop();          /* 1AC30 */
    else effect(id);
}

static void update_shipment(HWND window,ULONGLONG now,int input)
{
    unsigned ticks=since(now,last_tick)/5;
    last_tick+=5ULL*ticks;
    if (speaking && speech_done()) stop_voice();
    shipment_phase=shipment_advance(ticks,input,speaking,shipment_page,shipment_palette,shipment_cue);
    if (shipment_phase<=0) {
        int failed=shipment_phase<0;
        shipment_phase=0;
        effect(0);
        present_play(window,failed ? -1 : play_shipment_reaction()); /* 135E3 */
    } else InvalidateRect(window,NULL,FALSE);
}

static int loop_routed(void);

/* 1D815 calls 1D9D2 on every pass, whatever the screen. Screens whose
   clock the port does not run count CE7A only, in the same 5 ms ticks as
   the strategy map; a routed screen's pass (game_event_loop) then runs
   the list, the others' here. */
static void dispatch_screen_callbacks(unsigned elapsed_ms)
{
    static unsigned remainder;
    remainder+=elapsed_ms;
    if (loop_routed()) time_interrupt(remainder/5,0);
    else time_callbacks_tick(remainder/5);
    remainder%=5;
}

static void present_status(HWND window,unsigned pending,int status);

static void update_at(HWND window,ULONGLONG now)
{
    if (fm_enabled) fm_pump(paused);
    else if (midi && !paused && !muted) music_tick((unsigned)(now-music_time));
    music_time=now;
    /* 1D886 update_command_hover at DC36/DC38, on whatever screen shows
       the rows. The scene's own pages repaint it from finale_tick. */
    if (playing() && !loop_routed() && !finale_running() && !book_open() &&
        !options_open() && update_command_hover())
        InvalidateRect(window,NULL,FALSE);
    if (menu_motion_frame()) {
        if (!paused && menu_motion_advance((unsigned)(now-menu_tick)))
            InvalidateRect(window,NULL,FALSE);
        menu_tick=now;
    }
    if (hud_view_frame(NULL)) {
        if (!paused && hud_view_advance(since(now,last_tick))) InvalidateRect(window,NULL,FALSE);
        last_tick=now;
        return;
    }
    if (shipment_phase) { update_shipment(window,now,0); return; }
    /* 1D838 for the screens whose pass is still the window's. */
    if (!paused && !session.defeat && playing() && !menu_motion_frame() && !loop_routed() &&
        hud_blink_companions(page,(uint16_t)(now/5),globe_open() ||
            book_replaying() || finale_running() || rescue_sun_running()))
        InvalidateRect(window,NULL,FALSE);
    /* 1B37C's wait after a save, in 5 ms ticks of the window clock. */
    static ULONGLONG notice_tick;
    if (!slot_notice_pending()) notice_tick=0;
    else if (!notice_tick) notice_tick=now;
    else if (!paused) {
        unsigned ticks=(unsigned)((now-notice_tick)/5);
        notice_tick+=5ULL*ticks;
        int status=finish_slot_notice(ticks);
        /* 1B383 close_menu ends 1B35A, and the clock runs on the next
           1D815 pass. present_play has restarted the window clock past
           NOW, so going on to this pass's elapsed counts would wrap them
           (some 6041 phases, over 377 days, in one 1EF6A call). */
        if (status) {
            present_status(window,0,status);
            return;
        }
    }
    poll_special_voice();
    if (speaking && speech_done()) {
        stop_voice();
        /* 1D61D. A completed line waits for the next talk command. */
        if (play_speaking() && !play_transmitting()) {
            show_plain_talk_command();
            InvalidateRect(window,NULL,FALSE);
        }
    }
    if (transmissions_open() && transmission_busy()) {
        if (paused) last_tick=now;
        unsigned ticks=since(now,last_tick)/5;
        last_tick+=ticks*5ULL;
        if (paused) return;
        time_interrupt(ticks,1);
        int result=transmission_tick(ticks,speaking);
        unsigned sound=transmission_effect();
        if (sound) effect(sound);
        if (result) present_play(window,result);
        else InvalidateRect(window,NULL,FALSE);
        return;
    }
    if (attacking) {
        unsigned delta=since(now,last_tick);
        last_tick=now;
        if (!paused) {
            if (battle_tick(delta,page,palette)<=0) finish_attack(window);
            else InvalidateRect(window,NULL,FALSE);
        }
        return;
    }

    if (book_shown() && book_frame(NULL)) {
        if (!paused) {
            /* 1C108 holds the timed callbacks while the page turns. */
            book_animate(since(now,last_tick));
            InvalidateRect(window,NULL,FALSE);
        }
        last_tick=now;
        return;
    }
    if (book_shown() && visions_clip()==20) {
        static int presented;
        if (!paused) {
            /* 1D815's 1D9D2 runs 10A16 on every pass, here or in the
               routed pass that follows (timer_pass). */
            dispatch_screen_callbacks(since(now,last_tick));
            int result=visions_tick(0);
            if (result<0) present_play(window,result);
        }
        /* 10A23's 1C4DD presents each new frame. */
        if (presented!=movie.shown) {
            presented=movie.shown;
            InvalidateRect(window,NULL,FALSE);
        }
        last_tick=now;
        return;
    }
    if (finale_running()) {
        if (!paused) {
            unsigned delta=since(now,last_tick);
            /* 1C108 holds the timed callbacks while it dissolves. */
            if (!finale_transition()) dispatch_screen_callbacks(delta);
            /* 1541F, the overview that opcode 0E pops up (transition 6).
               Behind the report the markers keep moving (16B34). */
            if (!map_inset_zoom_tick(delta) && finale_on_map()) map_report_tick(page,delta);
            if (finale_tick(delta)<=0) advance_scene(window,0);
            InvalidateRect(window,NULL,FALSE);
        }
        last_tick=now;
        return;
    }
    if (mirror_open() && !paused) {
        dispatch_screen_callbacks(since(now,last_tick));
        last_tick=now;
        static ULONGLONG frame;
        if (since(now,start_ms)/80!=frame) {
            frame=since(now,start_ms)/80;
            mirror_draw(page,palette,since(now,start_ms));
            /* Port redraw: the panel covered the rows of 20C2 or 20B6,
               which 1D397 repaints from the top table. */
            refresh_command_menu();
            InvalidateRect(window,NULL,FALSE);
        }
        return;
    }
    if (play_reporting()) {
        if (!paused) dispatch_screen_callbacks(since(now,last_tick));
        if (!paused && play_report_animating()) {
            int result=play_equipment_tick(since(now,last_tick));
            if (result) { present_play(window,result); return; }
            InvalidateRect(window,NULL,FALSE);
        }
        if (!paused && play_reporting()) {
            int changed=map_report_tick(page,since(now,last_tick));
            if (map_chief_step(page,palette) || changed)
                InvalidateRect(window,NULL,FALSE);
        }
        last_tick=now;
        return;
    }
    if (play_on_map() || globe_open()) {
        if (paused) last_tick=now;
        unsigned ticks=since(now,last_tick)/5;
        last_tick+=5ULL*ticks;
        if (ticks) {
            if (loop_routed()) time_interrupt(ticks,1);
            else {
                /* Port: while a modal operation holds input there is
                   no 1D815 pass to dispatch the clock and callbacks. */
                int result=play_strategy_tick(ticks);
                dispatch_timed_callbacks();
                world.combat_cycle=random_word();
                if (result<0 || session.defeat) present_play(window,result);
                else if (result) InvalidateRect(window,NULL,FALSE);
            }
        }
        /* 1D83E after 1D83B. A report that a map arrow left open keeps
           speaking (1A7C2, from 1D9D2) until 17B58, whatever the screen. */
        if (!paused && map_chief_step(page,palette))
            InvalidateRect(window,NULL,FALSE);
        return;
    }
    /* 1554A. The dispatch inset opens with transition 6. 16B34 stays in
       the list under the overview, which hides the detail markers. */
    if (dispatch_open() && !paused) dispatch_screen_callbacks(since(now,last_tick));
    if (dispatch_open() && !paused && map_inset_zoom_tick(since(now,last_tick)))
        InvalidateRect(window,NULL,FALSE);
    if (destination_open()) {
        if (!paused) dispatch_screen_callbacks(since(now,last_tick));
        if (!paused && play_destination_tick(since(now,last_tick)))
            InvalidateRect(window,NULL,FALSE);
        last_tick=now;
        return;
    }
    if (flying()) {
        if (paused) { last_tick=now; return; }
        unsigned elapsed=since(now,last_tick);
        if (session.flight_updates) {
            /* 1EF6A supplies CE7A. 1D851 advances the film and world. */
            time_interrupt(elapsed/5,0);
            last_tick+=5ULL*(elapsed/5);
            return;
        }
        time_interrupt((unsigned)(now/5-last_tick/5),0);
        last_tick=now;
        int airborne=(world.flight&3)==1;
        int launching=airborne && !session.flight_progress;
        int result=play_flight_tick(elapsed);
        if (launching) {
            /* 12EB2 closes a farewell: 197CF 1A7A5 stop_dialogue_voice;
               1478C 1AC14 stop_digital_audio. */
            if (session.flight_progress) {
                stop_voice();
                effect(0);
            }
        }
        if (result) {
            present_play(window,result);
            if (!play_in_room()) effect(0);
        }
        else InvalidateRect(window,NULL,FALSE);
        return;
    }
    if (!paused && play_in_room() && playing()) {
        unsigned ticks=since(now,last_tick)/5;
        unsigned before=game_time();
        /* 10B45 is dispatched by the room callback list. */
        if (world.battle && ticks) InvalidateRect(window,NULL,FALSE);
        if (ticks && timed_callback_installed(TIMED_HARVESTER))
            InvalidateRect(window,NULL,FALSE);
        unsigned sky_delay=session.sky_delay;
        /* IRQ 0. On a routed room the pass (game_event_loop) runs
           1D831..1D84B, the notifications and the phase's redraw. */
        int routed=loop_routed();
        if (routed) time_interrupt(ticks,1);
        else time_tick(ticks);
        unsigned ripple=ripple_events();
        if (ripple&RIPPLE_SOUND) effect(EFFECT_PANEL);
        if ((ripple&RIPPLE_CHANGED) || sky_delay!=session.sky_delay) InvalidateRect(window,NULL,FALSE);
        last_tick+=5ULL*ticks;
        if (routed) {
            if (message_mosaic_changed()) InvalidateRect(window,NULL,FALSE);
        }
        /* 12B2D poll_location_notifications tests 4774. */
        else if (!session.scripted_scene && !session.defeat) {
            int notification=play_notification();
            if (message_mosaic_changed()) InvalidateRect(window,NULL,FALSE);
            if (notification) {
                present_play(window,notification);
                return;
            }
        }
        if (!routed && before!=game_time()) {
            play_refresh_room();
            InvalidateRect(window,NULL,FALSE);
        }
    } else {
        /* 1D815 runs 1D9D2 on the remaining screens too, where 1A7C2
           moves a speaker's lips. */
        if (!paused && !dispatch_open()) dispatch_screen_callbacks(since(now,last_tick));
        last_tick=now;
    }
    if (closing_action && !paused) {
        if (!portrait_finish_action(since(now,start_ms),page,palette))
            present_play(window,pending_answer<0 ? play_speak(speaker) : play_answer(pending_answer));
        InvalidateRect(window,NULL,FALSE);
        return;
    }
    if (!paused && (play_speaking() || play_flight_remark() || play_actor_menu())) {
        unsigned elapsed=since(now,start_ms);
        int result=portrait_step(elapsed,page,palette);
        int changed=result>0 || portrait_voice_drawn();
        if (changed)
            InvalidateRect(window,NULL,FALSE);
        return;
    }
}

static RECT viewport(HWND window)
{
    RECT r;
    GetClientRect(window,&r);
    int w = r.right, h = r.bottom;
    int aspect = 240;
    if (w * aspect > h * 320)
        w = h * 320 / aspect;
    else
        h = w * aspect / 320;
    int x = (r.right - w)/2, y = (r.bottom - h)/2;
    RECT view = {x,y,x+w,y+h};
    return view;
}

/* The status of a step through an exit. The step into the hall that
   brought a shipment (135E3) runs the delivery before the room shows. */
static void present_move(HWND window,unsigned pending,int status)
{
    if (pending && !world.pending_shipment && world.site==1 && world.room==8 && status>0) {
        last_tick=clock_ms();
        update_shipment(window,last_tick,0);
    } else present_play(window,status);
}


static void move_room(HWND window,int direction)
{
    /* 1DF1E: in the book the arrow keys only move the pointer; its page
       arrows are panel 1E1A, which game_event_loop fires. */
    if (book_open()) return;
    /* 1DF1E. On the maps, the globe and the destination picker the arrow
       keys only move the pointer (input_win.c navigate); no key cycles the
       sites, and the arrows are panels 1CCA and 1DC6, which
       game_event_loop fires. */
    if (play_on_map() || dispatch_open() || destination_open() ||
        globe_open()) return;
    if (playing() && (play_exits() & (1u<<direction))) {
        static const uint16_t move[4]={NEAR_MOVE_UP,NEAR_MOVE_RIGHT,NEAR_MOVE_DOWN,NEAR_MOVE_LEFT};
        stop_voice();
        unsigned pending=world.pending_shipment;
        present_status(window,pending,call_near(move[direction],0)); /* 13F15.. */
    }
}

static void cancel_destination(HWND window)
{
    stop_voice();
    int result=close_destination_picker();
    if (result<0) present_play(window,result);
    last_tick=clock_ms();
    InvalidateRect(window,NULL,FALSE);
}

static int loop_routed(void)
{
    return playing() && !paused && !attacking && !shipment_phase &&
           play_routes_input(closing_action!=0);
}

/* 1F229: a missing loose file copies its name after "File not found:"
   at DS:36B4 and exits through 1003A, which prints [3CBC]. */
static void file_not_found_exit(HWND window,const char *name)
{
    char text[64];
    snprintf(text,sizeof text,"File not found:%s",name);
    MessageBoxA(window,text,"Dune CD",MB_ICONERROR);
    DestroyWindow(window);
}

/* 10E47's load_save_slot CL=FFh (DISPATCH_RESTART), slot 0 (1B3BA adds
   '1'). With 46D9 set 10E51 first plays film 0Dh (event_restore_slot;
   10E57/10E5C clear 46D9 and 47C4 in restore_game). DOS does not ask;
   a missing DUNE37S0.SAV ends the game at 1B3CA read_loose_file. */
static void restart_game(HWND window)
{
    int result=load_save_slot(0xff);
    if (!result || result==DISPATCH_SLOT_FAILED) {
        file_not_found_exit(window,"DUNE37S0.SAV");
        return;
    }
    if (result==DISPATCH_ENTER_LOCATION) change_scene(window,PALACE);
    else if (result==DISPATCH_REDRAW) InvalidateRect(window,NULL,FALSE);
    else present_play(window,result);
}

/* DISPATCH_MUSIC: the driver side of 1AEAF (stop), 1AC6E (1AD5E) and
   1ACBC restart_music_playlist. Their close_menu already put the room
   back (1A541). */
static void start_music(HWND window,unsigned order)
{
    muted=order==MUSIC_OFF;
    if (muted) mute_music();
    else {
        fm_flush();
        music_mode(order,midi_message);
    }
    InvalidateRect(window,NULL,FALSE);
}

/* 1A8BC and 1A83F for 1A553: line 4 of speaker 5. */
static void open_voice_test(void)
{
    open_voice_test_line();
    if (!is_voice_active()) return;
    /* 1A83F opened it as a dialogue stream, which 1A7A5 closes. */
    speaking=hosting_line=1;
    music_mix(1);
}

/* 1A553 play_voice_test (DISPATCH_VOICE_TEST). */
static void play_voice_test(void)
{
    if (testing) return;
    stop_voice();
    play_voice_preview(open_voice_test);
    if (speaking && speech_done()) stop_voice();
}

/* 11707 advance_story_scene (DISPATCH_ADVANCE_SCENE). A scene that
   11771 marked outside a line (a milestone of 1427E, 166EA, 147AA ...)
   starts on its first press. */
static void advance_story_scene(HWND window)
{
    int begin=session.scripted_scene && !finale_running();
    if (!scene_repeat(window,runtime.pointer_x,runtime.pointer_y)) advance_scene(window,begin);
}

/* The presentation of a dispatch status. PENDING is the shipment the
   pass started with (present_move). */
static void present_status(HWND window,unsigned pending,int status)
{
    if (!status || status==DISPATCH_UNPORTED) return;
    if (status==DISPATCH_REDRAW) InvalidateRect(window,NULL,FALSE);
    else if (status==DISPATCH_LOWER_PANEL) lower_panel(window,-1);
    else if (status==DISPATCH_REPEAT_VOICE) repeat_voice(window);
    else if (status==DISPATCH_CLOSE_CONVERSATION) {
        stop_voice();                                  /* 197CF 1A7A5 */
        InvalidateRect(window,NULL,FALSE);
    }
    else if (status==DISPATCH_CLOSE_DESTINATION) cancel_destination(window);
    else if (status==DISPATCH_ENTER_LOCATION) {
        if (mirror_open()) present_play(window,return_from_palace_mirror());
        else change_scene(window,PALACE);
    }
    else if (status==DISPATCH_RESTART) restart_game(window);
    else if (status==DISPATCH_LOAD_MENU || status==DISPATCH_SAVE_MENU)
        save_dialog(window,status==DISPATCH_SAVE_MENU);
    else if (status==DISPATCH_SLOT_FAILED)
        MessageBoxA(window,"Could not access the save slot.","Dune CD",MB_ICONERROR);
    else if (status==DISPATCH_QUIT) DestroyWindow(window);
    else if (status==DISPATCH_OPEN_MIXER) {
        effect(EFFECT_PANEL);
        InvalidateRect(window,NULL,FALSE);
    }
    else if (status==DISPATCH_VOICE_TEST) play_voice_test();
    else if (status==DISPATCH_ADVANCE_SCENE) advance_story_scene(window);
    else if (status==DISPATCH_ATTACK) {
        attacking=battle_begin();
        if (!attacking) finish_attack(window);
        else {
            paused=0;
            last_tick=clock_ms();
            effect(EFFECT_ATTACK);
        }
    }
    else if (status==DISPATCH_MIXER) {
        music_mix(speaking);
        InvalidateRect(window,NULL,FALSE);
    }
    else if (status>=DISPATCH_MUSIC && status<=DISPATCH_MUSIC+MUSIC_OFF)
        start_music(window,(unsigned)(status-DISPATCH_MUSIC));
    else if (status>=DISPATCH_ANSWER && status<=DISPATCH_ANSWER+2) {
        int answer=status-DISPATCH_ANSWER;
        if (!lower_panel(window,answer)) present_play(window,play_answer(answer));
    }
    else present_move(window,pending,status);
}

/* 10EA6 opens the mirror with transition 4 through 1C108, which runs to
   its end before 1D815 reads input or runs a pass again. */
static int mirror_transition_held(void)
{
    return mirror_open() && hud_view_frame(NULL);
}

/* IRQ 1 queues the keys typed during 10EA6's transition in the BIOS
   buffer (40:1E, fifteen keys); int 16h hands them to the loop once
   1C108 returns. The fire keys and Ctrl are the key table's (CE81),
   which input_keyboard and input_fire keep up to date meanwhile. */
static struct { WPARAM key; LPARAM param; } typeahead[15];
static unsigned typeahead_count;

static void queue_typeahead(WPARAM key,LPARAM param)
{
    if (typeahead_count<sizeof typeahead/sizeof *typeahead) {
        typeahead[typeahead_count].key=key;
        typeahead[typeahead_count].param=param;
        ++typeahead_count;
    }
}

static void read_typeahead(HWND window)
{
    if (!typeahead_count || mirror_transition_held()) return;
    unsigned count=typeahead_count;
    typeahead_count=0;
    for (unsigned i=0;i<count;++i)
        SendMessageA(window,WM_KEYDOWN,typeahead[i].key,typeahead[i].param);
}

/* One pass of the loop and the presentation of its status. */
static int run_event_loop(HWND window)
{
    /* 1B37F wait_for_ticks_or_input holds the loop after a save. */
    if (mirror_transition_held() || slot_notice_pending()) return 0;
    unsigned pending=world.pending_shipment;
    int cruise=session.flight_updates && !world.flight_panel_lock;
    int aircraft=cruise && (world.flight&3)==1;
    int status=game_event_loop();
    if (aircraft && !world.flight && flying() && flight_landing_animation())
        effect(EFFECT_LANDING);
    if (cruise && !status) InvalidateRect(window,NULL,FALSE);
    present_status(window,pending,status);
    return status;
}

/* A timer message: the IRQ and the screens the window still drives
   (update_at), then a routed screen's 1D815 passes, whose head runs the
   clock, the timed callbacks and random_word. 1D815 has no tick wait
   (1D820..1D8E3 jmp back at once), so DOS makes as many passes as the
   CPU allows; the port makes one after each 5 ms IRQ tick, so every
   tick meets a pass (timer_pass). */
static void timer_step(HWND window,ULONGLONG now)
{
    uint32_t before=runtime.ticks;
    int strategy=play_on_map() || globe_open();
    int animating=flying() && !session.flight_updates;
    update_at(window,now);
    if (animating) return; /* 1E353 does not dispatch input or callbacks. */
    read_typeahead(window);
    if (!paused && playing() && !shipment_phase && !attacking && game_input()) {
        RECT view=viewport(window);
        unsigned tick=(unsigned)(now/5);
        if (!testing) input_poll(window,view,tick);
        /* Port: the screens still outside 1D815 also show the glide and
           take 1DF56's keypad keys. */
        if (!loop_routed() && (runtime.glide.remaining || input_pointer_keys())) {
            int dx,dy;
            sample_event_input(&dx,&dy);
            if (dx || dy) InvalidateRect(window,NULL,FALSE);
        }
        /* 1D8DA times the held item of a routed screen on its pass. */
        if (loop_routed()) {
            unsigned ticks=runtime.ticks-before;
            int status=run_event_loop(window);
            if (strategy && ticks && (!status || status==DISPATCH_REDRAW)) {
                int result=play_strategy_animate(ticks);
                if (result<0) present_play(window,result);
                else if (result) InvalidateRect(window,NULL,FALSE);
            }
        }
    }
}

static void timer_pass(HWND window,ULONGLONG now)
{
    while (loop_routed() && now>last_tick+5) {
        ULONGLONG at=last_tick+5;
        timer_step(window,at);
        if (last_tick!=at) break; /* a screen that keeps its own clock */
    }
    /* A wait within the pass (1E387 wait_ticks, such as 1361C's 75 ticks
       before a flight remark) moves the clock past NOW, and present_play
       restarts it. A step back in time would wrap every elapsed count. */
    if (last_tick>now) now=last_tick;
    timer_step(window,now);
}

static uint8_t mouse_held; /* the buttons last fed to the driver state */

/* int 33h function 3 for a mouse message: the pointer, which the driver
   keeps inside the screen, and the buttons. */
static void mouse_input(HWND window,WPARAM key,LPARAM param)
{
    RECT view=viewport(window);
    if (IsRectEmpty(&view)) return;
    int x=((short)LOWORD(param)-view.left)*320/(view.right-view.left);
    int y=((short)HIWORD(param)-view.top)*200/(view.bottom-view.top);
    mouse_held=(uint8_t)((key&MK_LBUTTON ? 1 : 0)|(key&MK_RBUTTON ? 2 : 0));
    set_pointer_input(x,y,mouse_held);
}

/* A mouse message on a routed screen. DOS reads the driver's current
   state on each pass (1DF1E int 33h function 3), so a move only updates
   that state for the next timer pass. A change of the buttons, or a
   drag, runs a pass at once (port), so a press and release between two
   ticks are both seen and a dragged handle follows. The window holds the capture while a button is down, so
   the release reaches the loop. */
static int loop_mouse(HWND window,WPARAM key,LPARAM param)
{
    uint8_t held=mouse_held;
    int status=0;
    mouse_input(window,key,param);
    if (mouse_held!=held || mouse_held) status=run_event_loop(window);
    if (key&(MK_LBUTTON|MK_RBUTTON)) {
        if (GetCapture()!=window) SetCapture(window);
    } else if (GetCapture()==window) ReleaseCapture();
    return status;
}

static void click(HWND window,LPARAM param)
{
    if (attacking) { finish_attack(window); return; }
    if (!playing()) {
        change_scene(window,scene_index()+1);
        return;
    }
    /* 1949F finish_portrait_gesture runs to its end before DOS reads the
       mouse again. */
    if (closing_action) return;
    RECT view = viewport(window);
    POINT p = {(short)LOWORD(param),(short)HIWORD(param)};
    if (!PtInRect(&view,p)) return;
    int x = (p.x-view.left)*320/(view.right-view.left);
    int y = (p.y-view.top)*200/(view.bottom-view.top);
    runtime.pointer_x=(int16_t)x;
    runtime.pointer_y=(int16_t)y;
    int button=hud_press_control(page,x,y,(uint16_t)(clock_ms()/5));
    if (button&HUD_REPEAT) SetCapture(window);
    if (button&HUD_PRESSED) InvalidateRect(window,NULL,FALSE);
    if (session.inventory_open && y<152) {
        /* 15C76. The report rect DBE0 and the stored panel DBE2 never
           overlap, so trying 17E97 first and then 17EB8 is the same test. */
        int r=play_remove_equipment(x,y);
        if (!r) r=play_add_equipment(x,y);
        if (r) present_play(window,r);
        return;
    }
    if (play_in_room() && x>24 && x<69 && y>=155 && y<=176) {
        present_status(window,0,call_near(NEAR_OPEN_BOOK,1));
        return;
    }
    /* 1D90A on the room's 1F0E and the conversation's 1F7E, for a press
       that game_event_loop left DISPATCH_UNPORTED. */
    if (play_in_room() || (play_actor_menu() && !play_reporting())) {
        unsigned pending=world.pending_shipment;
        int status=dispatch_room_or_companion_click(x,y);
        if (status) {
            present_status(window,pending,status);
            return;
        }
    }
    /* A compass click has priority over advancing the current line. */
    if (play_speaking() || play_exits()) {
        int arrow=arrow_at(x,y);
        if (arrow>=0) {
            move_room(window,arrow);
            return;
        }
        if (plan_at(x,y)) {
            /* Port: the speech screens show the room again first. */
            if (!play_in_room() && !play_room()) present_play(window,-1);
            else present_status(window,0,call_near(NEAR_OPEN_PLAN,1));
            return;
        }
    }
    if (finale_running()) {
        if (!scene_repeat(window,x,y)) advance_scene(window,0);
        return;
    }
    if (play_speaking()) {
        int row=command_row(x,y);
        /* 1D445 on the rows of 1FFE outside the routed conversation. */
        if (play_choice_pending() && row>=0) {
            present_status(window,0,call_near(NEAR_ROW(row),1));
            return;
        }
        /* 1D42F..1D445. Row 0 (144 or 159) and the screen advance the
           line. The actor's other rows run their command at once, and
           an empty or disabled row does nothing. */
        if (row<=0) {
            talk(window);
            return;
        }
        if (!menu[row] || (menu[row]&COMMAND_DISABLED)) return;
    }
    int row=command_row(x,y);
    if (row>=0 && (menu[row]&COMMAND_DISABLED)) return;
    if (flying()) return;
    /* 1D445: a row of a table that 1D397 drew runs the table's handler. */
    if (row>=0 && runtime.menu_rows) {
        present_status(window,0,call_near(NEAR_ROW(row),1));
        return;
    }
    if (row>=0) return;
    int direction=arrow_at(x,y);
    if (direction>=0) move_room(window,direction);
}

static unsigned pixels[320*200];

/* Port: present an indexed snapshot of the 1C08E front page so the
   front-page overlays and 10314 vertical offset never mutate HNM deltas. */
static const uint8_t *front_snapshot(const uint8_t *back)
{
    static uint8_t front[320*200];
    memcpy(front,back,sizeof front);
    return front;
}

static void paint(HWND window)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(window,&ps);
    BITMAPINFO info = {0};
    RECT view = viewport(window);
    int x = view.left, y = view.top;
    int w = view.right-x, h = view.bottom-y;
    RECT r;
    GetClientRect(window,&r);
    const uint8_t *visible=front_snapshot(page);
    /* 1C0F4. Port: GDI has no VGA DAC. Publish at the paint boundary,
       keeping a stable palette for this paint. */
    static unsigned dac[256];
    publish_palette(dac,palette,page,visible);
    for (int i=0;i<64000;++i)
        pixels[i]=dac[visible[i]];
    const uint8_t *outline=play_on_map() ? map_popup_frame() : play_equipment_frame();
    if ((dispatch_open() || finale_running()) && !outline) outline=map_inset_zoom_frame();
    if (globe_open()) outline=globe_panel_frame();
    if (play_actor_menu() && !play_reporting() && get_active_menu_table()==MENU_CONVERSATION) outline=portrait_zoom_view();
    const unsigned *view_colors;
    const uint8_t *transition=hud_view_frame(&view_colors);
    if (!transition) transition=book_frame(&view_colors);
    if (transition) {
        for (int i=0;i<64000;++i) pixels[i]=view_colors[transition[i]];
    } else if (shipment_phase) {
        for (int i=0;i<64000;++i) pixels[i]=shipment_palette[shipment_page[i]];
    } else if (outline) {
        for (int i=0;i<320*152;++i) pixels[i]=dac[outline[i]];
    } else if (play_in_room()) message_mosaic(pixels);
    const uint8_t *moving=menu_motion_frame();
    if (moving && !transition && !shipment_phase)
        for (int i=0;i<320*48;++i) pixels[320*152+i]=dac[moving[i]];
    int notice=paused && runtime.pause_notice;
    if (notice) {
        /* 1DE7B draws on the visible page only. 1DF07 restores the panel
           from the game state, so the indexed page is left unchanged. */
        static uint8_t front[64000];
        const unsigned *colors=transition ? view_colors : shipment_phase ? shipment_palette : dac;
        draw_pause_notice(front);
        for (int row=159;row<200;++row)
            for (int col=92;col<228;++col) pixels[320*row+col]=colors[front[320*row+col]];
    }
    /* Port: enhancement, map_zoom_win.c: a zoomed map paints itself. */
    int zoomed=map_zoom_begin(!transition && !shipment_phase);
    if (!zoomed && !transition && !shipment_phase) map_zoom_overlay(pixels); /* Port: enhancement */
    if (map_zoom_title_changed()) set_title(window,window_title);            /* Port: enhancement */
    int cx,cy;
    if (!notice && !transition && !shipment_phase && runtime.cursor_visible>=0 && playing() && !rescue_sun_running() && !rescue_running() && input_position(window,view,&cx,&cy)) {
        unsigned cmd=play_actor_menu() && !play_reporting() ?
                     conversation_hover(cx,cy) : room_command(cx,cy);
        if (!moving && !attacking && !book_replaying() &&
            !finale_running() && !session.scripted_scene && !runtime.menu_rows)   /* 1D50F owns DCE7 */
            highlight_command(pixels,cx,cy,cmd);
        if (zoomed) map_zoom_cursor(window,view,cx,cy,hud_cursor_shape(cx,cy)); /* Port: enhancement */
        else hud_cursor(pixels,cx,cy,hud_cursor_shape(cx,cy));
    }
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 320;
    info.bmiHeader.biHeight = -200;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc,COLORONCOLOR);
    if (!zoomed || !map_zoom_present(dc,view,pixels,dac))   /* Port: enhancement */
        StretchDIBits(dc,x,y,w,h,0,0,320,200,pixels,&info,DIB_RGB_COLORS,SRCCOPY);
    ExcludeClipRect(dc,x,y,x+w,y+h);
    FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
    EndPaint(window,&ps);
}

static void toggle_fullscreen(HWND window)
{
    if (!fullscreen) {
        MONITORINFO monitor = {sizeof(MONITORINFO)};
        GetMonitorInfoA(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);
        RECT r = monitor.rcMonitor;
        GetWindowPlacement(window,&placement);
        SetWindowLongPtrA(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
        SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,
                     SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrA(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
        SetWindowPlacement(window,&placement);
        SetWindowPos(window,NULL,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    fullscreen = !fullscreen;
}

static void pause_movie(void)
{
    if (paused) {
        ULONGLONG duration=clock_ms()-pause_ms;
        start_ms+=duration;
    } else {
        pause_ms = clock_ms();
    }
    audio_pause(!paused);
    if (!paused && midi) midiOutReset(midi);
    paused = !paused;
}

/* CE80. 1B205 clears it for a Book film and 11692 for the rest of the
   program once the end credits begin; before the game the keys are the
   introduction's. */
static void feed_pause_enabled(void)
{
    runtime.pause_enabled=(uint8_t)(scene_index()>=PALACE && !intro_active() &&
                                    !book_replaying() && !(finale_running() && credits));
}

static LRESULT dispatch_window_event(HWND window,UINT message,WPARAM key,LPARAM param)
{
    /* The passes whose dispatch is still click()'s sample the mouse too;
       1D886's hover is update_at's. */
    if ((message==WM_KEYDOWN || message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) &&
        mirror_transition_held()) {
        if (message==WM_KEYDOWN) queue_typeahead(key,param);
        return 0;
    }
    /* 1E353 and 12E02 block the event loop. Keep the mouse driver
       current, including the release of the picker press. */
    if (playing() && flying() && !session.flight_updates) {
        if (message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN || message==WM_LBUTTONUP ||
            message==WM_RBUTTONDOWN || message==WM_RBUTTONUP) {
            int di,cx;
            mouse_input(window,key,param);
            /* Port: consume the release through 1DB4C so a new press
               immediately after pose 33 is not mistaken for a hold. */
            sample_event_input(&di,&cx);
            if (message==WM_LBUTTONUP) hud_release_control(page);
            if (!(key&(MK_LBUTTON|MK_RBUTTON)) && GetCapture()==window) ReleaseCapture();
            return 0;
        }
        if (message==WM_CAPTURECHANGED && (HWND)param!=window) {
            int di,cx;
            mouse_held=0;
            set_pointer_input(runtime.pointer_x,runtime.pointer_y,0);
            sample_event_input(&di,&cx);
            hud_release_control(page);
            return 0;
        }
    }
    if ((message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN || message==WM_LBUTTONUP ||
         message==WM_RBUTTONDOWN || message==WM_RBUTTONUP) && playing() && !loop_routed() &&
        !slot_notice_pending()) {
        int di,cx;
        mouse_input(window,key,param);
        sample_event_input(&di,&cx);
    }
    if (message==WM_KEYDOWN || message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) {
        if (hud_view_frame(NULL) || book_frame(NULL)) {
            book_cancel();
            hud_view_cancel();
            InvalidateRect(window,NULL,FALSE);
        }
        if (!loop_routed()) runtime.message_time=(uint16_t)runtime.ticks; /* Port: outside 1D893 */
        /* 1B37F: any input ends the wait after a save. */
        if (slot_notice_pending()) {
            present_status(window,0,finish_slot_notice(0x12c));
            return 0;
        }
        if (shipment_phase) { update_shipment(window,clock_ms(),1); return 0; }
        /* The console's Cancel is its row (129D4); no key closes it. */
        if (transmissions_open() && transmission_busy() &&
            (message!=WM_KEYDOWN || (key!='P' && key!=VK_F11 && key!=VK_F2))) { /* Port: enhancement, F2 */
            stop_voice();
            return 0;
        }
    }
    switch (message) {
    case WM_PAINT: paint(window); return 0;
    case WM_TIMER: {
        ULONGLONG now=clock_ms();
        timer_handled=now;
        timer_pass(window,now);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE:
        /* Port: the letterbox moves with the size (fullscreen included). */
        InvalidateRect(window,NULL,FALSE);
        return 0;
    case WM_SYSKEYDOWN:
        /* Port: Alt+Enter toggles borderless fullscreen, as F11 does. */
        if (key==VK_RETURN && (param & (1L<<29))) {
            if (!(param & (1L<<30))) toggle_fullscreen(window);
            return 0;
        }
        break;
    case WM_SYSCHAR:
        /* Port: eat Alt+Enter's character so DefWindowProc does not beep. */
        if (key=='\r' && (param & (1L<<29))) return 0;
        break;
    case WM_LBUTTONDOWN:
        /* A press whose handler the port has not routed yet goes on to
           click(); hud_press_control a second time is the same press. */
        if (loop_routed()) {
            if (loop_mouse(window,key,param)==DISPATCH_UNPORTED) click(window,param);
        } else click(window,param);
        return 0;
    case WM_RBUTTONUP:
        if (loop_routed()) loop_mouse(window,key,param);
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED: {
        /* SetCapture on the window that already holds capture still
           sends this message. A drag started by that press continues. */
        if (message==WM_CAPTURECHANGED && (HWND)param==window) return 0;
        if (loop_routed()) {
            /* A lost capture lets go of the buttons the driver held. */
            if (message==WM_LBUTTONUP) loop_mouse(window,key,param);
            else {
                set_pointer_input(runtime.pointer_x,runtime.pointer_y,0);
                mouse_held=0;
                run_event_loop(window);
            }
            if (hud_release_control(page)) InvalidateRect(window,NULL,FALSE);
            return 0;
        }
        if (hud_release_control(page)) InvalidateRect(window,NULL,FALSE);
        if (message==WM_LBUTTONUP && GetCapture()==window) ReleaseCapture();
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(param)==HTCLIENT && playing()) {
            POINT p;
            RECT bounds=viewport(window);
            GetCursorPos(&p);
            ScreenToClient(window,&p);
            SetCursor(PtInRect(&bounds,p) ? NULL : LoadCursor(NULL,IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSELEAVE:
        InvalidateRect(window,NULL,FALSE);
        return 0;
    case WM_MOUSEMOVE:
        {   /* 1DF1E keeps DC36/DC38 at the pointer for 1D50F. */
            RECT view=viewport(window);
            POINT p={(short)LOWORD(param),(short)HIWORD(param)};
            if (PtInRect(&view,p)) {
                runtime.pointer_x=(int16_t)((p.x-view.left)*320/(view.right-view.left));
                runtime.pointer_y=(int16_t)((p.y-view.top)*200/(view.bottom-view.top));
            }
        }
        if (loop_routed()) loop_mouse(window,key,param);
        if (playing()) {
            TRACKMOUSEEVENT track={sizeof track,TME_LEAVE,window,0};
            TrackMouseEvent(&track);
            InvalidateRect(window,NULL,FALSE);
        }
        return 0;
    case WM_RBUTTONDOWN:
        if (loop_routed()) {
            loop_mouse(window,key,param);
            return 0;
        }
        if (attacking) { finish_attack(window); return 0; }
        if (destination_open()) cancel_destination(window);
        else if (finale_running()) advance_scene(window,0);
        else if (!flying() && !defeat_open()) change_scene(window,scene_index()-(play_in_room() && !playing())); return 0;
    case WM_KEYDOWN:
        if (param & (1L<<30)) return 0;
        /* F1 (this help), F2 (enhancements) and F11 (fullscreen) are
           the window's. */
        if (key==VK_F1) {
            int resume = !paused;
            if (resume) pause_movie();
            MessageBoxA(window,"Mouse    Point; left button acts, right button as in DOS\n"
                "Keypad / arrows    Move the pointer to the next target\n"
                "Ctrl + keypad / arrows    Move the pointer freely\n"
                "Space / Enter    Left button at the pointer\n"
                "P    Pause, then any key but Esc to resume\n"
                "Esc    Skip the introduction\n"
                "Any key    Skip a film or a wait\n"
                "Ctrl + V    Add the films to the Book (DOS, once)\n"
                "F2    Enhancements on or off (port addition)\n"
                "With enhancements, strategy map:\n"
                "Wheel    Zoom in and out\n"
                "Right / middle drag    Pan the map\n"
                "Arrow keys    Pan the map (the keypad still moves the pointer)\n"
                "Left drag    Pick a group of troops; Esc clears it\n"
                "F11 / Alt+Enter    Fullscreen",
                "Dune CD - Controls",MB_OK);
            if (resume) pause_movie();
            return 0;
        }
        if (key==VK_F2) { toggle_enhancements(window); return 0; } /* Port: enhancement */
        if (key==VK_F11) { toggle_fullscreen(window); return 0; }
        /* 1DF1E and 1DD63 poll 1DE7B with the key held; CE80 is clear
           in the opening, whose keys input_win.c gives to 1DD63. */
        if (key=='P') { feed_pause_enabled(); pause_game(); return 0; }
        /* The rest of the keyboard is DOS's: the pointer keys and fire
           (input_win.c), Ctrl+V (1D820) and Escape in a film. */
        if (attacking) { finish_attack(window); return 0; }
        if (play_flight_remark() || defeat_open()) return 0;
        if (running_sequence()) {
            if (finale_running()) advance_scene(window,0);
            return 0;
        }
        return 0;
    }
    return DefWindowProcA(window,message,key,param);
}

/* 1D323 requests the animated change for submenus. A plain refresh
   (including More) only redraws the current list. The 1C108 full-page
   effects and HNM player each own their presentation while active. */
/* The window's key for menu_changed: the room or flight, the options panel's
   1AD6, the dispatch inset
   (1D316's slides only), the console the room shows from 1283A, the
   obituary's 20A2, the globe's 2562, the picker's 1AC8 or the map's 1A9E. */
enum {
    SCREEN_CONSOLE=-2, SCREEN_INSET=-3, SCREEN_DEFEAT=-4, SCREEN_GLOBE=-5,
    SCREEN_DESTINATION=-6, SCREEN_MAP=-7, SCREEN_SPEECH=-8, SCREEN_ACTOR=-9,
    SCREEN_OPTIONS=-10, SCREEN_ROOM=0, SCREEN_FLIGHT=1
};
static int menu_screen(void)
{
    if (options_open()) return SCREEN_OPTIONS;
    if (transmissions_open()) return SCREEN_CONSOLE;
    if (defeat_open()) return SCREEN_DEFEAT;
    if (globe_open()) return SCREEN_GLOBE;
    if (destination_open()) return SCREEN_DESTINATION;
    if (dispatch_open()) return SCREEN_INSET;
    if (play_speaking()) return SCREEN_SPEECH;
    if (play_actor_menu()) return SCREEN_ACTOR;
    return play_map_screen() ? SCREEN_MAP : play_in_flight() ? SCREEN_FLIGHT : SCREEN_ROOM;
}

static int menu_changed(int previous,const unsigned *commands)
{
    int requested=play_menu_transition(); /* 1D316 from 15CDA */
    if (!playing() || shipment_phase || movie.data || transmission_busy() ||
        hud_view_frame(NULL) || book_frame(NULL)) return 0;
    if (requested) return 1;
    int current=menu_screen();
    if (previous==current && !memcmp(commands,menu,sizeof menu)) return 0;
    /* 1A7B1 rewrites only the first row of 1F7E when a local actor
       stops speaking, so his menu does not slide in again. */
    if (previous==SCREEN_SPEECH && play_actor_menu() && !play_reporting()) return 0;
    switch (current) {
    case SCREEN_CONSOLE:
        return 1;
    case SCREEN_OPTIONS:
    case SCREEN_DEFEAT: case SCREEN_ACTOR:
    case SCREEN_DESTINATION:
        return previous!=current || current==SCREEN_OPTIONS;
    case SCREEN_ROOM:
        return previous==SCREEN_OPTIONS || previous==SCREEN_ACTOR ||
               previous==SCREEN_CONSOLE;
    case SCREEN_SPEECH:
        return previous==SCREEN_CONSOLE || previous==SCREEN_ROOM;
    /* The strategy screens slide only on 1D316's request (1D280): the
       site menus, the inset and the inventory are show_command_menu's. */
    default:
        return 0;
    }
}

static LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM key,LPARAM param)
{
    if (input_ignore_mouse(message)) return 0;
    /* Port: enhancement, map_zoom_win.c: the wheel, the middle drag and
       the zoomed map's pointer in 1x coordinates. */
    if (map_zoom_message(window,viewport(window),message,key,&param)) return 0;
    if (message==WM_DESTROY) menu_motion_cancel();
    input_keyboard(message,key,param);
    /* A fire key released during the pause still releases the button. */
    if (message!=WM_KEYDOWN && input_fire(window,viewport(window),message,key,param)) return 0;
    if (message==WM_KEYDOWN && input_fire(window,viewport(window),message,key,param)) return 0;
    if (message==WM_KILLFOCUS || message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN ||
        message==WM_RBUTTONDOWN || ((message==WM_KEYDOWN || message==WM_KEYUP) &&
        playing() && !paused && game_input() && !shipment_phase && !attacking)) {
        if (input_message(window,viewport(window),message,key,param)) return 0;
    }
    int input=message==WM_KEYDOWN || message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN;
    int delivery=message==WM_TIMER && transmissions_open() && transmission_busy();
    if ((!input && !delivery) || !playing())
        return dispatch_window_event(window,message,key,param);

    /* A fresh input finishes the visual change and addresses the new
       menu. Keep the game, voice and portrait clocks independent. */
    int previous=menu_screen();
    unsigned commands[5];
    memcpy(commands,menu,sizeof commands);
    menu_motion_capture(page);
    LRESULT status=dispatch_window_event(window,message,key,param);
    if (menu_changed(previous,commands) && menu_motion_begin(page,movie.data!=NULL)) {
        menu_tick=clock_ms();
        InvalidateRect(window,NULL,FALSE);
    } else menu_motion_cancel();
    return status;
}

#ifdef DUNE_WINDOW_TEST
int window_campaign(HWND);
#ifdef DUNE_AUDIO_TEST
void observe_audio_wait(void);
void window_start_ride(HWND window) { present_play(window,event_worm()); }
#endif
/* The waits move the window clock on, as the real wait_tick does. */
void window_real_waits(int on)
{
    real_waits=on;
}
void window_elapse(HWND window,unsigned ticks)
{
    ULONGLONG now=last_tick+5ULL*ticks;
    if (now>test_clock) test_clock=now;
    timer_pass(window,now);
}
#endif

/* 1E594 opens DUNE.DAT from the current directory. Port: beside dune.exe
   first, so the program drops in among the DOS files. */
static int open_data(void)
{
    char path[MAX_PATH];
    DWORD length = GetModuleFileNameA(NULL,path,sizeof path);
    char *slash = length && length < sizeof path ? strrchr(path,'\\') : NULL;
    if (slash && (size_t)(slash+1-path)+sizeof "DUNE.DAT" <= sizeof path) {
        strcpy(slash+1,"DUNE.DAT");
        if (archive_open(path)) {
            strcpy(data_path,path);
            return 1;
        }
    }
    strcpy(data_path,"DUNE.DAT");
    return archive_open("DUNE.DAT");
}

/* Exercise cursor selection through the resized client area. */
/* A left press and release at screen pixel X,Y, each one pass. */
static void test_press(HWND window,int x,int y)
{
    RECT view=viewport(window);
    int px=view.left+(x*(view.right-view.left)+319)/320;
    int py=view.top+(y*(view.bottom-view.top)+199)/200;
    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px,py));
    SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(px,py));
}

static int test_room_click(HWND window,unsigned command,int row)
{
    RECT view=viewport(window);
    if (menu[row]!=command) return 0;
    for (int y=0;y<152;++y)
        for (int x=0;x<320;++x) {
            unsigned cmd=room_command(x,y);
            if (cmd!=command) continue;
            int k=(160+8*row)*320+93;
            pixels[k]=palette[243];
            highlight_command(pixels,x,y,cmd);
            if (page[k]!=243 || pixels[k]!=palette[250] || palette[250]==palette[243]) return 0;
            int px=view.left+(x*(view.right-view.left)+319)/320;
            int py=view.top+(y*(view.bottom-view.top)+199)/200;
            SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px,py));
            SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(px,py));
            return 1;
        }
    return 0;
}

/* A press on command row ROW, as a DOS player clicks it. */
static void test_row(HWND window,int row)
{
    test_press(window,160,163+8*row);
}

/* A press on the room panel's exit arrow DIRECTION (0 up .. 3 left). */
static void test_exit(HWND window,int direction)
{
    for (int y=152;y<200;++y)
        for (int x=0;x<320;++x)
            if (arrow_at(x,y)==direction) {
                test_press(window,x,y);
                return;
            }
}

/* The waits of the loops DOS runs without game_event_loop (play.c
   wait_irq): IRQ 0 is the window clock. The page is painted and the
   music runs, but no game_event_loop reads input, so keys and clicks are
   dropped, and the game's timer pass waits; a make code or mouse press
   is kept for 1DD63 (skip_input). The smoke test simulates the tick. */
static HWND wait_window;
#ifdef DUNE_WINDOW_TEST
enum { simulated_waits=1 }; /* The window tests simulate the tick, as the smoke test does. */
#else
enum { simulated_waits=0 };
#endif
static int wait_skip, credits_cue;

static void wait_film_audio(int phase)
{
    if (phase==BOOK_STOP_MUSIC) {                     /* 1B1F2 */
        music_stop();
        if (fm_enabled) fm_flush();
    } else if (phase==BOOK_START_SOUND) {
        if (!testing) start_voice();
    } else if (phase==BOOK_STOP_SOUND) stop_voice(); /* 1B21E */
}

/* The window tests' and the smoke test's keys in the opening: COUNT
   presses of make code SCAN, each DELAY ticks into a wait of the
   opening without a pending key. */
static uint8_t opening_scan;
static unsigned opening_presses, opening_delay, opening_wait;

static void script_opening_keys(uint8_t scan,unsigned count,unsigned delay)
{
    opening_scan=scan;
    opening_presses=count;
    opening_delay=delay;
    opening_wait=0;
}

#ifdef DUNE_WINDOW_TEST
/* The window tests' opening keys: COUNT presses of SCAN, one in each
   wait without a pending key. */
void window_opening_keys(uint8_t scan,unsigned count)
{
    script_opening_keys(scan,count,1);
}

void window_play_opening(HWND window,uint8_t scan,unsigned count)
{
    window_opening_keys(scan,count);
    play_opening(window);
}
#endif

static void press_opening_key(void)
{
    if (!opening_presses || !intro_active() || runtime.scan_code) return;
    if (++opening_wait<opening_delay) return;
    runtime.scan_code=opening_scan;
    opening_wait=0;
    --opening_presses;
}

/* 1DED6 and 1DEE0 spin while IRQ 1 sets the keys and IRQ 0 moves CE7A:
   a turn is one key or one tick. The mouse is ignored; F2 and F11 are
   the window's. The window tests post the keys first: without one the
   pause lets go and pause_stuck tells. */
static void pause_tick(void)
{
    for (;;) {
        MSG msg;
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                runtime.pause_key=0;                    /* Port: closing lets go */
                runtime.scan_code=0x39;
                return;
            }
            if (msg.message==WM_KEYDOWN || msg.message==WM_KEYUP) {
                if (msg.message==WM_KEYDOWN && msg.wParam==VK_F11) toggle_fullscreen(msg.hwnd);
                else if (msg.message==WM_KEYDOWN && msg.wParam==VK_F2) { /* Port: enhancement */
                    if (!(msg.lParam&(1L<<30))) toggle_enhancements(msg.hwnd);
                } else input_keyboard(msg.message,msg.wParam,msg.lParam);
                return;
            }
            /* Port: Alt+Enter toggles fullscreen in the pause as F11 does. */
            if (msg.message==WM_SYSKEYDOWN && msg.wParam==VK_RETURN &&
                (msg.lParam&(1L<<29)) && !(msg.lParam&(1L<<30))) {
                toggle_fullscreen(msg.hwnd);
                return;
            }
            if ((msg.message>=WM_KEYFIRST && msg.message<=WM_KEYLAST) ||
                (msg.message>=WM_MOUSEFIRST && msg.message<=WM_MOUSELAST) ||
                msg.message==WM_TIMER) continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (testing || simulated_waits || !wait_window) {
            pause_stuck=1;
            runtime.pause_key=0;
            runtime.scan_code=0x39;
            return;
        }
        ULONGLONG now=clock_ms();
        if (now-last_tick>=5) {
            last_tick+=5;
            time_interrupt(1,1);
            InvalidateRect(wait_window,NULL,FALSE);
            UpdateWindow(wait_window);
            return;
        }
        Sleep(1);
    }
}

static void wait_tick(void)
{
    if (pause_active()) {
        pause_tick();
        return;
    }
    /* Port: closing the window leaves the opening through Escape. */
    if (quitting && intro_active()) runtime.scan_code=1;
    /* 10E77 starts with 1AD50 play_credits_music. */
    if (rescue_running()) {
        if (!credits_cue) {
            credits_cue=1;
            soundtrack();
        }
    } else credits_cue=0;
    if (testing || simulated_waits || !wait_window) {
#ifdef DUNE_AUDIO_TEST
        observe_audio_wait();
#endif
        press_opening_key();
        time_interrupt(1,1);
#ifdef DUNE_WINDOW_TEST
        /* window_real_waits: the window clock runs on as below. */
        if (testing && real_waits) {
            last_tick+=5;
            if (test_clock<last_tick) test_clock=last_tick;
        }
#endif
        return;
    }
    press_opening_key();
    for (;;) {
        MSG msg;
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) {
                quitting=1;
                PostQuitMessage((int)msg.wParam);
                if (paused) return;
                break;
            }
            /* IRQ 1 takes the pause key in any wait; 1DD63 pauses. */
            if ((msg.message==WM_KEYDOWN || msg.message==WM_KEYUP) && msg.wParam=='P') {
                feed_pause_enabled();
                input_keyboard(msg.message,msg.wParam,msg.lParam);
                continue;
            }
            if ((book_replaying() || ui.opening || (event_clip_running() && world.flight==10) || play_input_wait()==WAIT_SKIP) &&
                (msg.message==WM_KEYUP || (msg.message==WM_KEYDOWN && !(msg.lParam&(1L<<30)))))
                input_keyboard(msg.message,msg.wParam,msg.lParam);
            if (input_ignore_mouse(msg.message)) continue;
            if ((book_replaying() || ui.opening || (event_clip_running() && world.flight==10) || play_input_wait()==WAIT_SKIP) &&
                (msg.message==WM_LBUTTONDOWN || msg.message==WM_RBUTTONDOWN ||
                 msg.message==WM_MBUTTONDOWN)) wait_skip=1;
            if ((msg.message>=WM_KEYFIRST && msg.message<=WM_KEYLAST) ||
                (msg.message>=WM_MOUSEFIRST && msg.message<=WM_MOUSELAST) ||
                msg.message==WM_TIMER) continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        ULONGLONG now=clock_ms();
        if (paused && play_input_wait()) {
            last_tick=music_time=now;
            Sleep(1);
            continue;
        }
        if (special_voice_active) poll_special_voice();
        else if (speaking) refill_voice_buffer(); /* 1A9B9 during waits */
        if (fm_enabled) fm_pump(0);
        else if (midi && !muted) music_tick((unsigned)(now-music_time));
        music_time=now;
        if (now-last_tick>=5) {
            last_tick+=5;
            time_interrupt(1,1);
            InvalidateRect(wait_window,NULL,FALSE);
            UpdateWindow(wait_window);
            return;
        }
        Sleep(1);
    }
}

/* 1AB45 play_special_voice. 1AB5F protects dialogue (DC2B), so a
   fresh narrator cue can replace the destination prompt still queued. */
static void wait_voice(unsigned id)
{
    narrate(special_voice,id);
}

/* 1ABB6 is_voice_active. */
static int wait_voice_active(void)
{
    poll_special_voice();
    return speaking && !speech_done();
}

/* 1DD63's keyboard, pointer and joystick tests. */
static int wait_skip_input(void)
{
    int skip=wait_skip;
    wait_skip=0;
    if (skip) return 1;
    return !testing && !simulated_waits && wait_window &&
           GetForegroundWindow()==wait_window && input_stick_press();
}

/* Port: 19EFD starts before 135A9, and 14801 lets the queued blocks
   drain during takeoff; 19B8B stops a worm farewell. */
static void wait_departure_voice(int start)
{
    if (testing) return;
    stop_voice();
    if (start) start_voice();
}

/* 1AC30 release_sound_loop for SN6. */
static void release_takeoff(void)
{
    if (!testing) release_sound_loop();
}

/* 1AC30, for 118CF when leaving a location. */
static void release_location_loop(void)
{
    if (!testing) release_sound_loop();
}

/* 1DE89 and 1DF01: the window's films and audio stop with the game. */
static void wait_pause(int on)
{
    if (!on!=!paused) pause_movie();
    if (!on) last_tick=clock_ms();
    if (wait_window) InvalidateRect(wait_window,NULL,FALSE);
}

static const PlayWaits window_waits={wait_tick,wait_voice,wait_voice_active,wait_skip_input,
                                     wait_departure_voice,release_takeoff,release_location_loop,soundtrack,
                                     wait_film_audio,effect,stop_voice,wait_pause};

/* 1B999 present_clip_rectangle in 1B98E: the globe view goes on the
   screen at once, so 1BA9E's steps are each seen. Port: a step stays up
   for one presentation interval (15 ms) at least. */
static void present_globe_view(void)
{
    static ULONGLONG shown;
    if (testing || !wait_window) return;
    ULONGLONG now=clock_ms();
    if (now-shown<15) Sleep((DWORD)(15-(now-shown)));
    InvalidateRect(wait_window,NULL,FALSE);
    UpdateWindow(wait_window);
    shown=clock_ms();
}

static void remove_smoke_saves(const char *base)
{
    char path[MAX_PATH]; WIN32_FIND_DATAA found; HANDLE find;
    snprintf(path,sizeof path,"%s/*",base);
    find=FindFirstFileA(path,&found);
    if (find!=INVALID_HANDLE_VALUE) {
        do {
            if (found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) continue;
            snprintf(path,sizeof path,"%s/%s",base,found.cFileName);
            DeleteFileA(path);
        } while (FindNextFileA(find,&found));
        FindClose(find);
    }
    RemoveDirectoryA(base);
}

/* 1E76A's loader. Port: every digital index is the WinMM driver; music
   index 6 (DNMID) or --midi opens the MIDI mapper, the others the FM
   synthesizer, falling back to MIDI. The heap always has room. */
static int force_midi;
static unsigned music_index;

static void load_sound_driver(int music,unsigned index)
{
    if (music) music_index=index;                       /* E57B */
}

static unsigned open_sound_driver(int music,uint16_t port)
{
    (void)port;
    if (!music) {                                        /* 3989 */
        if (!audio_probe()) return 0;
        speech_set_driver(audio_speech_driver());
        return MIXER_DEVICE|MIXER_GAIN|MIXER_PAN;
    }
    fm_enabled=!force_midi && music_index!=6 && fm_open();  /* 396D */
    music_use_fm(fm_enabled);
    int available=fm_enabled || !midiOutOpen(&midi,MIDI_MAPPER,0,0,CALLBACK_NULL);
    unsigned bits=fm_enabled ? MIXER_DEVICE|MIXER_GAIN|MIXER_PAN :
                  available ? MIXER_DEVICE|MIXER_GAIN : 0;
    return bits<<8;
}

static int sound_memory(void) { return 1; }             /* E851 */
static void release_sound_driver(int music) { (void)music; }
static void sound_memory_fatal(void) { }                /* F131 */

static const SoundPlatform window_sound={ load_sound_driver,open_sound_driver,sound_memory,
                                          release_sound_driver,sound_memory_fatal };

/* Port shims for 1E594's DOS and hardware services. The window and its
   device contexts open later in WinMain, input_win reads the joystick
   (1EA32) and pointer (honouring NOM at 1E62B) from Win32 messages,
   Windows timers replace the PIT, and archive reads are buffered. */
static void open_video(void) { }                         /* 1E5DF..1E613 */
static void calibrate_stick(void) { }                    /* 1E627 */
static void init_mouse(void) { }                         /* 1E62F */
static void install_timer(void) { }                      /* 1E632 */
static void init_resource_cache(void) { }                /* 1E635 */
static void attach_video_timer(unsigned flags) { (void)flags; } /* 1E640 */
static void set_cursor_bounds(unsigned ax,unsigned bx,unsigned cx,unsigned dx)
{
    (void)ax; (void)bx; (void)cx; (void)dx;              /* 1E659 */
}

/* Port: DUNE.CFG beside DUNE.DAT over the startup defaults, except in
   the tests. A saved language that will not load gives way to the
   command line's. */
static int load_settings(void)
{
    uint8_t language=runtime.language;
    if (!testing && settings_open(data_path)) settings_load();
    if (text_language(runtime.language)) return 1;
    runtime.language=language;
    return text_language(language);
}

#ifndef DUNE_WINDOW_TEST
/* Port: enhancement. --enhanced or /enhanced among the arguments, which
   1E4AD passes over as an unknown word. */
static int enhanced_switch(const char *args)
{
    for (const char *at=args;at && *at;) {
        while (*at==' ' || *at=='\t') ++at;
        size_t length=strcspn(at," \t");
        if ((length==10 && !_strnicmp(at,"--enhanced",10)) ||
            (length==9 && !_strnicmp(at,"/enhanced",9))) return 1;
        at+=length;
    }
    return 0;
}
#endif

/* 10000. Port: WinMain supplies the PSP tail and the message loop. */
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR args,int show)
{
    WNDCLASSEXA wc = {sizeof wc};
    RECT r = {0,0,960,720};
    MSG msg = {0};
    (void)previous;
    SetProcessDPIAware();
    parse_command_line(args);                         /* 1E4AD */
    testing=!strcmp(args,"--smoke-test");
    force_midi=!strcmp(args,"--midi");
#ifndef DUNE_WINDOW_TEST
    if (!testing) enhancements_command_line(enhanced_switch(args)); /* Port: enhancement */
#endif
    SystemPlatform system={ open_data,open_video,calibrate_stick,init_mouse,install_timer,
                            init_resource_cache,attach_video_timer,set_cursor_bounds,
                            testing ? NULL : &window_sound };
    if (!init_system(&system) ||                      /* 1E594 */
        !init_game_data(testing ? 42 : (unsigned short)(GetTickCount64()/55)) || /* 100B0 */
        !load_settings()) {
        MessageBoxA(NULL,"Could not load DUNE.DAT. Put dune.exe beside it.",
                    "Dune CD",MB_ICONERROR);
        archive_close();
        return 1;
    }
    set_new_game_location();
    char smoke_base[MAX_PATH]="";
    if (!testing) {
        if (launch_options.saves[0]) slots_open_directory(launch_options.saves);
        else slots_open(data_path);
    }
    else {
        /* The smoke test plays from a new game, so 1B3B0's restart reads the
           DUNE37S0.SAV that game start writes; keep it out of the real saves. */
        char smoke_data[MAX_PATH+16], temp[MAX_PATH];
        DWORD n=GetTempPathA(sizeof temp,temp);
        if (!n || n>=sizeof temp) strcpy(temp,".\\");
        snprintf(smoke_base,sizeof smoke_base,"%sdune-smoke-%lu",temp,GetCurrentProcessId());
        CreateDirectoryA(smoke_base,NULL);
        snprintf(smoke_data,sizeof smoke_data,"%s/DUNE.DAT",smoke_base);
        slots_open(smoke_data);
    }
    wc.hInstance = instance;
    wc.lpfnWndProc = window_proc;
    wc.hCursor = LoadCursor(NULL,IDC_ARROW);
    /* Port: icon resource 1 from src/dune.rc. Test builds have none and keep the default. */
    wc.hIcon = (HICON)LoadImageA(instance,MAKEINTRESOURCEA(1),IMAGE_ICON,
        GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),0);
    wc.hIconSm = (HICON)LoadImageA(instance,MAKEINTRESOURCEA(1),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0);
    wc.lpszClassName = "DuneCD";
    if (!RegisterClassExA(&wc)) return 1;
    AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
    int left=CW_USEDEFAULT, top=CW_USEDEFAULT, width=r.right-r.left, height=r.bottom-r.top;
    RECT work;
    /* Port: open with the picture's shape (viewport's 4:3), as large as
       fits in half the work area each way, centred. The tests keep 960x720. */
    if (!testing && SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0)) {
        int aspect=240;
        int cw=(work.right-work.left)/2, ch=(work.bottom-work.top)/2;
        if (cw*aspect > ch*320) cw=ch*320/aspect;
        else ch=cw*aspect/320;
        RECT client={0,0,cw,ch};
        AdjustWindowRect(&client,WS_OVERLAPPEDWINDOW,FALSE);
        width=client.right-client.left;
        height=client.bottom-client.top;
        left=work.left+(work.right-work.left-width)/2;
        top=work.top+(work.bottom-work.top-height)/2;
    }
    HWND window = CreateWindowA(wc.lpszClassName,"Dune CD",WS_OVERLAPPEDWINDOW,
        left,top,width,height,NULL,NULL,instance,NULL);
    if (!window) return 1;
    wait_window=window;
    play_set_waits(&window_waits);
    globe_set_present(present_globe_view);
    int palace=!strcmp(args,"--palace");
    if (palace) change_scene(window,PALACE);
#ifdef DUNE_WINDOW_TEST
    if (testing) {
#ifdef DUNE_AUDIO_TEST
        testing=0; /* Run normal playback against the test audio device. */
        speech_set_driver(audio_speech_driver());
        mixer_devices(MIXER_DEVICE|MIXER_GAIN|MIXER_PAN,0);
        allocate_digital_buffer();
#endif
        int result=window_campaign(window);
        DestroyWindow(window);
        play_reset();
        scene_close();
        text_close();
        game_shutdown();
        archive_close();
        slots_close();
        remove_smoke_saves(smoke_base);
        return !result;
    }
#endif
    if (testing) {
        unsigned aircraft=world.sites[0].equipment[1];
        int ok=ui.opening!=0;
        /* Enter leaves the montage and then the credits 400 ticks into
           each; the prologue runs its slides to the end. */
        script_opening_keys(0x1c,2,400);
        play_opening(window);
        ok &= !intro_active();
        ok &= playing() && world.room == 10 && !ui.opening;
        ok &= world.sites[0].equipment[1]==aircraft+1;
        ok &= test_room_click(window,120,2);
        ok &= play_speaking() && script_data[0x112] == 0xa0 && menu[0]==159;
        ok &= menu[2]==149 && menu[3]==148; /* 1F7E stays up while Leto speaks. */
        unsigned cursor=session.next_line;
        SendMessageA(window,WM_KEYDOWN,'V',0);
        ok &= play_speaking() && cursor==session.next_line;
        test_row(window,0);
        ok &= play_speaking() && menu[0]==159;
        test_row(window,3);          /* 148, 197CF */
        ok &= play_in_room();
        /* 1AEE1 and 1AEFA finish both waits before the press returns. */
        uint16_t book_start=(uint16_t)runtime.ticks;
        unsigned book_delay=world.panel_frame*8u+DISSOLVE_MS/5;
        test_press(window,46,165);   /* the book item, 1AED6 */
        ok &= book_shown() && !book_frame(NULL) && world.panel_frame==0;
        ok &= (uint16_t)(runtime.ticks-book_start)>=book_delay;
        update_at(window,last_tick+880);
        ok &= !book_frame(NULL);
        /* 2032 with row 0 selected; the arrow keys only move the pointer. */
        ok &= get_active_menu_table()==MENU_BOOK && menu[0]==(0x8000|227) && menu[4]==228;
        SendMessageA(window,WM_KEYDOWN,VK_RIGHT,0);
        SendMessageA(window,WM_KEYUP,VK_RIGHT,0);
        ok &= book_shown() && !book_frame(NULL);
        /* 1B1AF's two ten-tick arrows and 1B02C's fold finish before
           the press returns. */
        book_start=(uint16_t)runtime.ticks;
        test_press(window,53,173);   /* 1E1A's next arrow, 1AFB5 */
        ok &= !book_frame(NULL);
        ok &= (uint16_t)(runtime.ticks-book_start)>=20+BOOK_FOLD_MS/5;
        for (int i=0;i<81 && visions_clip()!=20;++i)
            test_press(window,53,173);
        /* 109F5 starts the film's clock inside the turn, so 10A16
           catches up one frame per 1D815 pass after it. */
        ok &= book_shown() && visions_clip()==20 && movie.shown>=1 && menu[4]==228;
        int credits_shown=movie.shown;
        timer_pass(window,last_tick+5);
        ok &= movie.shown==credits_shown+1 && !ui.book_clip_item.flags;
        test_press(window,53,173);   /* nothing past the credits */
        ok &= book_shown() && visions_clip()==20;
        test_press(window,31,173);   /* the previous arrow, 1AFC7 */
        ok &= book_shown() && !movie.data && visions_clip()!=20;
        test_press(window,160,80);   /* a view press does nothing */
        ok &= book_shown() && visions_clip()!=20;
        test_row(window,4);          /* Close, 1B18B */
        ok &= !book_shown() && menu[0]==152;
        for (int i=0;i<400 && hud_view_frame(NULL);++i) update_at(window,last_tick+5);
        test_row(window,0);          /* 152, 1186B into the map */
        ok &= hud_view_frame(NULL)!=NULL;
        update_at(window,last_tick+40);
        ok &= hud_view_frame(NULL)!=NULL;
        int map_site=selected_site;
        SendMessageA(window,WM_KEYDOWN,VK_RIGHT,0);
        SendMessageA(window,WM_KEYUP,VK_RIGHT,0);
        ok &= hud_view_frame(NULL)==NULL;
        /* 1DF1E: an arrow key only moves the pointer on the map. */
        ok &= play_on_map() && selected_site==map_site;
        test_press(window,45,178);   /* the globe item 1AE6, 1B8C6 */
        ok &= globe_open() && !globe_results_shown();
        SendMessageA(window,WM_KEYDOWN,VK_RIGHT,0);
        SendMessageA(window,WM_KEYUP,VK_RIGHT,0);
        test_row(window,1);
        ok &= globe_results_shown();
        test_row(window,0);          /* 1BC81 zooms back to the map */
        ok &= play_on_map();
        test_row(window,0);          /* 99, 1186B back to the room */
        ok &= play_in_room() && world.room==10;
        SetWindowPos(window,NULL,0,0,850,430,SWP_NOMOVE|SWP_NOZORDER);
        RECT view = viewport(window);
        int x = view.left + (view.right-view.left)*289/320;
        int y = view.top + (view.bottom-view.top)*177/200;
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        ok &= world.room == 5;
        test_exit(window,3);
        ok &= playing() && world.room == 10;
        test_exit(window,2);
        ok &= world.room == 4;
        ok &= test_room_click(window,121,2);
        ok &= play_speaking() && speaker==1 && palette[0]==0 && play_exits()==5;
        cursor=session.next_line;
        /* Jessica's room has no east exit. Do not advance the line. */
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        ok &= play_speaking() && speaker==1 && session.next_line==cursor;
        x=view.left+(view.right-view.left)*274/320;
        y=view.top+(view.bottom-view.top)*186/200;
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        ok &= play_in_room() && speaker==-1 && world.room==7 && palette[0]==0;
        for (int i=0;i<2;++i) test_exit(window,2);
        ok &= world.room==1;
        {
            /* 1DE7B ignores keys until the pause key is released, keeps
               waiting after Escape and consumes the key that resumes.
               The pause runs within the key's message, so the keys go
               in first. */
            static uint8_t before[64000];
            memcpy(before,page,sizeof before);
            PostMessageA(window,WM_KEYDOWN,'P',1<<30);
            PostMessageA(window,WM_KEYDOWN,VK_DOWN,0);
            PostMessageA(window,WM_KEYUP,VK_DOWN,0);
            PostMessageA(window,WM_KEYUP,'P',0);
            PostMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            PostMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(x,y));
            PostMessageA(window,WM_KEYDOWN,VK_ESCAPE,0);
            pause_stuck=0;
            SendMessageA(window,WM_KEYDOWN,'P',0);
            ok &= pause_stuck && !paused && !pause_active() && !runtime.pause_notice;
            PostMessageA(window,WM_KEYUP,'P',0);
            PostMessageA(window,WM_KEYDOWN,VK_DOWN,0);
            pause_stuck=0;
            SendMessageA(window,WM_KEYDOWN,'P',0);
            ok &= !pause_stuck && !paused && !runtime.scan_code && world.room==1 &&
                  play_in_room() && !memcmp(before,page,sizeof before);
            SendMessageA(window,WM_KEYUP,VK_DOWN,0);
        }
        /* Explore: Take an ornithopter (167, 142E9), then a press on
           the picker away from every site sets the course (1450E). */
        ok &= test_room_click(window,167,1) && destination_open();
        int explored=0;
        for (int py=46;py<133 && !explored;++py)
            for (int px=82;px<240 && !explored;++px)
                if (!flight_pick(px,py) && flight_course(px,py)==64) {
                    test_press(window,px,py);
                    explored=1;
                }
        ok &= explored && flying() && heading==64 && world.exploration;
        /* The picker and launch have already consumed over 768 IRQ ticks. */
        timer_pass(window,last_tick+3299);
        ok &= flying() && !session.flight_progress && !session.flight_updates;
        timer_pass(window,last_tick+1);
        ok &= flying() && session.flight_progress==1 && session.flight_updates==0xff;
        timer_pass(window,last_tick+5);
        ok &= session.flight_progress==2;
        ULONGLONG movement_start=last_tick;
        timer_pass(window,movement_start+3839);
        ok &= session.flight_progress==2;
        timer_pass(window,movement_start+3840);
        ok &= session.flight_progress==3;
        ok &= menu[0]==172 && menu[1]==88 && !menu[2];
        for (int row=0;row<2;++row) {
            int k=(160+8*row)*320+93;
            pixels[k]=palette[243];
            highlight_command(pixels,160,163+8*row,0);
            ok &= page[k]==243 && pixels[k]==palette[250] && palette[250]!=palette[243];
        }
        unsigned course=world.bearing;
        ok &= flight_control_at(262,176)==0 && flight_control_at(287,176)==2;
        /* The grey arrows only move the pointer (1DF1E). */
        SendMessageA(window,WM_KEYDOWN,VK_LEFT,0);
        SendMessageA(window,WM_KEYUP,VK_LEFT,0);
        ok &= world.bearing==course;
        /* 1D72's side items 14AD0 and 14AD7 turn on the press; the release
           fires them again with no button down. */
        test_press(window,262,176);
        ok &= world.bearing==(uint8_t)(course-4) && world.latitude_fraction==128;
        test_press(window,287,176);
        ok &= world.bearing==course;
        /* The viewport 1BFE that 14F1A enabled toggles the map (1941D,
           19444); the centre item 14F09 keeps the course. */
        unsigned map_flag=session.flight_map;
        test_press(window,100,100);
        ok &= session.flight_map==(map_flag^128);
        test_press(window,100,100);
        ok &= session.flight_map==map_flag;
        test_press(window,274,176);
        ok &= world.bearing==course && flying();
        unsigned origin=world.longitude, stock=world.sites[0].equipment[1];
        test_row(window,2);          /* an empty row */
        ok &= flying();
        test_row(window,1);          /* 88, the picker */
        ok &= destination_open() && menu[0]==163 && (world.flight&3)==1;
        test_row(window,0);          /* Cancel 163 */
        ok &= flying() && world.exploration && world.longitude==origin;
        test_row(window,1);
        ok &= destination_open();
        int rerouted=0;
        for (int py=46;py<133 && !rerouted;++py)
            for (int px=82;px<240 && !rerouted;++px)
                if (flight_pick(px,py)==1) {
                    uint16_t ticks=(uint16_t)runtime.ticks;
                    rerouted=play_choose_destination(px,py);
                    /* 1450E's nine 30-tick flashes, without a voice. */
                    ok &= (uint16_t)(runtime.ticks-ticks)==270;
                }
        ok &= rerouted==1;
        ok &= flying() && travel_destination()==1 && !world.exploration &&
              world.longitude==origin && session.flight_progress==3 && world.sites[0].equipment[1]==stock;
        ok &= flight_control_at(262,176)==-1 && flight_control_at(287,176)==-1;
        ok &= menu[0]==169 && menu[1]==88 && !menu[2];
        test_row(window,0);          /* 169 */
        ok &= world.site==1;
        ok &= world.mode==128 && !world.flight && !session.flight_updates;
        change_scene(window,PALACE);
        /* Take an ornithopter, then click Carthag-Tuek directly in the
           resized cockpit. A detour into the map used to eat the click. */
        ok &= test_room_click(window,167,1);
        ok &= destination_open() && menu[0]==163 && !menu[1] && !menu[3] && !menu[4];
        int picked=0;
        for (int py=46;py<133 && !picked;++py)
            for (int px=82;px<240 && !picked;++px)
                if (flight_pick(px,py)==13 && flight_pick(px,py-1)==13) {
                    x=view.left+(px*(view.right-view.left)+319)/320;
                    y=view.top+(py*(view.bottom-view.top)+199)/200;
                    ok &= world.flight==4 && world.panel_frame==10;
                    uint16_t ticks=(uint16_t)runtime.ticks;
                    SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
                    SendMessageA(window,WM_LBUTTONUP,0,MAKELPARAM(x,y));
                    /* 1450E's flashes, then 14745's ten poses of 8 ticks. */
                    ok &= (uint16_t)(runtime.ticks-ticks)==270+10*8;
                    picked=1;
                }
        ok &= picked && world.panel_frame==0;
        ok &= flying() && travel_destination()==13;
        ok &= play_destination_voice()==0x2d1;
        timer_pass(window,last_tick+3300);
        ok &= flying() && menu[0]==169 && menu[1]==88;
        test_row(window,1);
        ok &= destination_open() && session.flight_progress==2;
        test_row(window,0);          /* Cancel 163 */
        /* 1D851 also runs on the picker press. 14769 zeroed 4729
           and CE7A was already past 300h. Cancel must not step again. */
        ok &= flying() && travel_destination()==13 && session.flight_progress==2;
        test_row(window,0);          /* 169 */
        ok &= world.mode==128 && world.site==13 && !world.flight;
        change_scene(window,PALACE);
        session.defeat=3;
        timer_pass(window,clock_ms()); /* 10D8E to the defeat menu. */
        ok &= defeat_open() && menu[3]==149;
        test_row(window,3);
        ok &= defeat_open() && test_voice_active();
        test_row(window,2);
        ok &= defeat_open() && menu[0]==184;
        test_row(window,1);
        ok &= defeat_open() && menu[0]==186;
        test_row(window,0);
        ok &= play_in_room() && !session.defeat && world.site==1;
        /* 14078: the move into 3002h jumps to 116FC (play_move). */
        session.display_flags=0;
        world.current_view=0;
        ok &= actors_relocate(0x3002,0x280)==1 && world.stage==200;
        finale_enter();
        present_play(window,1);
        ok &= finale_running();
        script_opening_keys(1,1,1);  /* Escape leaves the opening. */
        for (int i=0;i<80 && finale_running();++i) {
            /* Opcode 12's 1C108 dissolve reads no key until it ends. */
            if (finale_transition()) finale_tick(DISSOLVE_MS);
            SendMessageA(window,WM_KEYDOWN,VK_ESCAPE,0);
        }
        ok &= playing() && !intro_active() && world.stage==0;
        DestroyWindow(window);
        scene_close();
        text_close();
        game_shutdown();
        archive_close();
        slots_close();
        remove_smoke_saves(smoke_base);
        return !ok;
    }
    if (fm_enabled) fm_pump(0);
    ShowWindow(window,show);
    SetTimer(window,1,15,NULL);
    if (!palace) play_opening(window);
    while (GetMessageA(&msg,NULL,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        /* Port: enhancement, map_zoom_win.c. Windows posts WM_TIMER only
           when no input or paint is pending, and a zoomed paint takes long
           enough that a moving mouse always has the next move queued: the
           clock, and with it the music's feed (fm_pump), would stop until
           the mouse rests. Late by TIMER_OVERDUE, the tick runs here. */
        if (map_zoom_shown() && clock_ms()-timer_handled>=TIMER_OVERDUE)
            SendMessageA(window,WM_TIMER,1,0);
    }
    stop_voice();
    finale_close();
    intro_close();
    audio_close();
    slots_close();
    music_close();
    fm_close();
    if (midi) {
        midiOutReset(midi);
        midiOutClose(midi);
    }
    play_reset();
    scene_close();
    text_close();
    game_shutdown();
    archive_close();
    return (int)msg.wParam;
}


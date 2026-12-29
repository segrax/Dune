#ifndef DUNE_PLAY_H
#define DUNE_PLAY_H
#include "dialogue.h"
#include "world.h"

int play_routes_input(int closing_action);
int play_in_flight(void);
int flying(void);
extern int selected_site, speaker;
extern unsigned menu[5];
void play_new(void);
int initial_game_view(void);
void enable_outdoor_sky(void);
int options_open(void);
unsigned play_location_commands(unsigned commands[5]);
int play_room(void);
/* 1980C, the ground tail of 197CF close_conversation. */
int play_close_room_conversation(void);
void save_entry_view(void);
void present_entry_view(unsigned previous);
int play_refresh_room(void);
int enter_location(void);
int finish_location_entry(void);
int redraw_after_wait(void);
int play_aircraft(int x,int y);
int play_speak(int actor);
int play_repeat(void);
int play_notification(void);
int play_react(const DialogueLine *reaction);
unsigned play_exits(void);
int play_move(int direction);
/* After a move that captured the shipment, the host runs it, then this
   room reaction (135E3). */
int play_shipment_reaction(void);
int play_follow(void);
int play_troop_command(unsigned command);
int orders_menu_open(void);
int play_globe(int results, int direction);
int update_globe_commands(void);
int select_globe_results(int results);
int turn_globe(int direction,uint8_t buttons);
int centre_globe(void);
int play_globe_map(int x,int y);
/* The globe (record 2562), its results (DD02) and the zoom into the map. */
int globe_open(void);
int globe_results_shown(void);
/* 1BC81 open_map_from_globe. */
int open_map_from_globe(void);
int play_map(int selection);
/* The port's redraws of the strategy map that DOS does not route through
   15A9A (the inset drag): the menu stack keeps its top. */
int play_map_refresh(void);
int play_strategy_animate(unsigned ticks);
unsigned play_strategy_flags(void);
int refresh_map_or_globe_after_phase(void);
int redraw_changed_map(void);
int play_strategy_tick(unsigned ticks);
int play_overlay(int cycle);
/* 1D8A0 for the strategy map's direction panel 1CCA. */
int play_panel_press(int x,int y);
int play_depart(int site);
unsigned play_destination_voice(void);
int play_fly(void);
/* 15C76 and the rows of the site menus 20DA and 20E6. */
/* Handlers of the input records 1A9E and 1AAC and of the map panel,
   called by call_near with the buttons DC35; the pointer is DC36/DC38. */
int left_click_map(uint8_t buttons);
int right_click_troop_summary(uint8_t buttons);
int finish_overview_drag(uint8_t buttons);
int move_overview_outline(uint8_t buttons);
int pick_dispatch_site(uint8_t buttons);
int recenter_active_map(uint8_t buttons);
int scroll_map_north(uint8_t buttons);
int scroll_map_east(uint8_t buttons);
int scroll_map_south(uint8_t buttons);
int scroll_map_west(uint8_t buttons);
/* Port: enhancement. The scroll's redraw at a given detail centre (a
   report open ends, as at 18850); 1 redrawn, 0 not on the map, -1
   failed. */
int play_map_recentre(uint16_t lon,int lat);
/* Port: enhancement. 1542F's redraw of the dispatch inset at a given
   centre; 1 redrawn, 0 no dispatch inset, -1 failed. */
int play_inset_recentre(uint16_t lon,int lat);
int open_globe_screen(uint8_t buttons);
int find_prospector_troop(uint8_t buttons);
int return_to_game_view(uint8_t buttons);
/* 1D316 requested by 15CDA; read once, for 1D280. */
int play_menu_transition(void);
int play_site_command(unsigned command);
int play_site_menu(void);
/* 150DB and 150EA, the row handlers of 20DA and 20E6. */
int fly_to_site_popup(void);
int ride_to_site_popup(void);
int play_worm(void);
int play_launch(void);
int take_ornithopter(void);
int play_destination(void);
int prepare_transport_view(void);
int close_destination_picker(void);
int play_continue_flight(void);
int play_pan(int direction);
/* Port: enhancement. play_pan's redraw of the picker at a given centre;
   1 redrawn, 0 no picker, -1 failed. */
int play_destination_recentre(uint16_t lon,int lat);
int play_destination_hover(int x,int y);
int play_destination_tick(unsigned elapsed);
/* The picker: 212E with the close 4415 and the record 1AC8. */
int destination_open(void);
/* 1450E to its end, 1474B included: the status of the screen it leaves. */
int play_choose_destination(int x,int y);
/* The window's side of the loops DOS runs without game_event_loop
   (1450E): TICK returns once IRQ 0 has moved CE7A (time_interrupt), with
   the screen painted and input dropped meanwhile; SPECIAL_VOICE and
   VOICE_ACTIVE are 1AB45 and 1ABB6. Without them the tick is simulated
   and there is no voice device. */
typedef struct {
    void (*tick)(void);
    void (*special_voice)(unsigned id);
    int (*voice_active)(void);
    /* 1DD72..1DD9C: new mouse or joystick press since the last poll. */
    int (*skip_input)(void);
    /* Port: play the buffered prefix of 19EFD, or stop it at 19B8B. */
    void (*departure_voice)(int start);
    /* Port: 1AC30 on the takeoff sample at 1483C and 14813. */
    void (*release_takeoff)(void);
    void (*release_loop)(void); /* Port: release the current 1AC30 loop. */
    void (*scene_music)(void); /* Port: 1AD5E through the active audio driver. */
    void (*film_audio)(int phase);
    void (*effect)(unsigned id);
    void (*stop_voice)(void);  /* 1AC14 stop_digital_audio and 1ADED. */
    /* Port: 1DE89 and 1DF01, the window's films and audio stop with
       1DE7B's pause and start again after it. */
    void (*pause)(int on);
} PlayWaits;
void play_set_waits(const PlayWaits *platform);
const PlayWaits *play_get_waits(void);
/* 1ABA3: a voice is streaming ([3821h] nonzero). 1AB15 starts effect AL. */
int play_voice_streaming(void);
void play_effect(unsigned id);
/* 1AB45 play_special_voice and 1AC14 stop_digital_audio. */
void play_special_voice(unsigned id);
void stop_digital_audio(void);
/* 1E393/1E3A5 one IRQ 0 tick, 1E387 wait_ticks, 1DD63 check_skip_input
   and 1E353 call_with_minimum_delay, for the loops above. */
void wait_irq(void);
void wait_for_voice(void);
void wait_special_voice(void);
void wait_ticks(unsigned ticks);
/* 1181E rewind_panel_animation. */
int rewind_panel_animation(void);
int retract_panel_over_saved_strip(void);
enum { WAIT_PAUSE=1, WAIT_SKIP=2 };
int play_input_wait(void);
/* Port: set the mode of play_input_wait, returning the previous one. */
int play_set_input_wait(int mode);
int wait_for_ticks_or_input(unsigned ticks);
int wait_for_music_cue(uint16_t cue);
int check_skip_input(void);
int consume_escape_key(void);
/* 1DE4E clear_pending_key. */
void clear_pending_key(void);
int call_with_minimum_delay(void (*bp)(void),unsigned ticks);
int play_explore(int bearing);
extern int heading;
int play_resume(void);
/* 1F92 or 1F9E over the flight's 1F0E. */
int play_flight_remark(void);
int play_farewell(void);
int play_change_destination(void);
int play_flight_command(unsigned command);
/* 150A5 and 150C4, the course rows 2200 and 2204 of 1F0E. */
int play_back_to_start(void);
int play_towards_nearest(void);
int play_skip_flight(void);
int play_resume_flight_view(void);
int play_toggle_flight_map(void);
int play_flight_step(void);
int play_flight_tick(unsigned elapsed);
/* 14F0C on the 1D851 event pass and the 14F09 panel press. */
int update_flight_view(void);
void play_options(void);
void draw_options(void);
int close_options(void);
/* 1AC3A: the 201A row flags and the selected row (FFh none). */
uint8_t prepare_music_options(void);
void present_defeat_menu(void);
int wait_until_evening(void);
int wait_until_morning(void);
/* 118EE open_palace_plan and 119FC close_palace_plan, the plan's close
   handler. */
int open_palace_plan(uint8_t buttons);
int close_palace_plan(void);
/* 1AEDE open_book. */
int open_book(void);
/* 1B18B close_book: back to the game view through 11877. */
int close_book(void);
int book_open(void);
int book_shown(void);
enum { BOOK_STOP_MUSIC, BOOK_START_SOUND, BOOK_STOP_SOUND };
void book_film_audio(int phase);
void play_release_loop(void);
void play_worm_sound(int release);
int book_replaying(void);
int play_mirror(void);
int return_from_palace_mirror(void);
/* The palace mirror is the room with 20C2 on the menu stack (10F05). */
int mirror_open(void);
/* The transmission console over the room. */
int transmissions_open(void);
/* The obituary's defeat menu (10E2D). */
int defeat_open(void);
/* 1C8FB, 10D45, 13723, 10E77 or the story scene running over the base
   state (play.c). */
int play_sequence(void);
/* The room view, without the mirror, the console or the obituary. */
int play_in_room(void);
int play_messages(int read);
int play_read(unsigned row);
/* 1B8E, the direction panel: 255..295 by 162..192. */
enum { PANEL_LEFT=255, PANEL_TOP=162, PANEL_WIDTH=40, PANEL_HEIGHT=30 };
int finish_transmission(const uint8_t panel[PANEL_HEIGHT][PANEL_WIDTH]);
int play_message_line(void);
int play_transmitting(void);
int play_dispatch(int selection);
int play_route(int command);
int play_dispatch_pick(int site);
int play_dispatch_legend(void);
int play_send_troop(void);
/* Port: enhancement, map_zoom_win.c. Troop ID sent to SITE as a send
   would (play_send_troop), from the strategy map: 1 sent, 0 not. */
int play_group_move(unsigned id,int site);
/* The Cancel row (D2E2) and the close strip of the dispatch inset. */
int play_dispatch_cancel(void);
/* 18751, 1824D and 17D68: the close handlers of the chief menus, the
   dispatch inset menus and the inventory menu 2012, run by call_near. */
void close_chief_report_menu(void);
/* 11762 after a story scene that ended on the map. */
int play_restore_troop_contact(void);
int close_dispatch_inset(void);
int close_inventory_menu(void);
int play_contact(unsigned after);
int play_reporting(void);
/* 479E: a phrase is up in the room or the report. */
int play_speaking(void);
/* The dispatch inset 212E/2136 (close 824D) over a report or the map. */
int dispatch_open(void);
int play_map_screen(void);
int play_on_map(void);
int play_actor_menu(void);
/* Rows 82 and 83 of the report menus: 8770 (2122) or 8763 (210A). */
int play_end_report(void);
int close_report_or_return_to_game(void);
/* Row 163 (D2E2) of 214A. */
void update_troop_command_flags(const Troop *t);
void play_actor_commands(unsigned id);
int play_next_report(void);
int play_marker(int x,int y);
int play_equipment(unsigned index);
/* 17E97 and 17EB8: a click in the carried or the stored panel. */
int play_remove_equipment(int x,int y);
int play_add_equipment(int x,int y);
int play_report_animating(void);
int play_equipment_tick(unsigned elapsed);
const uint8_t *play_equipment_frame(void);
int play_fight(void);
int record_dialogue_reply(int accept);
int play_answer(int accept);
int play_choice_pending(void);
void play_more(void);
void play_reset(void);
#endif

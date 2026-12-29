#ifndef DUNE_DISPATCH_H
#define DUNE_DISPATCH_H
#include <stdint.h>
#include "world.h"

/* Command menu tables (DS offsets) and their close handlers (CS offsets),
   as the DOS installers pass them in BP and BX. */
enum {
    MENU_ROOM=0x1f0e, MENU_CONVERSATION=0x1f7e, MENU_GEAR=0x2012,
    MENU_SCENE_DIALOGUE=0x1fae, MENU_SCENE=0x1fba,
    MENU_FLY_SITE=0x20da, MENU_RIDE_SITE=0x20e6, MENU_STRATEGY=0x20f2,
    MENU_CHIEF=0x210a, MENU_DISTANT_CHIEF=0x2122, MENU_INSET=0x212e,
    MENU_PROSPECTOR_INSET=0x2136, MENU_SPECIAL_CHIEF=0x214a,
    MENU_ORDERS_JOB2=0x215a, MENU_ORDERS_GROUP0=0x216e, MENU_ORDERS_GROUP1=0x2182,
    MENU_ORDERS_JOB5=0x219a, MENU_ORDERS_GROUP2=0x21a6,
    MENU_CHOICE=0x1ffe, MENU_MIRROR=0x20c2, MENU_BOOK=0x2032,
    MENU_GLOBE=0x204a, MENU_GLOBE_HOVER=0x2062,
    MENU_TRANSMISSION_LIST=0x1fc2, MENU_TRANSMISSION=0x1ff2, MENU_EXIT=0x20b6,
    MENU_OPTIONS=0x201a, MENU_MUSIC_ORDER=0x206a,
    MENU_SIGHTING=0x1f92, MENU_DANGER=0x1f9e, MENU_SAVE=0x207a, MENU_LOAD=0x208a,
    MENU_DEFEAT=0x20a2
};
enum {
    CLOSE_NONE=0x0f66, CLOSE_INSET=0x824d, CLOSE_SITE=0x5f91,
    CLOSE_CHIEF=0x8751, CLOSE_GEAR=0x7d68, CLOSE_PLAN=0x19fc,
    CLOSE_CONVERSATION=0x97cf, CLOSE_DESTINATION=0x4415,
    CLOSE_TRANSMISSION=0x2997, CLOSE_MIXER=0xa541,
    CLOSE_FLIGHT_VIEW=0x4abe, CLOSE_SLOTS=0xb2b3
};
/* Input handler records (DS offsets) that 1D95E stores in 2570. */
enum {
    INPUT_MAP=0x1a9e, INPUT_INSET=0x1aac, INPUT_PLAN=0x1aba,
    INPUT_DESTINATION=0x1ac8, INPUT_MIXER=0x1ad6, INPUT_GLOBE=0x2562,
    INPUT_IDLE=0x2572
};
/* Handler words that call_near routes to C. */
enum {
    NEAR_NULLSUB=0x0f66, NEAR_RETN=0xd917, NEAR_CLOSE_MENU=0xd2e2,
    NEAR_NEXT_PAGE=0xd423, NEAR_FIRST_PAGE=0xd429,
    NEAR_ROW4=0xd42f, NEAR_ROW3=0xd434, NEAR_ROW2=0xd439, NEAR_ROW1=0xd43e, NEAR_ROW0=0xd443,
    /* The palace mirror 20C2 (10EA6) and the exit menu 20B6. */
    NEAR_OPEN_MIRROR=0x0ea6, NEAR_LEAVE_MIRROR=0x0eb9, NEAR_RESTART_GAME=0x0e47,
    NEAR_LOAD_MENU=0xb29e, NEAR_SAVE_MENU=0xb28c,
    NEAR_SAVE_SLOT=0xb35a, NEAR_LOAD_SLOT=0xb3b0, NEAR_EXIT_MENU=0x0e3e,
    NEAR_QUIT=0x003a,
    /* The mixer: the room's 9Eh row, the record 1AD6 and 201A, 206A. */
    NEAR_OPEN_MIXER=0xa3f0, NEAR_MIXER_PRESS=0xa576, NEAR_MIXER_RELEASE=0xa5aa,
    NEAR_MIXER_DRAG=0xa5df, NEAR_MUSIC_OFF=0xaeaf, NEAR_MUSIC_RELATIVE=0xac6e,
    NEAR_MUSIC_ORDER=0xac7e, NEAR_MUSIC_SHUFFLE=0xac90, NEAR_MUSIC_SEQUENTIAL=0xac97,
    NEAR_DISMISS_TWO_MENUS=0xd2df,
    NEAR_FLY_TO_SITE=0x50db, NEAR_RIDE_TO_SITE=0x50ea,
    NEAR_ADVANCE_SCENE=0x1707, NEAR_REPEAT_VOICE=0x9ed5,
    /* The records 1A9E and 1AAC. */
    NEAR_MAP_HOVER=0x5c03, NEAR_LEFT_CLICK_MAP=0x5c76, NEAR_TROOP_SUMMARY=0x5ce4,
    NEAR_FINISH_OVERVIEW_DRAG=0x599f, NEAR_MOVE_OVERVIEW=0x59c1, NEAR_PICK_DISPATCH_SITE=0x81ec,
    /* The map panel 1CCA and the globe item 1AE6. */
    NEAR_RECENTER_MAP=0x5b05, NEAR_SCROLL_NORTH=0x8829, NEAR_SCROLL_EAST=0x8824,
    NEAR_SCROLL_SOUTH=0x882e, NEAR_SCROLL_WEST=0x881f, NEAR_OPEN_GLOBE=0xb8c6,
    /* The strategy commands 20F2. */
    NEAR_ENTER_GAME_VIEW=0x186b, NEAR_CONTACT_NEXT_TROOP=0x86cc, NEAR_SPICE_OVERVIEW=0x53f1,
    NEAR_TAKE_ORNITHOPTER=0x42d9, NEAR_FIND_PROSPECTOR=0x5b1e,
    /* The chief menus 210A, 2122 and 214A. */
    NEAR_TROOP_REPORT=0x7bed, NEAR_OCCUPATION_MENU=0x69b3, NEAR_INVENTORY=0x7cbb,
    NEAR_TROOP_MOVE_MENU=0x8064, NEAR_CLOSE_REPORT=0x8763, NEAR_END_DISTANT_REPORT=0x8770,
    NEAR_NEXT_REPORT=0x86fa,
    /* The prospector inset menu 2136. */
    NEAR_ROUTE_CONTINUE=0x80c7, NEAR_ROUTE_CLEAR=0x80d9, NEAR_SEND_TROOP=0x8214,
    /* The order menus 215A..21A6. */
    NEAR_SPICE=0x6a71, NEAR_MILITARY=0x6a83, NEAR_ECOLOGY=0x6a87,
    NEAR_SEARCH_GROUP0=0x776d, NEAR_SEARCH_GROUP1=0x7734, NEAR_SEARCH_GROUP2=0x775c,
    NEAR_ESPIONAGE=0x6a45, NEAR_JOB6=0x6a2f, NEAR_JOB9=0x6a2b,
    /* 19215 and the actor handlers [FD8+10h*n+4] it and 1F0E reach. */
    NEAR_ROOM_OR_COMPANION_CLICK=0x9215, NEAR_BOARD_ORNITHOPTER=0x42e9,
    /* The room rows of 1F0E (DS:21DC..221C): 10F48 wait_until_evening, 10F67
       wait_until_morning, 142D1 call_sandworm. */
    NEAR_WAIT_UNTIL_EVENING=0x0f48, NEAR_WAIT_UNTIL_MORNING=0x0f67, NEAR_CALL_SANDWORM=0x42d1,
    /* The battle rows: 17317 resolve_player_battle, 10FC5 wait_up_to_one_day. */
    NEAR_RESOLVE_PLAYER_BATTLE=0x7317, NEAR_WAIT_UP_TO_ONE_DAY=0x0fc5,
    NEAR_MOVE_UP=0x3f15, NEAR_MOVE_RIGHT=0x3f1a, NEAR_MOVE_DOWN=0x3f1f, NEAR_MOVE_LEFT=0x3f24,
    NEAR_TALK=0x945b,
    NEAR_TALK_ACTOR0=0x92f2, NEAR_TALK_ACTOR11=0x9329, NEAR_TALK_ACTOR12=0x932e,
    NEAR_TALK_ACTOR13=0x936f, NEAR_TALK_ACTOR14=0x9373, NEAR_TALK_CHIEF=0x937e,
    /* The idle record 2572, the hud item 1B10 and the room panel's centre. */
    NEAR_IDLE_PORTRAIT=0x1ae7, NEAR_OPEN_BOOK=0xaed6, NEAR_OPEN_PLAN=0x18ee,
    /* The rows of 1F7E: 19472, and the second row's handlers that
       190BD build_actor_commands installs. */
    NEAR_NEXT_DIALOGUE_LINE=0x9472, NEAR_OPEN_LOCAL_CHIEF_ORDERS=0x5a03,
    NEAR_OVERPOWER_PRISONER=0x9584, NEAR_RECRUIT_TROOP=0x95c1,
    NEAR_ASK_ACTOR_TO_FOLLOW=0x95e2, NEAR_ASK_ACTOR_TO_STAY=0x9533,
    /* The caption item 1BE2 (18FB2) and the viewport item 1BFE. */
    NEAR_CAPTION=0x9468, NEAR_VIEW_PRESS=0x941d,
    /* The rows of the choice table 1FFE. */
    NEAR_ACCEPT=0x241a, NEAR_REFUSE=0x2432, NEAR_ARGUE=0x2453,
    /* The book: the rows of 2032, the panel 1E1A and the clip item 1C28. */
    NEAR_BOOK_TOPIC0=0xaf58, NEAR_BOOK_TOPIC1=0xaf60, NEAR_BOOK_TOPIC2=0xaf68,
    NEAR_BOOK_TOPIC3=0xaf70, NEAR_NEXT_BOOK_PAGE=0xafb5, NEAR_PREVIOUS_BOOK_PAGE=0xafc7,
    NEAR_CLOSE_BOOK=0xb18b, NEAR_PLAY_BOOK_CLIP=0xb1ee,
    /* The flight rows 21F8..2204 of 1F0E and the steering panel 1D72. */
    NEAR_CHANGE_DESTINATION=0x497a, NEAR_SKIP_FLIGHT=0x4ffb,
    NEAR_BACK_TO_START=0x50a5, NEAR_NEAREST_PLACE=0x50c4,
    NEAR_TURN_LEFT=0x4ad0, NEAR_TURN_RIGHT=0x4ad7, NEAR_RESUME_FLIGHT_VIEW=0x4f09,
    /* The destination picker's record 1AC8. */
    NEAR_DESTINATION_HOVER=0x4586, NEAR_PICK_DESTINATION=0x450e,
    /* The globe: record 2562, the rows of 204A and the panel 1DC6. */
    NEAR_GLOBE_HOVER=0xbc1f, NEAR_GLOBE_PRESS=0xbc64, NEAR_OPEN_MAP_FROM_GLOBE=0xbc81,
    NEAR_OPEN_GLOBE_RESULTS=0xb96b, NEAR_CLOSE_GLOBE_RESULTS=0xb961,
    NEAR_TILT_GLOBE_UP=0xb9b9, NEAR_TILT_GLOBE_DOWN=0xb9c0,
    NEAR_TURN_GLOBE_RIGHT=0xb9cc, NEAR_TURN_GLOBE_LEFT=0xb9d3, NEAR_CENTRE_GLOBE=0xba9e,
    /* The transmissions: rows 21E8/21EC of 1F0E, the senders of 1FC2 and
       Disconnect of 1FF2. */
    NEAR_READ_NEW_TRANSMISSIONS=0x283a, NEAR_READ_OLD_TRANSMISSIONS=0x283e,
    NEAR_READ_TRANSMISSION=0x290b, NEAR_CANCEL_TRANSMISSIONS=0x29d4,
    NEAR_DISCONNECT=0x2993
};
/* The row entries D443 (row 0) .. D42F (row 4), five bytes apart. */
#define NEAR_ROW(row) ((uint16_t)(NEAR_ROW0-5*(row)))
/* call_near's result for a handler word the port has not routed yet. */
enum { DISPATCH_UNPORTED=-1000 };
/* call_near's result for a handler that changed the page but not the
   screen's state: the window repaints without present_play. */
enum { DISPATCH_REDRAW=0x1000 };
/* 19472's 1949F finish_portrait_gesture: the window plays the closing
   animation of the speaker's gesture, then the next line (play_speak). */
enum { DISPATCH_LOWER_PANEL=0x1001 };
/* 19ED5 repeat_last_voice: the window replays the recording. */
enum { DISPATCH_REPEAT_VOICE=0x1002 };
/* 197CF close_conversation: the window goes back to the game view. */
enum { DISPATCH_CLOSE_CONVERSATION=0x1003 };
/* 12496 commit_dialogue_reply after 1FFE has closed: the window lowers
   the gesture (1949F) and then answers, DISPATCH_ANSWER plus the port's
   answer (0 refuse, 1 accept, 2 argue, play_answer's). */
enum { DISPATCH_ANSWER=0x1004 };
/* 14415 close_destination_picker under close_menu: the window resumes
   the flight or goes back to the game view. */
enum { DISPATCH_CLOSE_DESTINATION=0x100a };
/* 10EB9 leave_palace_mirror's show_initial_location(4) and 12DB1
   enter_location: the window draws the room with transition 4. */
enum { DISPATCH_ENTER_LOCATION=0x100b };
/* 10E47's load_save_slot CL=FFh: the window restarts the game. */
enum { DISPATCH_RESTART=0x100c };
int load_save_slot(uint8_t row);
/* 1B29E show_load_menu and 1B28C show_save_menu without the saves
   folder: the window opens its file dialog instead of 208A or 207A. */
enum { DISPATCH_LOAD_MENU=0x100d, DISPATCH_SAVE_MENU=0x100e };
/* 1003A, the exit menu's Quit: the window closes. */
enum { DISPATCH_QUIT=0x100f };
/* 1A3F0 open_mixer from the room: the window plays the panel sound. */
enum { DISPATCH_OPEN_MIXER=0x1010 };
/* 1A553 play_voice_test: the window plays the test line (4, 5). */
enum { DISPATCH_VOICE_TEST=0x1011 };
/* A fader or language of the mixer changed: the window mixes again. */
enum { DISPATCH_MIXER=0x1012 };
/* 11707 advance_story_scene: the window plays the scene's next page
   (finale.c) or, from row 1 of 1FAE, repeats the voice (19ED5). */
enum { DISPATCH_ADVANCE_SCENE=0x1013 };
/* 1B3B0 load_save_slot could not read the log: the window reports it. */
enum { DISPATCH_SLOT_FAILED=0x1014 };
/* 17317 resolve_player_battle (Attack, 9Ah, DS:2218): the window runs
   the battle film that combat_battle prepared. */
enum { DISPATCH_ATTACK=0x1015 };
/* 1AEAF, 1AC6E, 1AC90 and 1AC97 once the mixer has closed: the window
   starts the music in DISPATCH_MUSIC plus the music.h mode. */
enum { DISPATCH_MUSIC=0x1020 };

int call_near(uint16_t handler,uint8_t buttons);
/* 1B37F wait_for_ticks_or_input 12Ch after a save: nonzero while the
   notice of 1B379 waits. finish_slot_notice counts TICKS down (any input
   passes 12Ch) and returns the status of 1B385 close_menu on success,
   DISPATCH_REDRAW at the end of a failed save's wait, else 0. */
int slot_notice_pending(void);
int finish_slot_notice(unsigned ticks);
/* The text of slot command 10Fh..112h as 1B2C4 edited it in place, or
   NULL for any other command (or before 1B30F has read the headers). */
const char *slot_row_label(uint16_t ax);
/* 19215 dispatch_room_or_companion_click at DX,BX: the room's figures
   and aircraft on 1F0E, the companion portraits on 1F7E. 0 when it does
   nothing, else the status of the handler it reached. */
int dispatch_room_or_companion_click(int dx,int bx);
/* 197CF close_conversation, the close handler of 1F7E. */
int close_conversation(void);
/* The handler word behind the last DISPATCH_UNPORTED of a pass, for the
   window's platform glue; 0 if none. */
uint16_t dispatch_unported_handler(void);
/* 11B0D, with the active game page or headless. */
int poll_game_clock(int display);
/* The mouse driver (int 33h function 3) as 1DF2D reads it: the pointer
   in screen pixels and the buttons in BL. The window feeds it. */
void aim_pointer(int dx,int dy);
void set_pointer_input(int x,int y,uint8_t buttons);
/* 1DE7B pause_game: with the P key (CE9A) held and CE80 set, show the
   notice and wait for the key's release and a further key. The loops
   take one IRQ 0 tick (wait_irq) a turn while IRQ 1 feeds the keys. */
void pause_game(void);
int pause_active(void);
/* 1D815 game_event_loop. From 1D820 run the book key, blink, clock,
   timed callbacks, defeat, random word and 14F0C before reading the
   pointer and dispatching through the record at 2570. */
void begin_game_event_loop(void);
int game_event_loop(void);
/* 1D860..1D875 of the pass: the pointer, the button changes (returned)
   and the motion DI/CX. The window samples a pass whose dispatch it
   still does (click()), so DC34/DC35 and DC62/DC64 follow the mouse as
   they do on every DOS pass. */
uint8_t sample_event_input(int *di,int *cx);
/* 1DBB2 hide_cursor and 1DBEC show_cursor, DC46. */
void hide_cursor(void);
void show_cursor(void);

void set_command_menu(uint16_t table,uint16_t close,uint8_t row);
void show_command_menu(uint16_t table,uint16_t close);
/* 1D617 show_emphasized_talk_command (1A757, a voice opened) and 1D61D
   show_plain_talk_command (1A7B1 stop_dialogue_voice): row 0 of 1F7E. */
void show_emphasized_talk_command(void);
void show_plain_talk_command(void);
void show_menu_with_selection(uint16_t table,uint16_t close,uint8_t row);
void begin_menu_transition(void);
int animate_pending_menu_transition(void);
int close_menu(uint8_t buttons);
int dismiss_two_menus(void);
void unwind_menus_without_transition(void);
void restore_parent_menu(void);
/* Port only: the room menus are not on the stack yet, so the game view
   drops whatever the map left there and starts again from 1F0E. */
void reset_menu_stack(void);
void set_input_handlers(uint16_t record);
void reset_input_handlers(void);
uint16_t play_input_record(void);
uint16_t get_active_menu_table(void);
uint16_t get_active_menu_close(void);
int menu_stack_holds(uint16_t table);
int menu_stack_holds_close(uint16_t close);
/* The level byte [bp+0] of a table; FFh for one the port does not know. */
uint8_t get_menu_level(uint16_t table);
void refresh_command_menu(void);
/* 1D454: the text word of row ROW of the top table and its handler. */
uint16_t get_command_row(uint8_t row,uint16_t *handler);

#endif

#ifndef DUNE_FINALE_H
#define DUNE_FINALE_H
#include <stddef.h>

/* The finale owns the display and portrait player until closed.
   Returns 1 while active, 0 when finished, -1 on a resource error. */
/* 1157E and 11556 operate on the VGA palette in 80 ms steps. */
enum { FADE_COURT, FADE_LANDSCAPE, FADE_TITLE };
void scene_fade_begin(int phase);
int scene_fade_step(void);
int start_story_scene(unsigned offset);
int finale_begin(void);
void finale_hold(unsigned actor,unsigned voice,unsigned voice_section,unsigned place_voice,int report);
void set_scripted_scene_menu(void);
/* 11762: the scene ended on the map's report panel. */
int finale_on_map(void);
unsigned finale_elapsed(void);
int finale_next(void);
int finale_tick(unsigned elapsed_ms);
int finale_credits(void);
/* 1C108 is dissolving to opcode 12's room: no input, no timed callbacks. */
int finale_transition(void);
int finale_repeat(int x,int y);
void finale_record_line(unsigned actor,unsigned voice,unsigned voice_section,unsigned place_voice,int report);
/* 1 once after 11771 or 12DB1 asked for 1AD5E select_scene_music. */
/* 1AD5E select_scene_music, taken by finale_music. */
void finale_request_music(void);
int finale_music(void);
void finale_close(void);
/* The scene owns the view (11707 entered) over the base state, until
   finale_close or play_reset's finale_leave. */
void finale_enter(void);
void finale_leave(void);
int finale_running(void);

#endif

#ifndef DUNE_PORTRAIT_H
#define DUNE_PORTRAIT_H
#include <stddef.h>
#include <stdint.h>
void portrait_background(uint8_t *backdrop, const uint8_t *view, int x, int y);
int portrait_closeup(uint8_t *page, int x, int y);
int prepare_dialogue_backdrop(uint8_t *page, int (*draw_location_view)(uint8_t *page));
int portrait_open(int actor, int room, unsigned voice, unsigned section, unsigned char *page, unsigned *palette);
int portrait_troop(unsigned id, unsigned voice, unsigned section, unsigned char *page, unsigned *palette);
int portrait_load(int actor, unsigned troop, const unsigned char *page, unsigned *palette);
int portrait_present(unsigned voice, unsigned section, unsigned char *page, unsigned *palette);
int portrait_report(unsigned id, unsigned char *page, unsigned *palette);
int portrait_report_voice(unsigned voice, unsigned section);
void portrait_stop_voice(void);
const uint8_t *portrait_save_backdrop(const uint8_t *page);
void portrait_calibrate_speech_ticks(void);
/* Port: the 200 Hz ticks of FREQ.HSQ at 22,050 Hz, 0 if it is not one
   8-bit sound block. */
uint16_t freq_ticks(const uint8_t *freq,size_t length);
void begin_film_voice(void);
void clear_voice_active(void);
void portrait_run_sequence(int running);
int test_voice_active(void);
int portrait_voice_drawn(void);
int portrait_position(int dx, int dy, unsigned char *page, unsigned *palette);
int portrait_step(unsigned elapsed_ms, unsigned char *page, unsigned *palette);
void portrait_timer_page(unsigned char *page);
void reset_portrait_idle_timer(void);
int play_portrait_zoom(int speaking);
int portrait_zoom_step(int speaking,const uint8_t *page);
const uint8_t *portrait_zoom_view(void);
void portrait_duration(unsigned words);
void portrait_action(unsigned phrase);
int portrait_finish_action(unsigned elapsed_ms, uint8_t *page, unsigned *palette);
int portrait_queue_place(unsigned voice);
int portrait_align(uint8_t *page);
int portrait_start_voice(unsigned actor, unsigned voice, unsigned section, unsigned place_voice);
int portrait_repeat(unsigned actor, unsigned voice, unsigned section, unsigned place_voice, uint8_t *page);
void portrait_crop(uint8_t *dst,int x,int y,const unsigned *old_palette,unsigned *pal);
int portrait_obituary_frame(uint8_t *page);
int portrait_obituary(unsigned actor,uint8_t *page,unsigned *palette);
int portrait_obituary_voice(unsigned actor);
int portrait_march_voice(unsigned id);
void portrait_protect(int x, int y, int width, int height);
void portrait_caption(unsigned char *page, unsigned *palette, const char *text, unsigned mode);
void portrait_phrase(unsigned char *page, unsigned *palette, const char *text, unsigned mode);
int narrator_voice(unsigned id);
int special_voice(unsigned id);
/* DS:37DA, the recording 1A8BC last named. */
const char *dialogue_voice_name(void);
void open_voice_test_line(void);
void portrait_close(void);
void erase_caption_and_portrait(uint8_t *page);
void update_dialogue_voice(void);
void clear_previous_phrase(void);
void erase_previous_phrase(unsigned char *page);
/* 198B2 erase_current_portrait. */
void erase_current_portrait(void);
/* 198F5 clear_dialogue_rect_markers. */
void clear_dialogue_rect_markers(void);
/* 19858 and 19B8B of 197CF close_conversation. */
void leave_portrait_closeup(void);
void portrait_stop_animation(void);
#endif

#ifndef DUNE_TEXT_H
#define DUNE_TEXT_H
#include <stddef.h>
#include <stdint.h>
int text_init(void);
int text_language(unsigned language);
void text_close(void);
void begin_phrase_buffer(void);
int finish_phrase_buffer(unsigned bank,unsigned id,char *out,size_t capacity);
int text_read(unsigned bank, unsigned number,
              unsigned section, char *buffer, size_t capacity);
int text_credit(uint8_t *screen, unsigned *palette, unsigned phrase);
int text_width(const char *s);
void text_draw(uint8_t *screen, int x, int y, unsigned colour, const char *s);
void text_label(uint8_t *screen,int x,int y,uint8_t ink,uint8_t paper,int small,const char *label);
/* DBE4 holds the ink in the low byte and the paper in the high byte.
   DS:2518 holds the glyph routine that the font selection installs. */
extern uint16_t text_colours;
extern void (*draw_character)(uint8_t *screen,unsigned c);
void set_text_position(int x,int y);
void get_text_position(int *x,int *y);
void select_large_font(void);
void select_dialogue_font(void);
void select_small_font(void);
void draw_small_character(uint8_t *screen,unsigned c);
const uint8_t *get_text_pointer(unsigned id,const uint8_t **end);
void draw_text_string(uint8_t *screen,const uint8_t *s,const uint8_t *end);
void draw_text_by_id(uint8_t *screen,unsigned phrase);
void draw_text_at(uint8_t *screen,unsigned phrase,int x,int y,uint16_t colours);
void draw_positioned_labels(uint8_t *screen,const uint16_t *labels);
void print_three_digits_at(uint8_t *screen,int x,int y,unsigned value);
void print_decimal_byte(uint8_t *screen,unsigned value);
uint8_t *skip_decimal_field(uint8_t *p,const uint8_t *end);
void format_decimal3(uint8_t *p,unsigned value);
void format_decimal5(uint8_t *p,unsigned value);
uint8_t *set_command_decimal3(unsigned id,unsigned value);
void text_small_on(uint8_t *screen,int x,int y,uint8_t ink,uint8_t paper,const char *label);
void text_small(uint8_t *screen,int x,int y,uint8_t ink,const char *label);
void text_march(uint8_t *screen,int x,int y,const char *s);
void text_report(uint8_t *screen,int x,int y,const char *s);
void text_chief(uint8_t *screen,int x,int y,int height,const char *s);
void text_obituary(uint8_t *page,const char *s);
void text_caption(uint8_t *screen, const char *s);
/* Transparent overlay with nonzero indices for portrait subtitles. */
int text_subtitles(uint8_t *overlay, const char *s, unsigned outline);
/* Set roll to -1 for a new phrase, then retain it for redraws. */
int text_balloon(uint8_t *overlay, const char *s, unsigned left, int *roll);
#endif

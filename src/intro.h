#ifndef DUNE_INTRO_H
#define DUNE_INTRO_H
#include <stddef.h>
#include <stdint.h>

/* CS:0337. The two procedure words are offsets into the CD executable.
   The native dispatcher only accepts the known entries. */
typedef struct {
    uint16_t prepare_at, draw, present_at, transition, callback, wait_ticks;
} IntroShot;

enum { MONTAGE_SHOTS=38 };
typedef struct {
    IntroShot virgin, after_virgin, cryo, cryo_second, after_cryo;
    IntroShot present, irulan, after_irulan, title, animate_title;
    IntroShot montage[MONTAGE_SHOTS];
    uint16_t end;
} IntroScript;
_Static_assert(sizeof(IntroShot)==12 && sizeof(IntroScript)==0x579-0x337,
               "CD intro table layout");
extern IntroScript intro_script;

/* Blocking, with the host's wait tick as IRQ 0. 10580 repeats its
   rows from 0337h until a key (1) or a failure (-1); 10309 plays the
   credits to their end (0) or a key (1); 1000D runs both and the
   prologue (1021C), each skipped after Escape. */
int intro_begin(void);
int intro_credits(void);
int intro_prologue(void);
int intro_opening(void);
int intro_active(void);
void intro_close(void);
/* Port: the caption trace. 1CEFC for LANGUAGE, then 1CF22 at DBE8 =
   NUMBER; the page, or NULL. intro_close ends it. */
int intro_captions_begin(unsigned language);
const unsigned char *intro_caption_at(int number);

/* Cutscene helpers shared with the credits at 115C9 through 1164C.
   DX is room and type, BX is mode and site, as at 108F0. */
void set_start_location(unsigned dx,unsigned bx);
int draw_start_location(unsigned dx,unsigned bx,uint8_t *screen,unsigned *pal);
int draw_palace_location(unsigned dx,uint8_t *screen,unsigned *pal);
int position_cutscene_portrait(int actor,int dx,uint8_t *screen,unsigned *pal);
int present_cutscene_portrait(int actor,uint8_t *screen,unsigned *pal);
int present_desert_paul(uint8_t *screen,unsigned *pal);
#endif

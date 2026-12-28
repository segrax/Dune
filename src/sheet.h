#ifndef DUNE_SHEET_H
#define DUNE_SHEET_H

/* Sprite sheet layout, as select_sprite_sheet and 191A0 read it. All
   words are little-endian and every offset is relative, as DOS stores
   it. The structures are read in place (x86 and x64 only). */

#include <assert.h>
#include <stdint.h>

#pragma pack(push,1)

/* Word 0 is the offset of the sprite table. The palette blocks that
   vga_load_palette reads run from byte 2 up to the table. */
typedef struct {
    uint16_t table;
} SheetHeader;

/* The sprite table and the sequence table share this layout. Entry 0
   is also the table length in bytes, which DOS uses to find the last
   entry with "mov bx,[si]; add si,[bx+si-2]". Each entry is relative to
   the start of its own table. Only accessed through pointers. */
typedef union {
    uint16_t length;
    uint16_t offset[32767];
} OffsetTable;

/* Sprite header in front of the packed rows. */
typedef struct {
    uint16_t width_flags;       /* width in bits 0..8, draw flags above */
    uint8_t height;
    uint8_t colour_base;
} SpriteHeader;

/* The last sprite of a portrait sheet is its animation header (191E0). */
typedef struct {
    uint8_t skipped[4];         /* 191E9 adds 4 */
    uint16_t left, top;         /* 1BF0h, 1BF2h */
    uint16_t right, bottom;     /* 1BF4h, 1BF6h, exclusive */
    uint16_t sequences;         /* 47CAh, relative to this field */
    /* The part table follows. Its address goes to 47CCh. */
} AnimationHeader;

/* Each part of the part table (47CCh) lists sprites to draw, ending
   with a zero sprite. Sprite numbers start at one. */
typedef struct {
    uint8_t sprite;
    uint8_t x, y;
} PartSprite;

/* Each sequence of the sequence table (47CAh) is a list of frames.
   A frame is a list of part codes ending with FRAME_END. Part codes
   start at 2, and FRAME_WIDE puts 256 on the code byte that follows.
   SEQUENCE_END ends the sequence. */
enum { FRAME_END=0, FRAME_WIDE=1, FIRST_PART=2, SEQUENCE_END=255 };

/* The last sequence (47D2h) is the mouth table: one part code per voice
   cue, five per merchant and four per Fremen family member (19E18). */
typedef struct {
    uint16_t part;
} MouthShape;

#pragma pack(pop)

static_assert(sizeof(SheetHeader)==2, "sheet header");
static_assert(sizeof(OffsetTable)==65534, "offset table");
static_assert(sizeof(SpriteHeader)==4, "sprite header");
static_assert(sizeof(AnimationHeader)==14, "animation header");
static_assert(sizeof(PartSprite)==3, "part sprite");
static_assert(sizeof(MouthShape)==2, "mouth shape");

#endif

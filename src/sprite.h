#ifndef DUNE_SPRITE_H
#define DUNE_SPRITE_H

#include <stddef.h>

/* Resident resource. Borrow until sprite_release_sheet, do not free. */
const unsigned char *sprite_select_sheet(int id,size_t *length,unsigned *palette);
void sprite_release_sheet(int id);
int vga_initial_palette(unsigned *palette);
int vga_load_palette(const unsigned char *p, const unsigned char *end,
                     unsigned *palette);

/* Returns the four-byte header. Optional end points just past the data. */
const unsigned char *sprite_lookup(const unsigned char *data, size_t size,
                                   int index, const unsigned char **end);

/* Unpacked HSQ resource, zero-based sprite number, 320x200 indexed page,
   and 256 VGA colours expanded to 0x00RRGGBB. */
int sprite_draw(const unsigned char *data, size_t size, int index,
                unsigned char *screen, unsigned int *palette, int x, int y);

int sprite_tile(const unsigned char *data,size_t size,int index,unsigned char *page,
                unsigned *palette,int left,int top,int right,int bottom);
int sprite_draw_ex(const unsigned char *data, size_t size, int index,
                   unsigned char *screen, unsigned int *palette, int x, int y,
                   unsigned flags, unsigned colour_base);

/* DNVGA 38CDh dispatch. Right and bottom are exclusive. */
int sprite_draw_clipped(const unsigned char *data, size_t size, int index,
                        unsigned char *screen, unsigned int *palette, int x, int y,
                        int left, int top, int right, int bottom);

#endif

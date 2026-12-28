#include "sprite.h"
#include "archive.h"
#include "sheet.h"
#include "tables.h"
#include <stdlib.h>
#include <string.h>

static unsigned dac(unsigned value)
{
    return (value << 2) | (value >> 4);
}

/* DNVGA CS:05BF. Artwork often replaces only some DAC entries. */
int vga_initial_palette(unsigned *palette)
{
    size_t size;
    unsigned char *data=archive_load("DNVGA.HSQ",&size);
    if (!data || size<0x4bf+256*3) {
        free(data);
        return 0;
    }
    for (int i=0;i<256;++i) {
        const unsigned char *p=data+0x4bf+i*3;
        palette[i]=(dac(p[0])<<16)|(dac(p[1])<<8)|dac(p[2]);
    }
    free(data);
    return 1;
}

/* 1C1BA. Each block changes only a range of registers. Some resources use the
   palette already installed by the scene and start directly with the table. */
int vga_load_palette(const unsigned char *p, const unsigned char *end,
                     unsigned *palette)
{
    if (p == end)
        return 1;
    while (end - p >= 2) {
        unsigned first = *p++;
        unsigned count = *p++;
        if (first == 255 && count == 255)
            return 1;
        if (!count)
            count = 256;
        if (first + count > 256 || (size_t)(end - p) < count * 3)
            return 0;
        /* 1C1BF ignores block 0100h. A sheet's single colour at zero
           is its transparency key, not a change to the scene's DAC.
           Larger blocks starting at zero (e.g. POR) are still applied. */
        if (first == 0 && count == 1) {
            p += 3;
            continue;
        }
        while (count--) {
            if ((p[0] | p[1] | p[2]) > 63)
                return 0;
            palette[first++] = (dac(p[0]) << 16) | (dac(p[1]) << 8) | dac(p[2]);
            p += 3;
        }
    }
    return 0;
}

/* 1C13E. D844 contains the resident segment and its table offset.
   The port keeps native addresses until the owning view is retired.
   A different destination palette needs its own copy of the DAC ranges. */
typedef struct {
    unsigned char *data;
    size_t size;
    unsigned offset;
    uint16_t last_used; /* DA8C, high word starting at CE7B */
} ResidentSheet;
static ResidentSheet resident[sizeof resource_files/sizeof *resource_files];
static int selected=-1;             /* 2784 */
static int palette_sheet=-1;        /* DBB4 */
static unsigned *palette_target;    /* the DAC that DBB4 describes */

void sprite_release_sheet(int id)
{
    if ((unsigned)id>=sizeof resident/sizeof *resident) return;
    free(resident[id].data);
    resident[id]=(ResidentSheet){0};
    if (selected==id) selected=-1;
}

/* 1C1AA apply_sheet_palette. DBB4 names the sheet whose DAC blocks
   were applied last. Without a destination the port applies none. */
static int apply_sheet_palette(const ResidentSheet *r,unsigned *palette)
{
    /* 1C1AA */
    if (palette_sheet==selected && palette_target==palette) return 1; /* 1C1B5 */
    palette_sheet=selected;
    palette_target=palette;
    return !palette || vga_load_palette(r->data+2,r->data+r->offset,palette);
}

const unsigned char *sprite_select_sheet(int id,size_t *length,unsigned *palette)
{
    /* 1C13E */
    if (id<0) { /* 1C140: keep the selected sheet and its DAC. */
        if (selected<0 || !length) return NULL;
        *length=resident[selected].size;
        return resident[selected].data;
    }
    if (!length || (unsigned)id>=sizeof resident/sizeof *resident) return NULL;
    int previous=selected;              /* 1C145 xchg 2784 */
    selected=id;
    ResidentSheet *r=&resident[id];
    if (previous==id) {                 /* 1C14B */
        /* A new destination palette receives the sheet's DAC blocks. */
        if (palette!=palette_target && r->offset>2 && !apply_sheet_palette(r,palette))
            return NULL;
        *length=r->size;
        return r->data;
    }
    /* 1C14F..1C157. Stamp the previous sheet unless it was the
       negative sentinel. CE7B starts one byte into the IRQ counter. */
    if (previous>=0)
        resident[previous].last_used=(uint16_t)(runtime.ticks>>8);
    if (r->data) {                      /* 1C169 */
        if (r->offset>2 && !apply_sheet_palette(r,palette)) return NULL; /* 1C16D */
    } else {
        r->data=archive_load(resource_files[id].name,&r->size); /* 1C17D */
        if (!r->data) {
            selected=previous;
            return NULL;
        }
        r->offset=r->size>=2 ? ((const SheetHeader *)r->data)->table : 0;
        if (r->offset<2 || r->offset>r->size) {
            sprite_release_sheet(id);
            selected=previous;
            return NULL;
        }
        if (r->offset>2 && !apply_sheet_palette(r,palette)) return NULL; /* 1C180 */
    }
    /* 1C19E. DBB0 holds the selected sheet. */
    *length=r->size;
    return r->data;
}

/* The sign selects repeated or literal bytes. Both counts include an
   implicit first byte, so a control byte of 0x80 repeats 129 times. */
static const unsigned char *unpack_line(const unsigned char *p,
                                        const unsigned char *end,
                                        unsigned char *line, unsigned left)
{
    while (left) {
        unsigned code, count;
        if (p == end)
            return NULL;
        code = *p++;
        count = code < 128 ? code + 1 : 257 - code;
        if (count > left || p == end)
            return NULL;
        if (code < 128) {
            if ((size_t)(end - p) < count)
                return NULL;
            memcpy(line, p, count);
            p += count;
        } else {
            memset(line, *p++, count);
        }
        line += count;
        left -= count;
    }
    return p;
}

/* 1C1F4. Offsets are relative to the table following the DAC ranges. */
const unsigned char *sprite_lookup(const unsigned char *data, size_t size,
                                   int index, const unsigned char **end)
{
    const OffsetTable *table;
    size_t offset, length, start, limit;
    if (!data || index < 0 || size < 4)
        return NULL;
    offset = ((const SheetHeader *)data)->table;
    if (offset < 2 || offset > size - 2)
        return NULL;
    table = (const OffsetTable *)(data + offset);
    length = table->length;
    if ((length & 1) || length > size - offset || (unsigned)index >= length / 2)
        return NULL;
    start = table->offset[index];
    limit = (size_t)index * 2 + 2 < length ? table->offset[index + 1]
                                       : size - offset;
    if (start < length || limit > size - offset || start + sizeof(SpriteHeader) > limit)
        return NULL;
    if (end)
        *end = (const unsigned char *)table + limit;
    return (const unsigned char *)table + start;
}

enum DrawMode { PAGE, LINEAR, CLIPPED };

static int draw(const unsigned char *data, size_t size, int index,
                unsigned char *screen, unsigned int *palette, int x, int y,
                unsigned draw_flags, unsigned colour_base,
                int left, int top, int right, int bottom, enum DrawMode mode)
{
    const unsigned char *table, *p, *end;
    static const int divisors[] = {256, 288, 320, 352, 384, 448, 512, 640};
    int divisor = divisors[(draw_flags >> 10) & 7];
    unsigned flags, base, stride;
    int width, height, out_width, out_height, row, u, v = 0;
    unsigned char line[512];

    if (!screen || !palette)
        return 0;
    p = sprite_lookup(data, size, index, &end);
    if (!p)
        return 0;
    const SpriteHeader *header = (const SpriteHeader *)p;
    table = data + ((const SheetHeader *)data)->table;
    flags = header->width_flags;
    width = flags & 0x1ff;
    height = header->height;
    base = colour_base ? colour_base : header->colour_base;
    p += sizeof *header;
    if (!width || !height || (flags & 0x7e00) || !vga_load_palette(data + 2, table, palette))
        return 0;

    /* The scaled dispatch at 1C299 always reads low-nibble-first
       packed rows. Only the unscaled driver treats FE/FF as byte modes. */
    int byte_pixels = base >= 0xfe && divisor==256;
    stride = byte_pixels ? width : ((width + 3) / 4) * 2;
    /* DNVGA 100A. The plain byte-copy loops ignore reflection bits. */
    if (byte_pixels && !(flags&0x8000))
        draw_flags &= ~0x6000u;
    /* 1C27B swaps the width bytes before division. The packed scaler
       (DNVGA 0DF5) uses an 8.8 source position, also for reflection. */
    int sampled = divisor!=256 || (draw_flags&0x6000 && base<0xfe && !(flags&0x8000));
    out_width = divisor==256 ? width : ((width&255)*256 + (width>>8)) / divisor;
    out_height = height * 256 / divisor;
    int both_sides = 0, rewind_bytes = 0, rewind_step = 0;
    const unsigned char *first_row = p;
    if (mode==CLIPPED && base<0xfe && !(flags&0x8000) && x>left-width && x<right) {
        int skip_left = x<left ? left-x : 0;
        int skip_right = x>right-width ? (int)stride - ((right-x+3)/4)*2 : 0;
        both_sides = skip_left && x>right-width;
        /* 14D3, 151E and 155C patch a signed byte in ADD SI,imm8.
           The left-only loop applies it even before its first row.
           Only read a wrapped offset if it stays inside this sprite. */
        if (skip_left/2 + skip_right >= 128) {
            rewind_step = 256;
            if (x<=right-width) rewind_bytes = 256;
        }
    }
    for (row = 0; row < height; ++row) {
        const unsigned char *pixels = p;
        int dy;
        if (flags & 0x8000) {
            p = unpack_line(p, end, line, stride);
            if (!p)
                return 0;
            pixels = line;
        } else {
            if ((size_t)(end - p) < stride)
                return 0;
            p += stride;
        }
        if (v >= out_height || row != v * divisor / 256)
            continue;
        dy = draw_flags & 0x2000 ? out_height - 1 - v : v;
        ++v;
        if (y < top - dy || y >= bottom - dy)
            continue;
        for (u = 0; u < out_width; ++u) {
            unsigned colour;
            int col = u * divisor / 256;
            if (sampled) col &= 255;
            int dx = draw_flags & 0x4000 ? out_width - 1 - u : u;
            /* 1C22F uses a linear VGA destination. A standing figure at
               x=292 can extend into the next row. Keep the page bound. */
            if (mode==LINEAR && (unsigned)x<320) {
                if ((y+dy)*320+x+dx>=64000) continue;
            } else if (x < left - dx || x >= right - dx)
                continue;
            if (byte_pixels) {
                colour = pixels[col];
                if (base == 0xff && !colour)
                    continue;
            } else {
                int byte = col/2 - rewind_bytes;
                if (rewind_bytes && pixels-first_row < -byte)
                    continue;
                /* DNVGA COM 17A2h. The packed blitter clipped on both
                   sides skips pixel four of a word when pixel three
                   was transparent. Visible during a FRM3 blink. */
                if (both_sides && (col & 3) == 3 && x > left - col && !(pixels[byte] & 15))
                    continue;
                colour = (pixels[byte] >> (4 * (col & 1))) & 15;
                if (!colour)
                    continue;
                colour += base;
            }
            screen[(y + dy) * 320 + (x + dx)] = (unsigned char)colour;
        }
        rewind_bytes += rewind_step;
    }
    return 1;
}

int sprite_draw(const unsigned char *data, size_t size, int index,
                unsigned char *screen, unsigned int *palette, int x, int y)
{
    return draw(data, size, index, screen, palette, x, y, 0, 0, 0, 0, 320, 200, PAGE);
}

/* 1C370. 1C374 clears the rectangle (DNVGA 38D9 fills colour 0), then
   draw one tile, extend it horizontally, then replicate the finished
   strip. 1C3D1 and 1C401 shorten the final copies. */
int sprite_tile(const unsigned char *data,size_t size,int index,unsigned char *page,
                unsigned *palette,int left,int top,int right,int bottom)
{
    const unsigned char *p=sprite_lookup(data,size,index,NULL);
    if (!p || left<0 || top<0 || right>320 || bottom>200 || left>=right || top>=bottom) return 0;
    for (int y=top;y<bottom;++y) memset(page+320*y+left,0,(size_t)(right-left)); /* 1C374 */
    int width=p[0]+((p[1]&1)<<8),height=p[2];
    /* 1C3A6 draws the tile unclipped at the corner (38C9). */
    if (!width || !height || !sprite_draw(data,size,index,page,palette,left,top)) return 0;
    for (int y=top;y<top+height && y<bottom;++y) {
        unsigned char *row=page+320*y;
        for (int x=left+width;x<right;x+=width)
            memcpy(row+x,row+left,x+width>right ? right-x : width);
    }
    for (int y=top+height;y<bottom;++y)
        memcpy(page+320*y+left,page+320*(top+(y-top)%height)+left,right-left);
    return 1;
}

int sprite_draw_ex(const unsigned char *data, size_t size, int index,
                   unsigned char *screen, unsigned int *palette, int x, int y,
                   unsigned draw_flags, unsigned colour_base)
{
    /* 1C22F accepts the packed AX form as well as a separate set
       of native flags. The table index only uses the bottom nine bits. */
    if (index<0) return 0;
    draw_flags|=(unsigned)index&0x7c00;
    return draw(data, size, index&0x1ff, screen, palette, x, y, draw_flags, colour_base,
                0, 0, 320, 200, LINEAR);
}

int sprite_draw_clipped(const unsigned char *data, size_t size, int index,
                        unsigned char *screen, unsigned int *palette, int x, int y,
                        int left, int top, int right, int bottom)
{
    if (left < 0 || top < 0 || right > 320 || bottom > 200 || left >= right || top >= bottom)
        return 0;
    return draw(data, size, index, screen, palette, x, y, 0, 0, left, top, right, bottom, CLIPPED);
}


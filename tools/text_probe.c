/* Emit native text primitives for comparison with the CD routines at
   1D096, 1D12F, 1D1BB, 1D194, 1E290, 1E295, 1E2DB, 1E2E3, 1E31C and 1D48A. */
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t page[64000];

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    put_word((unsigned)size);
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static void pattern(void)
{
    for (unsigned i=0; i<sizeof page; ++i) page[i]=(uint8_t)(i*7+i/320);
}

static void emit_page(void)
{
    fwrite(page,1,sizeof page,stdout);
}

/* Every glyph with transparent and opaque paper, then two at the
   right edge where the driver continues on the next scanline. */
static void glyphs(int small)
{
    pattern();
    if (small) select_small_font();
    else select_large_font();
    for (int pass=0; pass<2; ++pass)
        for (unsigned c=0; c<128; ++c) {
            text_colours=(uint16_t)(((c*5+17)&255)|(pass ? 0x9c00 : 0));
            set_text_position(20*(c%16),92*pass+11*(c/16));
            draw_character(page,c);
        }
    text_colours=0x31f4;
    set_text_position(316,184);
    draw_character(page,'W');
    set_text_position(319,190);
    draw_character(page,'M');
    emit_page();
}

static void numbers(void)
{
    pattern();
    select_large_font();
    for (unsigned i=0; i<260; ++i) {
        unsigned value=i<250 ? i*4+i/50 : 990+i-250;
        text_colours=(uint16_t)(0xf500|(i&63));
        print_three_digits_at(page,24*(i%13),10*(i/13),value);
    }
    emit_page();
    pattern();
    select_small_font();
    for (unsigned i=0; i<256; ++i) {
        text_colours=(uint16_t)((i&1 ? 0x0000 : 0x2200)|(255-i));
        set_text_position(24*(i%13),9*(i/13));
        print_decimal_byte(page,i|0x300);
    }
    emit_page();
}

static void fields(void)
{
    for (unsigned value=0; value<1100; ++value) {
        uint8_t buffer[8];
        memset(buffer,'#',sizeof buffer);
        format_decimal3(buffer+5,value);
        fwrite(buffer,1,sizeof buffer,stdout);
    }
    for (unsigned i=0; i<1800; ++i) {
        uint8_t buffer[8];
        unsigned value=i<1000 ? i*37%65536 : i<1500 ? i-1000 : 65535-(i-1500)*97;
        memset(buffer,'#',sizeof buffer);
        format_decimal5(buffer+6,value);
        fwrite(buffer,1,sizeof buffer,stdout);
    }
    static const unsigned values[]={0,5,10,99,100,365,999,1500};
    for (unsigned id=194; id<=195; ++id)
        for (unsigned i=0; i<sizeof values/sizeof values[0]; ++i) {
            const uint8_t *end;
            set_command_decimal3(id,values[i]);
            const uint8_t *p=get_text_pointer(id,&end);
            fwrite(p,1,16,stdout);
        }
}

static void commands(void)
{
    static const unsigned menus[][5]={
        {0x8001,0x4002,0x0003,0x0000,0x4000},
        {0x0048,0x8049,0xc04a,0x0018,0x0115},
        {0x0020,0x0021,0x0022,0x0023,0x0024},
        {0x80c2,0x00c3,0x8000,0x0116,0x40e2},
    };
    for (unsigned m=0; m<sizeof menus/sizeof menus[0]; ++m) {
        pattern();
        hud_commands(page,menus[m]);
        fwrite(page+152*320,1,48*320,stdout);
        for (int i=0; i<5; ++i) put_word(ui.command_rows[i].flags);
    }
}

/* Phrases with line breaks, drawn with both fonts. */
static void phrases(void)
{
    unsigned found=0;
    for (unsigned id=1; id<0x800 && found<8; ++id) {
        const uint8_t *end, *s=get_text_pointer(id,&end);
        if (!s) break;
        while (s<end && *s!=0xff && *s!=0x0d) ++s;
        if (s==end || *s!=0x0d) continue;
        put_word(id);
        pattern();
        if (found&1) select_small_font();
        else select_large_font();
        draw_text_at(page,id,6+found,8+found,(uint16_t)(found&2 ? 0xf3fa : 0x00f5));
        emit_page();
        ++found;
    }
    put_word(0);
    /* Codes from 80h draw '@', and 0Dh steps by the font height. */
    static const uint8_t crafted[]={'A',0x85,'B',0x0d,'C',0xfe,0x0d,0x0d,'D',0xff,'E'};
    for (int small=0; small<2; ++small) {
        pattern();
        if (small) select_small_font();
        else select_large_font();
        text_colours=0x1cf0;
        set_text_position(300,170);
        draw_text_string(page,crafted,crafted+sizeof crafted);
        emit_page();
    }
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) ||
        !state_init() || !resource("DNVGA.HSQ") ||
        !resource("DNCHAR.BIN") || !resource("DNCHAR2.BIN")) return 1;
    for (unsigned language=0; language<7; ++language) {
        char name[16];
        sprintf(name,"COMMAND%u.HSQ",language+1);
        if (!text_language(language) || !resource(name)) return 1;
        glyphs(0);
        glyphs(1);
        numbers();
        fields();
        commands();
        phrases();
    }
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

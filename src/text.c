#include "text.h"
#include "panel.h"
#include "dispatch.h"
#include "book_turn.h"
#include "variant.h"
#include "archive.h"
#include "init.h"
#include "dialogue.h"
#include "sprite.h"
#include "timegame.h"
#include "state.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* DS:CEEC. Large and small width tables, then 128 nine-row and 128
   seven-row glyphs. DS:2514 and 2516 point at the two glyph sets. */
enum { FONT_SIZE=256+128*9+128*7 };
static uint8_t font[FONT_SIZE];
static int font_loaded;
static uint8_t *banks[3];
static unsigned font_language;
static size_t lengths[3];
/* 477E. The phrase bank 1D00F last loaded at 47B0. */
static unsigned phrase_bank=1;

static unsigned word(const uint8_t *p)
{
    return p[0] | (p[1]<<8);
}

void text_close(void)
{
    font_loaded=0;
    for (int i=0; i<3; ++i) {
        free(banks[i]);
        banks[i] = NULL;
    }
}

int text_init(void)
{
    return text_language(0);
}

int text_language(unsigned language)
{
    if (language>=7) return 0;
    size_t size, n[3];
    char name[24];
    /* 1CFE4. Command bank seven has its own glyphs and advance widths. */
    uint8_t *glyphs=archive_load(language==6 ? "DNCHAR2.BIN" : "DNCHAR.BIN",&size);
    uint8_t *buffer[3];
    for (int i=0;i<3;++i) {
        if (!i) sprintf(name,"COMMAND%u.HSQ",language+1);
        else sprintf(name,"PHRASE%u%d.HSQ",language+1,i);
        buffer[i]=archive_load(name,&n[i]);
    }
    if (!glyphs || size<FONT_SIZE || !buffer[0] || !buffer[1] || !buffer[2]) {
        free(glyphs);
        for (int i=0;i<3;++i) free(buffer[i]);
        return 0;
    }
    dialogue_voice_bases();                         /* 1CFB9 */
    text_close();
    memcpy(font,glyphs,FONT_SIZE);
    free(glyphs);
    font_loaded=1;
    font_language=language;
    memcpy(banks,buffer,sizeof banks);
    memcpy(lengths,n,sizeof lengths);
    return 1;
}

/* 1CF70 and 18944. IDs are one-based. A phrase may contain command
   references, numeric fields in the data segment, and FE page breaks. */
static unsigned command_id(unsigned code)
{
    switch (code) {
    case 0x81: return world.place_name_id;
    case 0x82: return world.place_suffix_id;
    case 0x83: return world.item_text_id;
    case 0x84: return world.job_text_id;
    case 0x85: return world.occupation_age_text_id;
    case 0x86: case 0x87: case 0x88: return world.skill_text_ids[code-0x86];
    case 0x89: return world.direction_text_id;
    case 0x8a: return world.region_name_id;
    case 0x8b: return world.player_name_id;
    case 0x8c: return world.equipment_name_id;
    default: return 0;
    }
}

/* The byte following 91 or 92 identifies the saved field. */
static unsigned number_value(unsigned code, unsigned field)
{
    if (code==0x91) {
        switch (field) {
        case offsetof(World,discovered_sietches): return world.discovered_sietches;
        case offsetof(World,troops_recruited): return world.troops_recruited;
        case offsetof(World,effective_morale): return world.effective_morale;
        case offsetof(World,troop_size): return world.troop_size;
        case offsetof(World,equipment_counts): return world.equipment_counts[0];
        case offsetof(World,stationed_enemies): return world.stationed_enemies;
        case offsetof(World,trade_price): return world.trade_price;
        case offsetof(World,days_late): return world.days_late;
        }
    } else if (code==0x92) {
        switch (field) {
        case offsetof(World,current_production): return world.current_production;
        case offsetof(World,accumulated_work): return world.accumulated_work;
        case offsetof(World,estimated_yield): return world.estimated_yield;
        case offsetof(World,mean_yield): return world.mean_yield;
        case offsetof(World,spice_stockpile): return world.spice_stockpile;
        case offsetof(World,previous_production): return world.previous_production;
        case offsetof(World,production_increase): return world.production_increase;
        case offsetof(World,production_decrease): return world.production_decrease;
        case offsetof(World,shipping_options): return world.shipping_options[0];
        case offsetof(World,shipping_options)+2: return world.shipping_options[1];
        case offsetof(World,shipping_options)+4: return world.shipping_options[2];
        case offsetof(World,shipping_options)+6: return world.shipping_options[3];
        case offsetof(World,emperor_demand): return world.emperor_demand;
        }
    }
    return 0;
}

/* 1BFA7. P addresses the byte after the day digits. The French
   bank keeps the plain suffix for 1er only. */
static void format_day_suffix(uint8_t *p)
{
    unsigned tens=p[-2], unit=p[-1]&15, index=0;
    if (tens!='1' && unit<4 && (unit!=1 || font_language!=1 || tens==' '))
        index=unit;
    memcpy(p,day_suffix[font_language][index],2);
}

/* 132C7, 15BB0 and 1BDFA write these figures into the command
   bank with 1D03C and 1E2E3 before the text is drawn. */
static void update_command_fields(unsigned id)
{
    uint8_t *p;
    switch (id) {
    case 115:
        if (world.occupation_age_text_id==115)
            set_command_decimal3(115,world.assignment_ticks>>4);
        break;
    case 194:
        p=set_command_decimal3(194,game_day());
        if (p) format_day_suffix(p);
        break;
    case 195: set_command_decimal3(195,world.charisma/2); break;
    case 226: set_command_decimal3(226,world.troops_recruited); break;
    }
}

/* 18A3B. A field can resolve the recording only once. The original
   comparisons use AL except for the second set of occupation names. */
unsigned voice_command_variant(unsigned flags,unsigned token,unsigned command)
{
    if (!(flags&16)) return VOICE_UNSELECTED;
    unsigned index;
    switch (token) {
    case 0x8b: return (uint8_t)(command-0x108);
    case 0x84:
        if (command==0x48) return 0;
        index=(uint8_t)(command-0x49);
        if (index<3) return index;
        index=(uint16_t)(command-0x18);
        if (index<12) return index;
        break;
    case 0x83: case 0x8c:
        index=(uint8_t)(command-0xe8);
        if (index<7) return index;
        break;
    case 0x86: case 0x87: case 0x88:
        index=(uint8_t)(command-0xd1);
        if ((flags&15)==1 && index<7) return index;
        break;
    case 0x85:
        if ((flags&15)==1) return command==0x74;
        break;
    case 0x89:
        index=(uint8_t)(command-0xda);
        if (index<8) return index;
        break;
    }
    return VOICE_UNSELECTED;
}

/* 18ACC decrements before the unsigned byte clamp. A zero value
   in a one-based field therefore selects the last recording. */
unsigned voice_number_variant(unsigned flags,unsigned field,unsigned value)
{
    if (!(flags&16)) return VOICE_UNSELECTED;
    unsigned last=8;
    switch (field) {
    case 0xcf: break;
    case 0x55: case 0x61: --value; last=4; break;
    case 0x44:
        if ((flags&15)!=1) return VOICE_UNSELECTED;
        --value;
        break;
    default: return VOICE_UNSELECTED;
    }
    value=(uint8_t)value;
    return value<last ? value : last;
}

typedef struct { unsigned flags, variant; } SpokenPhrase;

/* 188F1. DS:A840..A9CF, including the terminator. 1CF8B gets the
   dictionary base from the last offset in the phrase table. Port:
   also bound a final dictionary copy which could cross A9CF. */
enum { PHRASE_BYTES=0xa9cf-0xa840+1 };
static size_t unpack_phrase(const uint8_t *data,size_t length,size_t i,
                            uint8_t result[PHRASE_BYTES])
{
    unsigned table=word(data);
    if (table<2 || table>length || (table&1)) return 0;
    size_t dictionary=word(data+table-2), n=0;
    while (n<PHRASE_BYTES-1) {
        if (i>=length) return 0;
        unsigned code=data[i++];
        if (code==0xff) break;
        if (code<0xe0 || code==0xfe) {
            result[n++]=(uint8_t)code;
            continue;
        }
        if (length-i<2) return 0;
        unsigned ref=word(data+i);
        i+=2;
        size_t start=dictionary+(ref&0x3fff);
        size_t count=(code&15)|((ref>>10)&0x30);
        if (start>length || count>length-start || i>=length) return 0;
        if (count>PHRASE_BYTES-1-n) count=PHRASE_BYTES-1-n;
        memcpy(result+n,data+start,count);
        n+=count;
        if (data[i]==0xff) break;
        if (n<PHRASE_BYTES-1) result[n++]=' ';
    }
    result[n++]=0xff;
    return n;
}

/* 1899B. D0 carries two bytes, D1 four, D2..EF one. */
static unsigned control_bytes(unsigned code)
{
    return code==0xd0 ? 2 : code==0xd1 ? 4 : 1;
}

/* 18944 substitute_text_fields. Port: bounded recursion replaces the DOS stack. */
static int expand(unsigned bank, unsigned id, unsigned section,
                  char **out, char *end, unsigned depth, SpokenPhrase *spoken,uint16_t *next)
{
    if (depth) {
        /* 1CF70 on a nested reference: AX-1 with bit 11 set indexes
           the loaded phrase bank 47B0, else the command bank 47AC.
           Neither checks the table size, and 18996 reads the phrase
           bytes in place, without the 188F1 unpacking. */
        unsigned n=(id-1)&0xffff;
        bank=n&0x800 ? phrase_bank : 0;
        n&=0x7ff;
        if (!banks[bank] || depth>12 || 2*n+2>lengths[bank]) return 0;
        if (!bank) update_command_fields(n+1);
        id=n+1;
    } else if (bank>2 || !banks[bank] || !id) return 0;
    const uint8_t *data = banks[bank];
    size_t length = lengths[bank];
    if (length<2 || word(data)>length || (!depth && id>word(data)/2)) return 0;
    if (!bank && !depth) update_command_fields(id);
    size_t i = word(data+2*(id-1));
    uint8_t phrase[PHRASE_BYTES];
    if (bank && !depth) {
        phrase_bank=bank;                             /* 1CF78 1D00F */
        length=unpack_phrase(data,length,i,phrase);
        data=phrase;
        i=0;
    }
    /* 1894B runs on entry and continuation, not on a nested command. */
    int leading=!depth;
    while (i<length) {
        unsigned c = data[i++];
        if (leading && c==' ') continue;
        leading=0;
        if (c>=0xf0) {
            if (depth) return 1;                      /* 189B6 */
            if (c==0xff) return section==0;
            if (!section) {
                if (next) *next=(uint16_t)(0xa840+i); /* 189C8 */
                return 2;
            }
            --section;
            leading=1;
            continue;
        }
        if (c>=0xd0) {
            unsigned count=control_bytes(c);
            if (count>length-i) return 0;
            if (!section) {
                if (end-*out<(ptrdiff_t)count+1) return 0;
                *(*out)++=(char)c;
                memcpy(*out,data+i,count);
                *out+=count;
            }
            i+=count;
            continue;
        }
        if (c>=128 && c<144) {
            unsigned command;
            if (c==128) {
                if (i+2>length) return 0;
                command = data[i]*256+data[i+1];
                i+=2;
            } else {
                command = command_id(c);
            }
            if (!section && spoken && spoken->variant==VOICE_UNSELECTED)
                spoken->variant=voice_command_variant(spoken->flags,c,command);
            if (!section && !expand(0,command,0,out,end,depth+1,spoken,NULL))
                return 0;
        } else if (c>=144 && c<160) {
            if (i==length) return 0;
            unsigned at = data[i++];
            if (!section) {
                unsigned value = number_value(c,at);
                if (spoken && spoken->variant==VOICE_UNSELECTED)
                    spoken->variant=voice_number_variant(spoken->flags,at,value);
                char digits[8];
                int n = sprintf(digits,"%u",value);
                if (n>end-*out) return 0;
                memcpy(*out,digits,n);
                *out+=n;
            }
        } else if (!section) {
            if (*out==end) return 0;
            *(*out)++ = c==13 ? '\n' : c==0 ? ' ' : (char)c;
        }
    }
    return 0;
}

int text_read(unsigned bank, unsigned number,
              unsigned section, char *buffer, size_t capacity)
{
    return text_spoken(bank,number,section,buffer,capacity,0,NULL);
}

/* 189D3 and 1A8FF. Caption redraws must never draw a random voice.
   Retain the resolved suffix for replay separately from the page. */
int text_spoken(unsigned bank,unsigned number,unsigned section,char *buffer,
                size_t capacity,unsigned flags,unsigned *suffix)
{
    return text_spoken_page(bank,number,section,buffer,capacity,flags,suffix,NULL);
}

/* Port: rebuild A840 by section for redraws. Only active speech owns
   47B6, so a menu label or queued response cannot clobber its cursor. */
int text_spoken_page(unsigned bank,unsigned number,unsigned section,char *buffer,
                     size_t capacity,unsigned flags,unsigned *suffix,uint16_t *next)
{
    if (next) *next=0;
    SpokenPhrase choice={flags,VOICE_UNSELECTED};
    if (!capacity || !buffer) return 0;
    char *out = buffer;
    int result = expand(bank,number,section,&out,buffer+capacity-1,0,
                        suffix && (flags&16) ? &choice : NULL,next);
    if (suffix) {
        *suffix=section;
        if (result && (flags&16))
        {
            unsigned variant=choice.variant==VOICE_UNSELECTED ? random_masked(3) : choice.variant; /* 189DA */
            session.phrase_mode=(uint8_t)variant;           /* 18AC3 */
            session.line_flags&=~0x10;                      /* 18AC6 */
            *suffix|=variant;
        }
    }
    /* Port: present plain text to native layout. Strip whole control
       records only after substitution, including any embedded zeroes. */
    char *dest=buffer;
    /* 188E1 skips layout when a spoken section begins with a control. */
    if (result && !(next && out!=buffer && ((uint8_t)*buffer&0x80))) {
        for (char *src=buffer; src<out;) {
            unsigned code=(uint8_t)*src++;
            if (code>=0xd0) src+=control_bytes(code);
            else if (code<0xa0) *dest++=(char)code;
        }
    }
    *dest=0;
    return result;
}

int text_width(const char *s)
{
    int width = 0;
    if (font_loaded)
        for (; *s; ++s) width += font[*s & 127];
    return width;
}

/* D82C and D82E hold the pen, D830 and D832 the start of its line. */
static int text_x, text_y, text_left, text_top;
/* DBE4. Ink in the low byte and paper in the high byte. */
uint16_t text_colours;

static void draw_large_character(uint8_t *screen,unsigned c);
/* DS:2518 holds the glyph routine. */
void (*draw_character)(uint8_t *screen,unsigned c)=draw_large_character;

/* 1D04E */
void set_text_position(int x,int y)
{
    text_x=x;
    text_y=y;
    text_left=x;
    text_top=y;
}

/* 1D05F */
void get_text_position(int *x,int *y)
{
    *x=text_x;
    *y=text_y;
}

/* 1D068. The width table at 47A0 is the one measure_word keeps. */
void select_large_font(void)
{
    draw_character=draw_large_character;
}

/* 1D075 */
void select_small_font(void)
{
    draw_character=draw_small_character;
}

/* 1CF70. IDs with bit 800h after the decrement come from the phrase
   bank that 1CF78 loads. Nothing native reaches that path yet. The
   rest index the command bank at 47ACh. */
const uint8_t *get_text_pointer(unsigned id,const uint8_t **end)
{
    unsigned index=id-1;
    const uint8_t *data=banks[0];
    if ((index&0x800) || !data || lengths[0]<2 || word(data)>lengths[0] ||
        index>=word(data)/2) return NULL;
    size_t at=word(data+2*index);
    *end=data+lengths[0];
    return at<lengths[0] ? data+at : NULL;
}

/* DNVGA 38D1. CL columns and CH rows at DX,BX in AL ink and AH paper.
   The driver's address routine at 0C10 draws rows from 199 for any
   lower pen. Rows are written linearly within the 64K segment, so a
   wide row continues onto the next scanline and rows past the end of
   the segment wrap to the top. Paper 0 leaves the background. */
static void vga_draw_glyph(uint8_t *screen,int x,int y,const uint8_t *rows,int width,int height)
{
    uint8_t ink=(uint8_t)text_colours, paper=(uint8_t)(text_colours>>8);
    if ((unsigned)y>=200) y=199;
    for (int j=0;j<height;++j)
        for (int k=0;k<width && k<8;++k) {
            int bit=rows[j]&(128>>k);
            unsigned at=(320u*(unsigned)(y+j)+(unsigned)(x+k))&0xffff;
            if (at<64000 && (bit || paper)) screen[at]=bit ? ink : paper;
        }
}

/* 1D096. The pen advances before the driver draws at the old one.
   Callers pass codes below 80h. */
static void draw_large_character(uint8_t *screen,unsigned c)
{
    c&=127;
    const uint8_t *rows=font+256+9*c;
    int width=font[c], x, y;
    get_text_position(&x,&y);
    text_x+=width;
    vga_draw_glyph(screen,x,y,rows,width,9);
}

/* 1D12F */
void draw_small_character(uint8_t *screen,unsigned c)
{
    c&=127;
    const uint8_t *rows=font+256+9*128+7*c;
    int width=font[128+c], x, y;
    get_text_position(&x,&y);
    text_x+=width;
    vga_draw_glyph(screen,x,y,rows,width,7);
}

/* 1D1BB. FFh ends the string. 0Dh returns to the start column and moves
   down 10 lines, or 7 with the small font. Codes from 80h draw '@'. */
void draw_text_string(uint8_t *screen,const uint8_t *s,const uint8_t *end)
{
    while (s<end) {
        unsigned c=*s++;
        if (c==0xff) return;
        if (c==0x0d) {
            int step=draw_character==draw_small_character ? 7 : 10;
            text_x=text_left;
            text_top+=step;
            text_y+=step;
            continue;
        }
        if (c&0x80) c='@';
        draw_character(screen,c);
    }
}

/* 1D19B */
void draw_text_by_id(uint8_t *screen,unsigned phrase)
{
    const uint8_t *end=NULL, *s=font_loaded ? get_text_pointer(phrase,&end) : NULL;
    if (s) draw_text_string(screen,s,end);
}

/* 1D194. AX is the phrase, DX,BX the position, CL the ink and CH the
   paper. The routine falls into 1D19B. */
void draw_text_at(uint8_t *screen,unsigned phrase,int x,int y,uint16_t colours)
{
    text_colours=colours;
    set_text_position(x,y);
    draw_text_by_id(screen,phrase);
}

/* 1D16A. GENERIC letters have their own widths, two pixels apart. */
static const uint8_t *credit_letters;
static size_t credit_size;
static unsigned *credit_palette;

static void draw_credit_character(uint8_t *screen,unsigned c)
{
    int index=(int)(uint8_t)(c-32), x, y;
    const uint8_t *glyph=sprite_lookup(credit_letters,credit_size,index,NULL);
    get_text_position(&x,&y);
    if (!glyph) return;
    text_x+=glyph[0]+2;
    sprite_draw(credit_letters,credit_size,index,screen,credit_palette,x,y);
}

/* 1D08F */
static void select_credit_font(void)
{
    draw_character=draw_credit_character;
}

/* 115A8. The credit command is drawn literally, without expansion.
   The native letters are loaded for the call, so the previous glyph
   routine is restored afterwards. */
int text_credit(uint8_t *screen, unsigned *palette, unsigned phrase)
{
    const uint8_t *end=NULL;
    if (!phrase || !font_loaded || !get_text_pointer(phrase,&end)) return 0;
    size_t size;
    uint8_t *letters=archive_load("GENERIC.HSQ",&size);
    if (!letters) return 0;
    credit_letters=letters;
    credit_size=size;
    credit_palette=palette;
    void (*saved)(uint8_t *,unsigned)=draw_character;
    select_credit_font();
    draw_text_at(screen,phrase,10,157,text_colours);
    draw_character=saved;
    credit_letters=NULL;
    free(letters);
    return 1;
}

/* 1D1A6. AX and CX exchange at 1D1B3. FFFFh ends the phrase list. */
void draw_positioned_labels(uint8_t *screen,const uint16_t *labels)
{
    for (;;) {
        unsigned phrase=*labels++;
        if (phrase==0xffff) return;
        int x=*labels++;
        int y=*labels++;
        uint16_t colours=*labels++;
        update_command_fields(phrase);
        draw_text_at(screen,phrase,x,y,colours);
    }
}

/* 1E297, reached from 1E290. Three character cells, blanking leading
   zeros of the hundreds and tens. */
static void print_three_digits(uint8_t *screen,unsigned value)
{
    unsigned blank=0;
    unsigned hundreds=(value/100)&255, rest=value%100;
    unsigned c='0'+hundreds;
    if (c=='0') {
        c=' ';
        blank=1;
    }
    draw_character(screen,c);
    unsigned tens='0'+rest/10, units='0'+rest%10;
    if (blank && tens=='0') tens=' ';
    draw_character(screen,tens);
    draw_character(screen,units);
}

/* 1E290 */
void print_three_digits_at(uint8_t *screen,int x,int y,unsigned value)
{
    set_text_position(x,y);
    print_three_digits(screen,value);
}

/* 1E295 */
void print_decimal_byte(uint8_t *screen,unsigned value)
{
    print_three_digits(screen,value&255);
}

/* 1D03C. Skip to the first digit, then past the digits. The result
   addresses the byte following the field. */
uint8_t *skip_decimal_field(uint8_t *p,const uint8_t *end)
{
    while (p<end && (uint8_t)(*p-'0')>9) ++p;
    if (p<end) ++p;
    while (p<end && (uint8_t)(*p-'0')<=9) ++p;
    return p;
}

/* 1E2F6 and 1E2FE. BX nonzero keeps a zero in the tens. */
static void store_hundreds(uint8_t *p,unsigned value,unsigned bx,int test)
{
    unsigned hundreds='0'+value/100;
    if (test && hundreds=='0') {
        hundreds=' ';
        bx=0;
    }
    p[-3]=(uint8_t)hundreds;
    unsigned tens='0'+value%100/10, units='0'+value%10;
    if (!bx && tens=='0') tens=' ';
    p[-2]=(uint8_t)tens;
    p[-1]=(uint8_t)units;
}

/* 1E2E3. Three characters ending before P, clamped at 999. */
void format_decimal3(uint8_t *p,unsigned value)
{
    if (value>=1000) value=999;
    store_hundreds(p,value,100,1);
}

/* 1E31C. Five characters ending before P. */
void format_decimal5(uint8_t *p,unsigned value)
{
    unsigned bx=1000;
    value&=0xffff;
    unsigned thousands=value/1000, rest=value%1000;
    unsigned high='0'+thousands/10%10, low='0'+thousands%10;
    if (high=='0') {
        high=' ';
        if (low=='0') {
            low=' ';
            bx=0;
        }
    }
    p[-5]=(uint8_t)high;
    p[-4]=(uint8_t)low;
    if (bx) store_hundreds(p,rest,bx,0);
    else store_hundreds(p,rest,1,1);
}

/* 1E2DB. Update the command text in place. SI is left after the
   field for 1BFA7. */
uint8_t *set_command_decimal3(unsigned id,unsigned value)
{
    const uint8_t *end=NULL;
    uint8_t *p=(uint8_t *)get_text_pointer(id,&end);
    if (!p) return NULL;
    p=skip_decimal_field(p,end);
    format_decimal3(p,value);
    return p;
}

/* Expanded text keeps newlines as 0Dh and ends at FFh in the DOS
   buffer at A6B0, which 1886E hands to 1D1BB. */
static void draw_expanded_text(uint8_t *screen,const char *s)
{
    uint8_t buffer[512];
    size_t n=0;
    for (; *s && n<sizeof buffer-1; ++s)
        buffer[n++]=*s=='\n' ? 0x0d : (uint8_t)*s;
    buffer[n++]=0xff;
    draw_text_string(screen,buffer,buffer+n);
}

void text_draw(uint8_t *screen, int x, int y, unsigned colour, const char *s)
{
    if (!font_loaded) return;
    select_large_font();
    text_colours=(uint8_t)colour;
    set_text_position(x,y);
    draw_expanded_text(screen,s);
}

/* Direct labels use character codes 1..3 for trend arrows and paint
   the entire glyph cell, including its paper. */
void text_label(uint8_t *screen,int x,int y,uint8_t ink,uint8_t paper,int small,const char *label)
{
    if (!font_loaded) return;
    if (small) select_small_font();
    else select_large_font();
    text_colours=(uint16_t)(ink|paper<<8);
    set_text_position(x,y);
    draw_expanded_text(screen,label);
}

void text_small_on(uint8_t *screen,int x,int y,uint8_t ink,uint8_t paper,const char *label)
{
    text_label(screen,x,y,ink,paper,1,label);
}

void text_small(uint8_t *screen,int x,int y,uint8_t ink,const char *label)
{
    text_label(screen,x,y,ink,0,1,label);
}

/* Extra-long warnings can exceed the four normal lines of the panel. */
static void compact_caption(uint8_t *screen, const char *s)
{
    memset(screen+152*320,0,48*320);
    for (int y=152; *s && y<200; y+=8) {
        char line[128];
        int width=0, n=0, space=-1;
        while (*s==' ') ++s;
        while (s[n] && s[n]!='\n' && n<127) {
            width += font[s[n]&127];
            if (width>310) break;
            if (s[n]==' ') space=n;
            line[n]=s[n];
            ++n;
        }
        if (s[n] && s[n]!='\n' && space>0) n=space;
        line[n]=0;
        text_draw(screen,(320-text_width(line))/2,y,255,line);
        s+=n;
        if (*s=='\n') ++s;
    }
}

typedef struct {
    int words,space,remainder;
} Line;

static const char *word_end(const char *s)
{
    while (*s && *s!=' ' && *s!='\n') ++s;
    return s;
}

/* 18ED3 keeps the width table loaded at the start of a word.
   Font changes affect measurement starting at the next word, even
   though they take effect immediately when drawing. */
static int measure_word(const char *s,const char *end,const uint8_t **table)
{
    const uint8_t *widths=*table;
    uint8_t pixels=0;
    while (s<end) {
        unsigned c=*s++&127;
        if (c==6) *table=font+128;
        else if (c==8) *table=font;
        else if (c>=9) pixels+=widths[c];
    }
    return pixels;
}

/* 18E9E distributes the unused pixels over the gaps between words. */
static Line measure_line(int words,int extra)
{
    int gaps=words>1 ? words-1 : 1;
    return (Line){words,6+extra/gaps,extra%gaps};
}

/* 18E16 reserves a trailing space until the next word fails to fit.
   The active width table at DS:47A0 survives balloon sizing retries. */
static int wrap_phrase(Line *rows,int limit,const char *s,int width,
                       const uint8_t **table,int initial_advance)
{
    int count=0,words=0,remaining=width;
    /* 18EFB. Only the first letter in a Book entry uses a sprite width. */
    if (initial_advance) remaining+=font[*s&127]-initial_advance;
    while (*s) {
        if (*s==' ') {
            ++s;
            continue;
        }
        if (count>=limit) return -1;
        if (*s=='\n') {
            ++s;
            rows[count++]=measure_line(words,0);
        } else {
            const char *end=word_end(s);
            int pixels=measure_word(s,end,table);
            s=end;
            if (!pixels) continue;
            if (pixels>remaining) {
                if (!words || pixels>width) return -1;
                rows[count++]=measure_line(words,remaining+6);
                if (count>=limit) return -1;
                remaining=width;
                words=0;
            }
            ++words;
            remaining-=pixels+6;
            if (remaining>=0) continue;
            rows[count++]=measure_line(words,remaining+6);
        }
        remaining=width;
        words=0;
    }
    if (words) rows[count++]=measure_line(words,0);
    if (count) rows[count-1]=measure_line(rows[count-1].words,0);
    /* 18E18 clears 478C and 18EA3 adds the words of each line. */
    session.phrase_words=0;
    for (int i=0;i<count;++i) session.phrase_words=(uint8_t)(session.phrase_words+rows[i].words);
    return count;
}

static int wrap(Line *rows,int limit,const char *s,int width)
{
    const uint8_t *table=font;
    return wrap_phrase(rows,limit,s,width,&table,0);
}

/* 18BE9. Inside a word 01 exchanges ink and paper, while 06 and 08
   select the small and large font. Other codes go to the glyph routine. */
static void draw_phrase_word(uint8_t *screen,const char *s,const char *end)
{
    for (; s<end; ++s) {
        unsigned c=(unsigned char)*s&127;
        if (c==6) select_small_font();
        else if (c==8) select_large_font();
        else if (c==1) text_colours=(uint16_t)(text_colours<<8|text_colours>>8);
        else draw_character(screen,c);
    }
}

/* 18DF0 suppresses justification throughout if any gap reaches 30.
   18B91 then consumes the recorded word count for each row. */
static void paragraph(uint8_t *dst,const char *s,const Line *rows,int n,int left,int y,
                      uint8_t ink,int initial_advance)
{
    /* 18B11, 18B66 and 18DF0. The subtitle strip uses layout 1,
       vertically centred boxes use layout 9. Keep the margins and
       dimensions set by 18F28 as the input to each layout pass. */
    session.phrase_spacing=10;
    for (int i=0;i<n;++i) if (rows[i].words && rows[i].space>=30)
        session.phrase_layout&=0xfe;
    int justify=session.phrase_layout&1;
    select_large_font();
    text_colours=ink;
    for (int i=0;i<n;++i,y+=session.phrase_spacing) {
        const Line *line=&rows[i];
        set_text_position(left,y);
        if (i==0 && initial_advance) {
            ++s;
            text_x+=initial_advance;
        }
        for (int word=0;word<line->words && *s;++word) {
            const char *end=word_end(s);
            draw_phrase_word(dst,s,end);
            text_x+=justify ? line->space+(word<line->remainder) : 6;
            s=end;
            while (*s==' ' || *s=='\n') ++s;
        }
    }
}

/* 18F28 prepare_phrase_background. BP is the DS address selected by
   18CCD. Keep the full text width even when 1BE2 clips the right edge.
   The callers draw the corresponding sprite or scratch page. */
static void prepare_phrase_background(uint16_t bp,TextBox rect,
                                      uint16_t left,uint16_t right,uint16_t top,uint16_t bottom)
{
    session.phrase_layout=bp==0x223c ? 1 : 9; /* 18CCD, 18D69 */
    session.margin_left=left;
    session.margin_right=right;
    session.margin_top=top;
    session.margin_bottom=bottom;
    session.phrase_shown=bp;
    ui.caption.bounds.left=rect.x;
    session.phrase_x=session.phrase_origin_x=(uint16_t)(rect.x+left);
    ui.caption.bounds.top=rect.y;
    session.phrase_y=session.phrase_origin_y=(uint16_t)(rect.y+top);
    session.phrase_width=(uint16_t)(rect.width-left-right);
    session.phrase_height=(uint16_t)(rect.height-top-bottom);
    uint16_t edge=(uint16_t)(rect.x+rect.width);
    ui.caption.bounds.right=edge<320 ? edge : 320;
    ui.caption.bounds.bottom=(uint16_t)(rect.y+rect.height);
    /* Port: 46EB is scoped to clock polling on the map. The renderer
       also receives 2244 directly from the report and march callers. */
    if (session.display_flags || bp==0x2244) {             /* 18FD1 */
        ui.caption.flags=0x80;
        ui.caption.handler=NEAR_TROOP_REPORT;
        return;
    }
    if (world.book_enabled || ui.opening || session.defeat) return;
    if (bp==0x223c) {                                     /* 1900B -> 18895 */
        ui.viewport.flags=(uint16_t)((ui.viewport.flags&0xff00)|(~world.current_view&0x80));
        ui.caption.bounds=(PanelBounds){0,0,0,0};
        ui.caption.flags=0x80;
        return;
    }
    ui.caption.flags=0x80;
    ui.viewport.flags=0x80;
    ui.caption.handler=NEAR_CAPTION;
}

/* 18CCD choose_phrase_rectangle leaves CF clear on every path (18DCC
   or ax,ax; 18DEE clc). The rectangle is the BP each native caller
   passes to 18F28. */
static int choose_phrase_rectangle_carry(void)
{
    return 0;
}

/* 18B10 return_without_phrase_rectangle: the RET of 18B19 jb 18B10. */
static void return_without_phrase_rectangle(void)
{
}

/* 18B16..18B1B: call 18CCD, jb 18B10, then 18F28. */
static void select_phrase_rectangle(uint16_t bp,TextBox rect,
                                    uint16_t left,uint16_t right,uint16_t top,uint16_t bottom)
{
    if (choose_phrase_rectangle_carry()) {
        return_without_phrase_rectangle();
        return;
    }
    prepare_phrase_background(bp,rect,left,right,top,bottom);
}

/* 18888 retains the obituary even with speech-only playback. 18CFB
   reserves the left portion of the box for the narrator's portrait.
   18F94 leaves the final movie frame intact underneath the lettering. */
void text_obituary(uint8_t *page,const char *s)
{
    if (!font_loaded || !page || !s) return;
    Line rows[19];
    int width=obituary_text.width-72-16;
    int height=obituary_text.height-8-8;
    int count=wrap(rows,19,s,width);
    if (count<=0) return;
    select_phrase_rectangle(0x224c,obituary_text,72,16,8,8);
    int padding=height-10*count;
    int x=obituary_text.x+72;
    int y=obituary_text.y+8+(padding>0 ? padding/2 : 0);
    paragraph(page,s,rows,count,x,y,240,0);
}

/* 18D4A uses ink 6 in the full-width rectangle at DS:2275. */
void text_caption(uint8_t *screen,const char *s)
{
    if (!font_loaded || !screen || !s) return;
    Line rows[4];
    select_phrase_rectangle(0x2275,(TextBox){0,153,320,47},0,0,0,0);
    int n=wrap(rows,4,s,320);
    if (n<0) {
        uint8_t *scratch=select_scratch_buffer();
        compact_caption(scratch,s);
        memmove(screen+152*320,scratch+152*320,48*320);
        return;
    }
    memset(screen+152*320,0,48*320);
    paragraph(screen,s,rows,n,0,153+(47-10*n)/2,6,0);
}

/* 19F82 select_dialogue_font. DBE4 is set before measuring lines,
   including when the previous control left the small font active. */
void select_dialogue_font(void)
{
    text_colours=0x00f0;
    select_large_font();
}

/* 17A41 and 180FD. The chief's panel reserves five pixels on the
   right and one at the bottom of the DS:2244 rectangle. */
void text_chief(uint8_t *screen,int x,int y,int height,const char *s)
{
    if (!font_loaded || !screen || !s) return;
    select_dialogue_font();                           /* 18102, 182FA */
    Line rows[12];
    select_phrase_rectangle(0x2244,(TextBox){(uint16_t)x,(uint16_t)y,153,(uint16_t)height},0,5,0,1);
    int count=wrap(rows,12,s,session.phrase_width);
    int padding=height-1-10*count;
    if (count>0) paragraph(screen,s,rows,count,x,y+(padding>0 ? padding/2 : 0),240,0);
}

void text_march(uint8_t *screen,int x,int y,const char *s)
{
    text_chief(screen,x,y,25,s);
}

void text_report(uint8_t *screen,int x,int y,const char *s)
{
    text_chief(screen,x,y,63,s);
}

int text_subtitles(uint8_t *overlay,const char *s,unsigned outline)
{
    if (!font_loaded || !overlay || !s) return 0;
    Line rows[14];
    int n=wrap(rows,14,s,288);
    if (n<=0) return 0;
    select_phrase_rectangle(0x223c,(TextBox){0,0,320,71},16,16,1,0);
    /* 19025 positions the scratch buffer at 146 - (1 + 10 * n).
       19046 outlines only the four immediate neighbours of each pixel. */
    memset(overlay,0,64000);
    session.caption_top=(uint16_t)(146-(1+10*n)); /* 1903D */
    int y=session.caption_top+1;
    paragraph(overlay,s,rows,n,16,y,15,0);
    for (int i=y*320;i<146*320;++i) if (overlay[i]==15) {
        static const int delta[]={-1,1,-320,320};
        for (int j=0;j<4;++j) {
            uint8_t *edge=overlay+i+delta[j];
            if (!*edge) *edge=(uint8_t)outline;
        }
    }
    return 1;
}

/* 18D8A. The first fitting box sometimes grows one size, in which
   case the text is measured again against the new width. A phrase
   needing the largest box never consumes a random number. The margins
   are the 4784..478A words the last layout left: 19F6A's 40, 16, 16
   and 16 in a dialogue, 18D69's after a subtitle. */
int text_balloon(uint8_t *overlay,const char *s,unsigned left,int *roll)
{
    if (!font_loaded || !overlay || !s || !roll || left>128) return 0;
    static const int top[]={14,16,8}, height[]={72,86,97};
    /* Long entries can exhaust the vertical padding in the largest
       box. Never draw beyond the bottom of the 200-line page. */
    Line rows[19];
    int i,n;
    const uint8_t *table=font;
    int across=session.margin_left+session.margin_right;
    uint16_t mtop=session.margin_top, mbottom=session.margin_bottom;
    for (i=0;;++i) {
        n=wrap_phrase(rows,19,s,192+8*i-across,&table,0);
        if (n>0 && n*10+mtop+mbottom<height[i]) break;
        if (i==2) {
            mtop=mbottom=0;                               /* 18DBE */
            break;
        }
    }
    if (i<2) {
        if (*roll<0) *roll=random_masked(1);              /* 18DD3 */
        if (*roll) {
            ++i;
            n=wrap_phrase(rows,19,s,192+8*i-across,&table,0);
        }
    }
    if (n<=0) return 0;
    /* 18FBF calls 1C370 with ICONES sprite 28. The balloon can
       extend beyond the right edge, but its text margin stays put. */
    size_t size;
    uint8_t *icons=archive_load("ICONES.HSQ",&size);
    unsigned palette[256]={0};
    memset(overlay,0,64000);

    select_phrase_rectangle((uint16_t)(0x2224+8*i),
        (TextBox){(uint16_t)left,(uint16_t)top[i],(uint16_t)(192+8*i),(uint16_t)height[i]},
        session.margin_left,session.margin_right,mtop,mbottom);
    int ok=icons && sprite_tile(icons,size,28,overlay,palette,left,top[i],
                                ui.caption.bounds.right,ui.caption.bounds.bottom);
    free(icons);
    if (!ok) return 0;
    int padding=height[i]-mtop-mbottom-10*n;                    /* 18B66 */
    paragraph(overlay,s,rows,n,(int)left+session.margin_left,
              top[i]+mtop+(padding>0 ? padding/2 : 0),240,0);
    return 1;
}

/* 1B126. A leading blank suppresses an empty speaker prefix. Each
   nonempty field contributes one space before the next. */
enum { PHRASE_BASE=0xa6b0 };
static char phrase_buffer[0xa9d2-PHRASE_BASE];

void begin_phrase_buffer(void)
{
    session.phrase_cursor=PHRASE_BASE;
    phrase_buffer[0]=0;
}

/* 1A005. If a preceding fragment already occupies A6B0, a leading
   control byte ends it in place of the last separator. In this case
   the caller backs SI up one record. Otherwise append and substitute
   the selected phrase before handing the combined text to layout. */
int finish_phrase_buffer(unsigned bank,unsigned id,char *out,size_t capacity)
{
    if (session.phrase_cursor==PHRASE_BASE) return 0;
    unsigned used=(uint16_t)(session.phrase_cursor-PHRASE_BASE);
    if (!used || used>=sizeof phrase_buffer || used>=capacity ||
        bank>2 || !banks[bank] || lengths[bank]<2 || !id ||
        word(banks[bank])>lengths[bank] || id>word(banks[bank])/2) return -1;
    unsigned at=word(banks[bank]+2*(id-1));
    if (at>=lengths[bank]) return -1;
    memcpy(out,phrase_buffer,used);
    if (banks[bank][at]&0x80) {
        out[used-1]=0;                          /* 1A01F: FF in DOS */
        return 2;
    }
    return text_read(bank,id,0,out+used,capacity-used) ? 1 : -1;
}

static int append_book_text(char *text,size_t capacity,unsigned bank,unsigned id)
{
    size_t length=strlen(text);
    if (length+1>=capacity || !text_read(bank,id,0,text+length,capacity-length-1)) return 0;
    if (!text[length] || text[length]==' ') text[length]=0;
    else {
        length=strlen(text);
        text[length]=' ';
        text[length+1]=0;
    }
    session.phrase_cursor=(uint16_t)(PHRASE_BASE+strlen(text)); /* 1B141 */
    return 1;
}

/* 1D082, 1D0E3, 1D0FF. BOOK sprites 5..13 have their own advance
   widths, independent of the visible width of the illuminated letter. */
static int book_initial(char letter,int *advance)
{
    static const char letters[]="ADELOPSTU";
    static const uint8_t widths[]={33,30,28,33,25,24,24,23,31};
    const char *p=strchr(letters,letter);
    if (!letter || !p) return 0;
    *advance=widths[p-letters];
    return 5+(int)(p-letters);
}

/* 1B039, 18D1B and 18FF5. Centre the paragraph within the 132-pixel
   writing area, with a 60-pixel left and a 50-pixel right margin. */
int book_text(uint8_t *screen,unsigned *pal,const uint8_t *book,size_t size,
              unsigned actor,unsigned bank,unsigned phrase,int number,unsigned topic)
{
    begin_phrase_buffer();                         /* 1B03E */
    char *text=phrase_buffer;
    if (!font_loaded || !append_book_text(text,sizeof phrase_buffer,0,243+actor) ||
        !append_book_text(text,sizeof phrase_buffer,bank,phrase) || !*text) return 0;
    text[strlen(text)-1]=0;
    int advance=0,initial=book_initial(*text,&advance);
    const uint8_t *widths=font;
    Line rows[27];  /* A9D2..AA75 holds 27 six-byte records. */
    int count=wrap_phrase(rows,sizeof rows/sizeof rows[0],text,210,&widths,advance);
    if (count<=0) return 0;
    select_phrase_rectangle(0x2265,(TextBox){0,0,320,152},60,50,10,10);
    for (int y=0;y<152;y+=29)
        for (int x=0;x<320;x+=33)
            if (!sprite_draw_clipped(book,size,3,screen,pal,x,y,0,0,320,152)) return 0;
    int y=10+(count<14 ? (132-count*10)/2 : 0);
    if (initial && !sprite_draw(book,size,initial,screen,pal,60,y>19 ? y-19 : 0)) return 0;
    paragraph(screen,text,rows,count,60,y,100,advance);
    memset(screen,83,320);
    memset(screen+151*320,83,320);
    for (int row=1;row<151;++row) screen[320*row]=screen[320*row+319]=83;
    y+=10*count;
    int ornament=(140+y)/2;
    if (ornament<138 && !sprite_draw(book,size,4,screen,pal,147,ornament)) return 0;
    /* 1B0D1. 1D194 writes linearly. The German label extends to the
       next scanline. */
    if (number!=1) {
        select_large_font();
        draw_text_at(screen,259+topic,250,139,100);
    }
    /* 1B0D4 */
    set_text_position(306,3);
    text_colours=83;
    unsigned tens='0'+(unsigned)number/10%10, units='0'+(unsigned)number%10;
    if (tens=='0') tens=' ';
    draw_small_character(screen,tens);
    draw_small_character(screen,units);
    return 1;
}

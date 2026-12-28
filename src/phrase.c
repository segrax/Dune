/* 18888..18960 and 18B11: present_phrase and the rectangle 18CCD
   chooses for it. Every phrase the game shows with its caption goes
   through present_phrase (188AF), or present_phrase_section (188D2) for
   a later section of the same phrase. */
#include "phrase.h"
#include "game.h"
#include "map.h"
#include "mixer.h"
#include "portrait.h"
#include "state.h"
#include "text.h"
#include "variant.h"

char phrase_page[1024];
unsigned phrase_suffix;

static const DialogueLine *spoken_line;
/* The phrase 1CF70 selected and 188F1 unpacked into A840, which 47B6
   points into for the next section. */
static uint16_t unpacked;
static uint8_t *target=page;

void phrase_select_line(const DialogueLine *spoken)
{
    spoken_line=spoken;
}

uint8_t *phrase_select_buffer(uint8_t *buffer)
{
    uint8_t *previous=target;
    target=buffer ? buffer : page;
    return previous;
}

/* 18B11 draw_phrase. 18C8A erases the previous phrase (in each native
   layout), then 18CCD chooses the rectangle in this order:
   46EB set, 2244 on the map (18CDC); 47C4 FFFFh, the obituary's 224C
   (18CFB); C6, the book's 2265 (18D1B), which only 1B039 book_text
   lays out, since 1A034 skips 188AF while it is set; 227D, the opening
   strip 2275 (18D4A); 28E7 clear, the subtitles 223C (18D61); else the
   balloon (18D8A). 18F28 and the layout loop follow in each layout. */
int draw_phrase(const char *s)
{
    if (session.display_flags)                          /* 18CD7 */
        return map_phrase(target,palette,s);            /* 18CDC..18CF5 */
    if (session.speaker==0xffff) {                      /* 18CFB */
        text_obituary(target,s);
        return 1;
    }
    if (ui.opening) {                                   /* 18D4A */
        text_caption(target,s);
        return 1;
    }
    portrait_phrase(target,palette,s,ui.captions);      /* 18D61, 18D8A */
    return 1;
}

/* 188E1. A page that starts with a control (bit 7) is not laid out. */
static int draw_phrase_page(void)
{
    if ((uint8_t)phrase_page[0]&0x80) return 1;         /* 188E1..188E4 */
    return draw_phrase(phrase_page);                    /* 188E7 18B11 */
}

/* 18888 present_without_caption. During the defeat 1888D still draws
   the page (188E1). */
static int present_without_caption(void)
{
    if (session.defeat) return draw_phrase_page();      /* 18888 */
    session.phrase_shown=1;                             /* 1888F */
    ui.viewport.flags=(uint16_t)((ui.viewport.flags&0xff00)|(~world.current_view&0x80));
    ui.caption.bounds=(PanelBounds){0,0,0,0};          /* 188A1 */
    ui.caption.flags=0x80;
    return 1;
}

/* 188DA present_phrase_page, after 18944 has substituted the page into
   A6B0: 28E7 at 2 (speech only) goes to 18888, otherwise to 188E1. */
static int present_phrase_page(void)
{
    if (ui.captions>=MIXER_NO_SUBTITLES)                /* 188DA */
        return present_without_caption();               /* 188DF 18888 */
    return draw_phrase_page();                          /* 188E1 */
}

/* 188D2 present_phrase_section. 18944 substitutes the section of A840
   into A6B0, and 189C8 leaves the next one in 47B6; then 188DA presents
   it. Port: PART counts the sections from the start of the phrase,
   which 1CF70 took from the phrase bank 47B0 for bit 800h (the line's
   bank, and its flags at 47DE choose the voice) and from the command
   bank 47AC otherwise. */
int present_phrase_section(unsigned part)
{
    uint16_t next=0;
    int ok=unpacked&0x800
        ? dialogue_spoken_page(spoken_line,part,phrase_page,sizeof phrase_page,
                               &phrase_suffix,&next)
        : text_spoken_page(0,unpacked,part,phrase_page,sizeof phrase_page,0,
                           &phrase_suffix,&next);       /* 188D6 18944 */
    if (!ok) return 0;
    session.phrase_next=next;                           /* 189C8 */
    return present_phrase_page();                       /* 188DA */
}

/* 188AF present_phrase. Zero is ignored; AX goes to 4780 and 47E0 is
   cleared. With 46EB bit 6 (the overview inset) 188C2 clears the bit
   and 188C7 goes to 180DF, whose 18106 enters 188AF again with the same
   phrase. Otherwise 1CF70 and 188F1 select and unpack the phrase and
   188D2 presents its first section. */
int present_phrase(uint16_t phrase)
{
    if (!phrase) return 1;                              /* 188B1 */
    session.phrase=phrase;                              /* 188B3 */
    session.phrase_mode=0;                              /* 188B6 */
    if (session.display_flags&0x40) {                   /* 188BB */
        session.display_flags&=0xbf;                    /* 188C2 */
        return map_scene_march_prompt(target,palette,phrase) ? 2 : 0; /* 188C7 180DF */
    }
    unpacked=phrase;                                    /* 188CA 1CF70, 188CF 188F1 */
    return present_phrase_section(0);                   /* 188D2 */
}

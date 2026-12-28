#include "visions.h"
#include "book_turn.h"
#include "dispatch.h"
#include "effects.h"
#include "archive.h"
#include "game.h"
#include "hud.h"
#include "init.h"
#include "dialogue.h"
#include "play.h"
#include "portrait.h"
#include "sprite.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HISTORY_BASE = 0xaa, MAX_PAGES = 80 };
static uint8_t *book;
static size_t book_size;
static int clip, running;
static uint64_t elapsed, next_sample;
/* The credits film: the tick 109EF started it at, the port's leftover
   milliseconds of visions_tick and its decoding status. */
static uint32_t credits_start;
static unsigned credits_remainder;
static int credits_status;

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

static void store(uint8_t *p, unsigned value)
{
    p[0]=(uint8_t)value;
    p[1]=(uint8_t)(value>>8);
}

static int pages(void)
{
    unsigned end=world.history_end;
    if (end<HISTORY_BASE || end>HISTORY_BASE+2*MAX_PAGES || (end&1)) return 0;
    return (end-HISTORY_BASE)/2;
}

/* 1A05E. CS 00AA through 014B holds up to 80 words and a terminator. */
void visions_record(unsigned actor, unsigned offset)
{
    if (actor>16 || offset<2 || offset+4>dialogue.size ||
        offset>0x11f4 || (offset&3)!=2) return;
    const uint8_t *record=script_data+offset;
    if (!(record[2]&12) || (record[0]&128)) return;
    int n=pages();
    if (n>=MAX_PAGES) return;
    unsigned key=(actor<<11) | ((offset-2)>>2);
    store(story_history+2*n,key);
    store(story_history+2*n+2,0);
    world.history_end=(uint16_t)(HISTORY_BASE+2*n+2);
}

/* 1B270 replaces its own first instruction with RET after one use.
   Keep the latch outside save data. Reserve room for the terminator. */
int visions_append_movies(void)
{
    static int appended;
    unsigned end=world.history_end;
    if (appended || end<HISTORY_BASE || (end&1) ||
        end-HISTORY_BASE>sizeof story_history-22) return 0;
    uint8_t *dest=story_history+(end-HISTORY_BASE);
    memcpy(dest,clip_keys+4,20);
    store(dest+20,0);
    world.history_end=(uint16_t)(end+20);
    appended=1;
    return 1;
}

/* CS:[SI] for 1B150 and 1B046: CS 00A8 is the zero word before the
   history (the cover), 00AA.. the pages up to their zero terminator. */
static unsigned history_word(unsigned si)
{
    if (si<HISTORY_BASE || si+2>HISTORY_BASE+sizeof story_history) return 0;
    return word(story_history+(si-HISTORY_BASE));
}

/* The phrase record of a history word (DS AA78h+4*(key&7FFh) in DOS). */
static const uint8_t *phrase_entry(unsigned key)
{
    unsigned offset=2+4*(key&2047);
    if (!(key&2047) || offset+4>dialogue.size || offset>0x11f4) return NULL;
    return script_data+offset;
}

/* 1B150 seek_book_page: from SI step DX (made at least 2 after the first
   step) over the history until its zero word; a page whose topic bits
   (flags and BL) are 0 or BH counts, and the CX-th such page is DI. 0
   when there is none. */
static unsigned seek_book_page(unsigned bx,unsigned si,int cx,int dx)
{
    unsigned di=0;
    for (;;) {
        si=(unsigned)((int)si+dx);                     /* 1B152 */
        dx|=2;                                         /* 1B154 */
        const uint8_t *p=phrase_entry(history_word(si)); /* 1B157 */
        if (!p) break;                                 /* 1B15E */
        unsigned al=p[2]&(bx&255);                     /* 1B168 */
        if (al && al!=(bx>>8)) continue;               /* 1B16D */
        di=si;                                         /* 1B173 */
        if (!--cx) break;                              /* 1B175 */
    }
    return di;
}

/* 1B147 find_book_entry: the first page of BX's topic. */
static unsigned find_book_entry(unsigned bx)
{
    return seek_book_page(bx,0xa8,1,2);
}

/* 1AF00 update_book_topics. Topics 1..3 of 2034 without a page get
   4000h and keep their labels; 1D445 ignores such a row. */
static void update_book_topics(void)
{
    for (unsigned bh=4;bh<=12;bh+=4) {
        unsigned ax=find_book_entry(bh<<8|0x1c) ? 0 : MENU_DISABLED; /* 1AF04 */
        MenuEntry *si=&ui.book_menu[bh/4];       /* 1AF12 */
        si->text=(uint16_t)((si->text&~MENU_DISABLED)|ax);
    }
}

/* 1B254. Only the twelve exact actor and phrase combinations in the
   descriptor list have the film icon. */
static int lookup(unsigned key)
{
    for (int i=0; i<12; ++i)
        if (word(clip_keys+2*i)==key) return 25+i;
    return 0;
}

/* What the book's transition draws: 1AF43 the cover, 1B039
   draw_book_page the page at 11BF, 1797 the credits that 1B016 started. */
enum { BOOK_COVER, BOOK_PAGE, BOOK_CREDITS };

/* 10A3E stop_credits_timer: si 0A16, jmp 1DA5F. The port's film closes
   with it. */
static void stop_credits_timer(void)
{
    remove_timed_callback(TIMED_CREDITS_MOVIE);        /* 10A3E */
    if (running) movie_close(&movie);
    running=0;
}

/* 10A16 credits_movie_tick keeps DBDA around 10A23, whose Book path
   (227D clear) is 1C07C (the back page), the 1C9F4 poll of one frame
   when it is due and 1C4DD present_view_rect (the window presents the
   page). Port: the film closes after its last frame, which stays on the
   page; 10A3E removes the callback when a topic or page changes. */
static void credits_movie_tick(void)
{
    if (!running || clip!=20) return;
    if (credits_due(5ull*(uint32_t)(runtime.ticks-credits_start)) && /* 10A2A 1C9F4 */
        movie_next(&movie,page,palette)!=1) credits_status=-1;
    if (credits_status<0 || movie_finished(&movie)) {
        running=0;
        movie_close(&movie);
    }
}

/* 109F5 start_book_credits: 109EF opens clip 14h and draws its first
   frame (1CA1B), then 1DA25 adds 10A16 with period 0. The 1C0F4 flush
   and the 109FB 1AD50 credits music are the window's (soundtrack). */
static int start_book_credits(void)
{
    clip=20;
    if (!movie_open_id(&movie,clip,palette)) return -1;  /* 109F5 109EF */
    running=1;
    credits_start=runtime.ticks;
    credits_remainder=0;
    credits_status=0;
    if (movie_next(&movie,page,palette)!=1) return -1;
    add_timed_callback(0,TIMED_CREDITS_MOVIE,credits_movie_tick); /* 10A0C; a full list drops it */
    return 1;                                            /* 10A14 */
}

/* The view the transition draws over the panel: 1AF43 the cover,
   1B039 draw_book_page or the credits. The callers draw their 11797
   pose (1AF55, 1B091, 1B01E). */
static int draw_book_view(int kind)
{
    clip=0;
    if (!book || !sprite_draw(book,book_size,0,page,palette,0,0)) return -1;
    if (kind==BOOK_COVER) {
        world.book_enabled|=2;                         /* 1AF43 */
    } else if (kind==BOOK_CREDITS) {
        /* 1B011, 1B016 109F5. The last page starts a timed movie inside
           the viewport. Page navigation and topics stay available. */
        world.book_enabled|=4;
        if (start_book_credits()!=1) return -1;
    } else {
        world.book_enabled&=~6;                        /* 1B039 */
        unsigned key=history_word(world.history_cursor); /* 1B046 */
        const uint8_t *p=phrase_entry(key);
        if (!p) return -1;
        clip=lookup(key);                              /* 1B04F */
        int bank=(int)dialogue_phrase_bank((unsigned)(p+2-script_data));
        unsigned phrase=((p[2]&3)<<8)|p[3];
        int number=(world.history_cursor-HISTORY_BASE)/2+1; /* 1B0E3 */
        if (!book_text(page,palette,book,book_size,key>>11,bank,phrase,
                       number,(p[2]&12)>>2)) return -1;
        if (clip)
            for (int y=5; y<=29; y+=12)
                if (!sprite_draw(book,book_size,clip-11,page,palette,6,y)) return -1;
    }
    ui.book_clip_item.flags=clip>=25 ? 128 : 0;
    ui.book_clip=clip>=25 ? (uint16_t)clip : 0;
    return 1;
}

static int draw_pose(void)
{
    return hud_panel_animation(page,world.panel_frame<=10 ? world.panel_frame : 0)
        ? 1 : -1;                                      /* 11797 */
}

/* 1C10F's BP for a turn (1AF43, 1B039 or 1797) draws over the back
   page; the panel below the view stays as it was, including 1B23F's
   after a film. 1B003 then redraws the rows of 2032. */
static int draw_turned_page(int kind)
{
    stop_credits_timer();   /* Port guard: the page and the film share MOVIE. */
    memset(page,0,152*320); /* 1AF48 clear_location_view; 1B039 covers it. */
    if (draw_book_view(kind)!=1 || draw_pose()!=1) return -1;
    refresh_command_menu();                            /* 1B003 */
    return 1;
}

/* 1AF26, 1AEDE's BP for 1C108: the Book panel over the room's HUD on
   the back page, then the 1AF43 cover (C6 bit 1, 1C432 clear of rows
   0..151, BOOK sprite 0, 1C30) and 11797's pose. */
static int draw_book_cover(void)
{
    if (!hud_book_controls(page,palette)) return -1;   /* 1AF26 1D7AD, 1AF29 1D72B */
    update_book_topics();                              /* 1AF2F */
    ui.book_page=0;                                    /* 1AF32 */
    set_command_menu(MENU_BOOK,NEAR_RETN,0);           /* 1AF40 1D33A */
    stop_credits_timer();   /* Port guard: the page and the film share MOVIE. */
    memset(page,0,152*320);                            /* 1AF48 1C432 */
    if (draw_book_view(BOOK_COVER)!=1) return -1;      /* 1AF43 */
    return draw_pose();                                /* 1AF55 */
}

void visions_close(void)
{
    if (book || world.book_enabled) {
        world.book_enabled=0;                          /* 1B193 */
        ui.book_clip_item.flags=0;               /* 1B198 */
        ui.book_clip=0;
    }
    stop_credits_timer();                              /* 1B19D, 1B1A0 */
    free(book);
    book=NULL;
    clip=0;
}

int visions_begin(void)
{
    if (book || running) visions_close();
    world.book_enabled=1; /* Port: also allow standalone page rendering. */
    book=archive_load("BOOK.HSQ",&book_size);
    /* 11BF keeps the page last shown. */
    return draw_book_cover();
}

int visions_clip(void)
{
    return clip;
}

/* 1B1EE play_book_clip's film, while its loop runs (the window's cue
   for the film's voice). The credits film (clip 20) is the timer's. */
int visions_film(void)
{
    return running && clip!=20;
}

/* 1B23F, after a film: 1C0AD clears the page and 1D1F2 draws the 12h
   panel items from 1AE6, the Book's direction panel at 1B8E without
   1D741's inset, then 1D397 and 1B24E draw_book_page. */
int visions_redraw(void)
{
    stop_credits_timer();   /* Port guard: the page and the film share MOVIE. */
    memset(page,0,sizeof page);                            /* 1B23F */
    if (!hud_draw_panel_items(page,palette,0x12)) return -1; /* 1B248 */
    refresh_command_menu();                                /* 1B24B */
    if (draw_book_view(BOOK_PAGE)!=1 || draw_pose()!=1) return -1; /* 1B24E */
    clear_previous_phrase();                               /* 1B251 */
    return 1;
}

/* The cinematics store 160 by 95 pixels with an 8-bit mono PCM
   stream. The SD chunks provide the clock, including fractional rates. */
static int next_frame(void)
{
    size_t pos=movie.offset;
    int result=movie_next(&movie,page,palette);
    if (result!=1) return result;
    if (movie.offset-pos>=6 && !memcmp(movie.data+pos+2,"sd",2)) {
        unsigned size=word(movie.data+pos+4);
        unsigned head=movie.shown==1 ? 36 : 4;
        if (size<head) return -1;
        next_sample+=size-head;
    } else {
        next_sample+=movie_ticks(clip)*11025u/200;
    }
    return 1;
}

/* 1B236, 1B1EE's first BP: 1C0AD clears the draw buffer and 1CA1B
   start_hnm opens clip 243E and draws its first frame. */
int visions_play(void)
{
    if (!ui.book_clip_item.flags || !clip || !book) return 0;
    memset(page,0,sizeof page);                            /* 1B236 */
    if (!movie_open_id(&movie,clip,palette)) return -1;    /* 1B239, 1CA1B */
    running=1;
    elapsed=next_sample=0;
    if (next_frame()==1) return 1;                         /* 1CA34 */
    visions_redraw();
    return -1;
}

int visions_tick(unsigned elapsed_ms)
{
    if (!running) return 0;
    if (clip==20) {
        /* Port host for the credits film: one 1D9D2 pass of the DC66
           list, which runs 10A16, per elapsed tick. */
        for (credits_remainder+=elapsed_ms; credits_remainder>=5 && running;
             credits_remainder-=5)
            time_callbacks_tick(1);
        return credits_status<0 ? -1 : running;
    }
    elapsed+=elapsed_ms;
    while (elapsed*11025>=next_sample*1000) {
        int status=next_frame();
        if (status!=1) return status;
    }
    return 1;
}

/* 1C108 draw_with_transition for the book: one step of the turn per
   tick until it is on the screen. */
void draw_book_transition(void)
{
    book_animate(0);
    while (book_frame(NULL)) {
        wait_irq();
        book_animate(5);
    }
}

/* 1C9E8. Poll even on the final frame. A press takes precedence
   over the HNM end flag and clears the pending key at 1C9F1. */
static int update_hnm_with_input(unsigned ms)
{
    int status=visions_tick(ms);                           /* 1C9E8 */
    if (!check_skip_input()) return status;                /* 1C9EB */
    clear_pending_key();                                   /* 1C9F1 */
    return 0;
}

/* 1B1EE play_book_clip, the clip item 1C28 (enabled by the page's
   film). 3959 and 1B1F2 stop_music_driver are the window's cue on the
   film. 1B1FF dissolves (34h) to the film's first frame (1B236
   clear_draw_buffer, start_hnm 243E); the film's sound runs meanwhile,
   so the first update catches up. 1B20A clear_pending_key, then
   1C9E8 update_hnm_with_input until a skip (1DD63, then 1DE4E) or
   1CC85 check_hnm_status ends the film. 1B217 close_hnm, 1B21E
   stop_digital_audio (the window's, with the film), then 1B22D
   dissolves to the page again (1B23F). */
int play_book_clip(void)
{
    if (!ui.book_clip_item.flags || !clip || !book) return 0;
    book_film_audio(BOOK_STOP_MUSIC);
    begin_film_voice();                                    /* 1B1F5 */
    book_capture(1,0);
    if (visions_play()!=1) {                                /* 1B236 */
        book_cancel();
        clear_voice_active();
        return -1;
    }
    book_film_audio(BOOK_START_SOUND);
    uint16_t origin=(uint16_t)runtime.ticks;
    draw_book_transition();                                 /* 1B1FF */
    unsigned late=5u*(uint16_t)((uint16_t)runtime.ticks-origin);
    clear_pending_key();                                    /* 1B20A */
    int status;
    for (;;) {
        status=update_hnm_with_input(late);                /* 1B20D */
        if (status<=0) break;                               /* 1CC85 */
        wait_irq();
        late=5;
    }
    movie_close(&movie);                                    /* 1B217 */
    running=0;
    book_film_audio(BOOK_STOP_SOUND);                       /* 1B21E */
    book_capture(1,0);
    if (visions_redraw()!=1) { clear_voice_active(); return -1; } /* 1B23F */
    draw_book_transition();                                 /* 1B22D */
    hud_save_panel_background(page);                       /* 1B230 */
    clear_voice_active();                                  /* 1B233 */
    return status<0 ? -1 : 1;
}


/* 1AEDE, 1B1AF and 1B02C. Preserve the screen while the next page
   is typeset; the window shows turn.screen while turn.active holds. */
static struct {
    uint8_t source[64000], screen[64000];
    unsigned source_colors[256], colors[256], elapsed, depth;
    PanelBackdrop backdrop;
    int opening, reverse, active;
} turn;

/* The opening dissolves (1AEFA, 1B1FF, 1B22D) from the page as it is. */
void book_capture(int opening,int reverse)
{
    turn.active=1;
    turn.opening=opening;
    turn.reverse=reverse;
    turn.elapsed=0;
    turn.depth=opening && world.panel_frame<=10 ? world.panel_frame : 0;
    turn.backdrop=hud_panel_background();
    memcpy(turn.source,page,sizeof turn.source);
    memcpy(turn.source_colors,palette,sizeof turn.source_colors);
    if (opening) world.panel_frame=0;
}

void book_cancel(void)
{
    turn.active=0;
}

const uint8_t *book_frame(const unsigned **colors)
{
    if (!turn.active) return NULL;
    if (colors) *colors=turn.colors;
    return turn.screen;
}

/* 1AEFA and 1B1FF: the opening's 34h dissolve, after the panel
   animation folds away (40 ms a frame). Port: the window or
   draw_book_transition supplies the elapsed time. */
void book_animate(unsigned elapsed_ms)
{
    if (!turn.active) return;
    unsigned lead=turn.depth*40;
    if (elapsed_ms>=lead+DISSOLVE_MS-turn.elapsed) {
        book_cancel();
        return;
    }
    turn.elapsed+=elapsed_ms;
    memcpy(turn.screen,turn.elapsed<lead ? turn.source : page,sizeof turn.screen);
    memcpy(turn.colors,turn.elapsed<lead ? turn.source_colors : palette,sizeof turn.colors);
    if (turn.elapsed<lead) {
        unsigned frame=turn.depth-1-turn.elapsed/40;
        hud_panel_refresh(turn.screen,&turn.backdrop,frame,0);
        return;
    }
    if (turn.depth) {
        hud_panel_refresh(turn.source,&turn.backdrop,0,0);
        turn.depth=0;
        turn.elapsed-=lead;
        lead=0;
    }
    transition_draw(0x34,turn.elapsed-lead,0,turn.source,turn.source_colors,
                    turn.screen,turn.colors);
}

/* 1B1AF animate_book_arrow on the screen (1C08E): DX's sign picks
   ICONES 10 forwards or 11 backwards at 27,158 (1B1C5), ten ticks
   (1E387), the other arrow (1B1D8), ten ticks, then 1B1E7 redraws panel
   item 1AF4 and 1B1EB 1C07C. Port: the screen is the turn's, which the
   window shows while turn.active holds. */
enum { ARROW_TICKS=10 };
static void animate_book_arrow(int dx)
{
    turn.active=1;
    turn.opening=0;
    turn.reverse=dx<0;
    memcpy(turn.screen,page,sizeof turn.screen);
    memcpy(turn.colors,palette,sizeof turn.colors);
    size_t size;
    uint8_t *tiles=archive_load("ICONES.HSQ",&size);
    unsigned arrow=dx<0 ? 11 : 10;                        /* 1B1B6 */
    if (tiles) sprite_draw(tiles,size,arrow,turn.screen,turn.colors,27,158); /* 1B1C5 */
    wait_ticks(ARROW_TICKS);                              /* 1B1CB */
    if (tiles) sprite_draw(tiles,size,21-arrow,turn.screen,turn.colors,27,158); /* 1B1D8 */
    free(tiles);
    wait_ticks(ARROW_TICKS);                              /* 1B1DE */
    hud_restore_book_arrow(turn.screen,turn.colors);      /* 1B1E7 */
}

/* 1B02C animate_book_turn: 1AC14 stop_digital_audio, effect 2
   (1AB15), then 1C108 with transition 0Eh, DNVGA 2AD1's fold from the
   screen to the page BP draws, one step a tick. */
static int animate_book_turn(int kind)
{
    stop_digital_audio();                                 /* 1B02C */
    play_effect(EFFECT_BOOK);                             /* 1B031 */
    memcpy(turn.source,turn.screen,sizeof turn.source);   /* 1B036, 1C108 */
    memcpy(turn.source_colors,turn.colors,sizeof turn.source_colors);
    int result=draw_turned_page(kind);                    /* 1C10F */
    for (unsigned ms=0;result>=0;ms+=5) {
        memcpy(turn.screen,page,sizeof turn.screen);
        memcpy(turn.colors,palette,sizeof turn.colors);
        if (ms>=BOOK_FOLD_MS) break;                      /* 1C12A */
        book_fold(ms,turn.reverse,turn.source,turn.screen);
        wait_irq();
    }
    book_cancel();
    return result;
}

/* 1B024 turn_to_book_cover: 1B026 animate_book_arrow backwards (DH
   FFh) and 1B029 animate_book_turn into 1AF43, the cover. */
static int turn_to_book_cover(void)
{
    animate_book_arrow(-1);                               /* 1B026 */
    return animate_book_turn(BOOK_COVER);                 /* 1B029 */
}

/* 1AFE6: the CX-th page of 2406's topic from 11BF in steps of DX. A
   page is turned to (1AFF3 11BF, 1AFF7 animate_book_arrow, 1AFFD
   animate_book_turn into 1B039, 1B000 19901; draw_page redraws the
   rows of 1B003 itself); none backwards turns to the cover (1B008);
   none forwards starts the credits once (1B00A..1B021). */
static int turn_book_page(int cx,int dx)
{
    unsigned di=seek_book_page(ui.book_page,world.history_cursor,cx,dx); /* 1AFEE */
    if (di) {
        world.history_cursor=(uint16_t)di;             /* 1AFF3 */
        animate_book_arrow(dx);                        /* 1AFF7 */
        int result=animate_book_turn(BOOK_PAGE);       /* 1AFFA, 1AFFD */
        if (result>=0) clear_previous_phrase();        /* 1B000 */
        return result;
    }
    if (dx<0) return turn_to_book_cover();             /* 1B008 */
    if (world.book_enabled&4) return 0;                /* 1B00A */
    animate_book_arrow(0);                             /* 1B019, 1B01B */
    return animate_book_turn(BOOK_CREDITS);            /* 1B011, 1B016, 1B01E */
}

/* 1AF58, 1AF60, 1AF68 and 1AF70 load the topic (BX the mask, BP the
   row of 2034) for 1AF76 select_book_topic. Off the cover, 1AF7F
   stops the credits and 1AF82 turns to the cover first. A topic
   without a page stops there (1AF8A); otherwise 2406 takes BX, 11BF the
   word before the first page (1AF90), 1AFA0 moves the selection and
   1AFB5 turns to the topic's first page. */
int select_book_topic(int topic)
{
    unsigned bx=topic ? (unsigned)(topic*4)<<8|0x1c : 0;
    int result=0;
    if (!book) return 0;                               /* Port guard. */
    if (!(world.book_enabled&2)) {                     /* 1AF77 */
        stop_credits_timer();                          /* 1AF7F */
        result=turn_to_book_cover();                   /* 1AF82 */
        if (result<0) return result;
    }
    if (!find_book_entry(bx)) return result;           /* 1AF86 */
    ui.book_page=(uint16_t)bx;                   /* 1AF8C */
    world.history_cursor=world.book_enabled&2 ? 0xaa : 0xa8; /* 1AF90 */
    for (int row=0;row<4;++row) ui.book_menu[row].text&=~MENU_HIGHLIGHT; /* 1AFA0 */
    ui.book_menu[topic].text|=MENU_HIGHLIGHT;    /* 1AFB1 */
    return next_book_page();                           /* 1AFB5 */
}

/* 1AFB5 next_book_page, the handler of 1E1A's right arrow: CX 1, DX 2,
   or 0 on the cover (the page at 11BF itself), into 1AFE6. */
int next_book_page(void)
{
    if (!book) return 0;                               /* Port guard. */
    return turn_book_page(1,world.book_enabled&2 ? 0 : 2);
}

/* 1AFC7 previous_book_page, the left arrow: nothing on the cover (C6
   bit 1); from the credits (bit 2) 1AFD5 moves 11BF past the last page
   so that 1AFE6 finds it again, and stops the credits. */
int previous_book_page(void)
{
    if (!book || (world.book_enabled&2)) return 0;     /* 1AFCC */
    if (world.book_enabled&4) {                        /* 1AFCE */
        world.history_cursor+=2;                       /* 1AFD5 */
        stop_credits_timer();                          /* 1AFDA */
    }
    return turn_book_page(1,-2);                       /* 1AFE0 */
}

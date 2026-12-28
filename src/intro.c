#include "intro.h"
#include "effects.h"
#include "flight.h"
#include "music.h"
#include "transition.h"
#include "archive.h"
#include "battle.h"
#include "game.h"
#include "globe.h"
#include "location.h"
#include "play.h"
#include "phrase.h"
#include "portrait.h"
#include "room.h"
#include "speech.h"
#include "ripple.h"
#include "sprite.h"
#include "stars.h"
#include "state.h"
#include "text.h"
#include "timegame.h"
#include "zoom.h"

#include <stdlib.h>
#include <string.h>

enum { INACTIVE, MONTAGE, PROLOGUE, SHOTS = MONTAGE_SHOTS };
static uint8_t frame[64000];
static const uint8_t *sheet;
static int intro_sheet_slot=-1;
static uint8_t *front_page=page;
static uint8_t previous[64000];
static unsigned previous_colors[256];
static unsigned colors[256];
static size_t size;
static int mode, cutscene_actor;
static unsigned sky_timer_age;
static int sky_second;
static uint8_t saved_sky, saved_animate_sky;
static World borrowed;
/* CS:4854h, the next word of the CS:0337 rows (1093F). */
static const uint16_t *montage_word;
/* DNVGA CS:1A3h, the destination row 3939h sets for 3921h: 24 for the
   montage's 152-row view (10592), 0 for the prologue and the title
   film (10579). */
static unsigned view_row;

/* 10579: 3939h with row 0. */
static void reset_view_origin(void)
{
    view_row=0;
}
/* Port: the row's drawing routine, the montage view on the page each
   tick once a row is presented, the zoom strip, and a failed timer. */
static unsigned row_draw;
static int showing, zooming, row_failed;
/* Port: the row draws a full page film (1CD59 unpacks it into DBDAh
   whole), and DBDAh is the front page (1C08E) rather than the back
   (1C07C). */
static int full_page, drawing_front;
/* CS:3622h, the next word of the caption frames at DS:35A8h (1CF1B),
   as an index. */
static unsigned caption_cue;
/* DC22h and DBFFh: the CE7Ah of the last HNM frame and the ticks per
   frame of 1CA59. */
static uint16_t movie_clock, movie_period;

/* 3959h, from 105AB and 1C102: the outgoing page and DAC for the
   next transition. */
static void intro_capture(void)
{
    copy_full_page_to_back(previous);
    memcpy(previous_colors,palette,sizeof previous_colors);
}

/* CS:0337 is a list of six words per shot. */
static unsigned word(const uint8_t *p)
{
    return p[0]+256u*p[1];
}

/* DNVGA 2607 dispatches on AL, even and modulo 3Eh. 2757 (30h)
   presents at once; the others spin on CE7Ah for their passes. */
static unsigned transition_ms(unsigned type)
{
    switch ((type&0xfe)%0x3e) {
    case 0x10: return DISSOLVE_MS;
    case 0x36: return TITLE_FADE_MS;
    case 0x38: return BLACKOUT_MS;
    case 0x3a: return SCENE_FADE_MS;
    default: return 0;
    }
}


/* 1C13E. The montage borrows a resident sheet. A repeated resource
   selection keeps the sheet and its current animation palette. */
static int select_sprite_sheet(unsigned id)
{
    const uint8_t *next=sprite_select_sheet((int)id,&size,colors);
    if (!next) return 0;
    if (intro_sheet_slot!=(int)id) sprite_release_sheet(intro_sheet_slot);
    intro_sheet_slot=(int)id;
    sheet=next;
    return 1;
}

/* 1C22F draws into the back buffer DBDAh, here the scene frame. */
static int sprite(int id,int x,int y)
{
    return sprite_draw_ex(sheet,size,id,frame,colors,x,y,0,0);
}

static const uint8_t *descriptor(unsigned id)
{
    if (size<2) return NULL;
    size_t table=word(sheet);
    if (table+id*2+2>size) return NULL;
    size_t at=table+word(sheet+table+2*id);
    return at+6<=size ? sheet+at : NULL;
}

/* 1C0AD */
static int clear_draw_buffer(void)
{
    memset(frame,0,sizeof frame);
    return 1;
}

/* 1C21B walks sprite, x, y words through FFFFh. The typed DS
   tables carry their counts instead of the terminator. */
static int draw_sprite_list(const SpritePlacement *p,size_t count)
{
    for (size_t i=0;i<count;++i)
        if (!sprite(p[i].sprite,(int16_t)p[i].x,(int16_t)p[i].y)) return 0;
    return 1;
}

/* 1C32F draws each triple through 1C30D, clipped to D834h. 15BA8
   has just restored that rectangle to the 320x152 view. */
static int draw_clipped_sprite_list(const SpritePlacement *p,size_t count)
{
    for (size_t i=0;i<count;++i)
        if (!sprite_draw_clipped(sheet,size,p[i].sprite,frame,colors,
                                 (int16_t)p[i].x,(int16_t)p[i].y,0,0,320,152))
            return 0;
    return 1;
}

#define SPRITE_LIST(f,a) f(a,sizeof(a)/sizeof((a)[0]))

/* 1C2F2 */
static int draw_sheet_origin(unsigned id)
{
    return select_sprite_sheet(id) && sprite(0,0,0);
}

/* 10826 blends two successive ranges of 80 VGA registers. */
static int sunrise(int second,unsigned age)
{
    unsigned tick=age/(second ? 80 : 45);
    unsigned id=(second ? 11 : 8)+(tick>=30);
    unsigned duration=id==12 ? 10 : 30;
    if (tick>=30) tick-=30;
    if (tick>duration) tick=duration;
    const uint8_t *a=descriptor(id), *b=descriptor(id+1);
    if (!a || !b || sheet+size-a<246 || sheet+size-b<246) return 0;
    for (int i=0;i<80;++i) {
        unsigned rgb=0;
        for (int c=0;c<3;++c) {
            int n=6+3*i+c;
            /* DNVGA 0AD7 divides the remaining signed delta each tick. */
            int v=a[n];
            for (unsigned t=0;t<tick;++t)
                v+=(b[n]-v)/(int)(duration-t);
            rgb=rgb*256+(v<<2)+(v>>4);
        }
        colors[128+i]=rgb;
    }
    return 1;
}

/* 106F3 moves the draw buffer down 24 rows (1E0h paragraphs)
   before 1CA1B. The montage view is presented at row 24. */
static int start_letterboxed_movie(unsigned id)
{
    movie_period=(uint16_t)movie_ticks(id);             /* 1CA1B */
    if (!movie_period || !movie_open_id(&movie,id,colors) ||
        movie_next(&movie,frame,colors)!=1) return 0;
    movie_clock=(uint16_t)runtime.ticks;                /* 1CA59 */
    return 1;
}

/* 1CA60 through 1C9F4: a frame once DBFFh ticks of CE7Ah have passed
   since the last. Nonzero when the frame changed. */
static int poll_intro_movie(void)
{
    if (!movie.data || movie_finished(&movie)) return 0;
    if (!flight_clock_due((uint16_t)runtime.ticks,&movie_clock,movie_period)) return 0;
    int next=movie_next(&movie,frame,colors);
    if (next<0) row_failed=1;
    return next==1;
}

/* 106CE */
static int intro_mtg1(void)
{
    return start_letterboxed_movie(0x10);
}

/* 106D3 */
static int intro_mtg2(void)
{
    return start_letterboxed_movie(0x11);
}

/* 106D8 stops the digital channel and lets 138A2 relight bank 12h
   with DS 46DFh set. MTG3 replaces the whole palette. */
static int intro_mtg3(void)
{
    stop_digital_audio();                               /* 106D8, 1AC14 */
    session.animate_sky=1;
    session.sky=0x12;
    return start_letterboxed_movie(0x12);
}

/* 106EA */
static int intro_plant(void)
{
    world.room=2;
    world.type=0;
    return start_letterboxed_movie(0x13);
}

/* 10711 */
static int intro_worm_movie(void)
{
    return start_letterboxed_movie(0x0e);
}

/* 10737 through 1076F. Three of the stills clear the buffer first. */
static int intro_int02(void) { return draw_sheet_origin(0x56); }
static int intro_int04(void) { return draw_sheet_origin(0x57); }
static int intro_int05(void) { return clear_draw_buffer() && draw_sheet_origin(0x58); }
static int intro_int06(void) { return draw_sheet_origin(0x59); }
static int intro_int07(void) { return clear_draw_buffer() && draw_sheet_origin(0x5a); }
static int intro_int08(void) { return draw_sheet_origin(0x5b); }
static int intro_int09(void) { return draw_sheet_origin(0x5c); }
static int intro_int10(void) { return draw_sheet_origin(0x5d); }
static int intro_int11(void) { return draw_sheet_origin(0x5e); }
static int intro_int13(void) { return draw_sheet_origin(0x5f); }
static int intro_int14(void) { return draw_sheet_origin(0x60); }
static int intro_int15(void) { return clear_draw_buffer() && draw_sheet_origin(0x61); }

/* 108F0. DX holds room and type, BX holds mode and site. 12D74
   caches the SAL layout, which room_draw_sal loads on each redraw. */
void set_start_location(unsigned dx,unsigned bx)
{
    session.room_flags=0;                             /* 47A4 */
    session.animate_sky=0;                            /* 46DF */
    world.room=(uint8_t)dx;
    world.type=(uint8_t)(dx>>8);
    world.mode=(uint8_t)bx;
    world.site=(uint8_t)(bx>>8);
    world.current_type=(uint8_t)(dx>>8);
    world.location=(uint16_t)(0x1c*world.site+0xe4);
}

/* 10981. 137B2 redraws the current room with the actors present;
   its 13A7C tail restarts the pool ripple in a fourth sietch room.
   1C412 saves the backdrop, kept here by portrait_open. */
int draw_start_location(unsigned dx,unsigned bx,uint8_t *screen,unsigned *pal)
{
    set_start_location(dx,bx);
    portrait_close();                                 /* 137B2 */
    if (!location_draw(screen,pal,world.site,world.room,-2)) return 0;
    if (world.room==4 && world.type<32) {             /* 13A7C */
        if (!ripple_start(screen)) return 0;
    } else ripple_stop();
    portrait_save_backdrop(screen);                   /* 10981, 1C412 */
    return 1;
}

/* 1097E. Arrakeen palace, site 1. */
int draw_palace_location(unsigned dx,uint8_t *screen,unsigned *pal)
{
    return draw_start_location(dx,0x180,screen,pal);
}

/* 10978 */
static int draw_intro_palace_room(unsigned dx)
{
    world.present=0;
    return draw_palace_location(dx,frame,colors);
}

/* 109C7. 191A0 loads the face and 1978E presents it, both in
   portrait_open. 109D9 shifts the rectangle only when it starts
   left of DX, which the native portrait_position does not test. */
int position_cutscene_portrait(int actor,int dx,uint8_t *screen,unsigned *pal)
{
    cutscene_actor=actor;
    if (!portrait_open(actor,-1,0,0,screen,pal)) return 0;
    portrait_duration(30);
    return !dx || portrait_position(dx,0,screen,pal);
}

/* 1099D */
int present_cutscene_portrait(int actor,uint8_t *screen,unsigned *pal)
{
    return position_cutscene_portrait(actor,0,screen,pal);
}

/* 10960 saves the backdrop and opens actor 2Dh, Paul. 1096A
   replaces the word count with one. */
static int present_paul(uint8_t *screen,unsigned *pal)
{
    portrait_save_backdrop(screen);                   /* 1C412 */
    if (!position_cutscene_portrait(0x2d,0,screen,pal)) return 0;
    portrait_duration(1);
    return 1;
}

/* 1095D, after 1094A draws the desert. */
int present_desert_paul(uint8_t *screen,unsigned *pal)
{
    return location_desert(screen,pal) && present_paul(screen,pal);
}

/* 10771 */
static int intro_jessica(void)
{
    return draw_intro_palace_room(0x2004) && present_cutscene_portrait(1,front_page,colors);
}

/* 1077C */
static int intro_sietch(void)
{
    return clear_draw_buffer() && draw_start_location(0x803,0x1080,frame,colors);
}

/* 10788 */
static int intro_chani(void)
{
    return present_cutscene_portrait(7,front_page,colors);
}

/* 107A3. 1C412 has saved the backdrop before the face opens. */
static int intro_kynes(void)
{
    return select_sprite_sheet(0x2e) && SPRITE_LIST(draw_sprite_list,sunrise_sprites) &&
           sprite(1,0x54,0x0b) && present_cutscene_portrait(6,front_page,colors);
}

/* 107C6. Harah, actor 8, stands in the room while it is drawn. */
static int intro_stilgar(void)
{
    world.present=0x100;
    int ok=draw_start_location(0x802,0x1080,frame,colors);
    world.present=0;
    return ok && present_cutscene_portrait(5,front_page,colors);
}

/* 107E0. The room still draws if 1ABDB returns carry. */
static int intro_sietch_room4(void)
{
    preload_sound_effect(EFFECT_PANEL);
    return draw_start_location(0x804,0x1080,frame,colors);
}

/* 107EE */
static int intro_paul(void)
{
    return select_sprite_sheet(0x30) && SPRITE_LIST(draw_sprite_list,paul_backdrop) &&
           present_paul(front_page,colors);
}

/* 10802. 10820 selects colour bank BL of SUNRS. DNVGA 38BDh sets
   the 80 registers from 180h before the sheet is drawn. Port: the
   sprites carry the sheet's DAC, so the callers set the bank after
   their last sprite. */
static int draw_sunrise_skyline(void)
{
    return select_sprite_sheet(0x2e) &&
           SPRITE_LIST(draw_sprite_list,sunrise_sprites);
}

/* 107FD */
static int intro_sunrise(void)
{
    return clear_draw_buffer() && draw_sunrise_skyline() && sunrise(0,0);
}

/* 10868 */
static int intro_sunset(void)
{
    return draw_sunrise_skyline() && sprite(7,0x13,0x4a) && sunrise(1,0);
}

/* 10886. DNVGA 38DDh fills the view with colour DEh. */
static int intro_feyd(void)
{
    if (!select_sprite_sheet(0x30)) return 0;
    memset(frame,0xde,320*152);
    return SPRITE_LIST(draw_sprite_list,feyd_backdrop) &&
           SPRITE_LIST(draw_clipped_sprite_list,feyd_foreground) &&
           portrait_save_backdrop(frame) &&                       /* 108A8 */
           position_cutscene_portrait(10,0x3a,frame,colors);
}

/* 10972 */
static int intro_palace_corridor(void)
{
    return clear_draw_buffer() && draw_intro_palace_room(0x2002);
}

/* 1098A. Jessica, actor 1, stands in the room. */
static int intro_palace_jessica(void)
{
    world.present=2;
    return draw_palace_location(0x2004,frame,colors);
}

/* 10995 */
static int intro_duke(void)
{
    return draw_intro_palace_room(0x200a) && present_cutscene_portrait(0,frame,colors);
}

/* 109A5 */
static int intro_palace_exterior(void)
{
    return clear_draw_buffer() && draw_sheet_origin(0x62);
}

/* 109AD */
static int intro_baron(void)
{
    return select_sprite_sheet(0x30) && SPRITE_LIST(draw_sprite_list,baron_backdrop) &&
           portrait_save_backdrop(frame) &&                       /* 109B9 */
           position_cutscene_portrait(9,0x52,frame,colors);
}

/* 10B45 every three ticks: one 15 ms step of the attack. */
static void step_intro_attack(void)
{
    if (battle_tick(15,frame,colors)<0) row_failed=1;
}

/* 10ACD */
static int intro_attack(void)
{
    if (!battle_intro(frame,colors)) return 0;
    if (!add_timed_callback(3,TIMED_ATTACK,step_intro_attack)) return 0; /* 10B10 */
    play_effect(3);                                     /* 10B1C */
    return 1;
}

/* 10F66 */
static int no_operation(void)
{
    return 1;
}

/* 1CE3B. A palette chunk goes to the DAC (3935h) as its frame shows,
   whichever page DBDAh is. */
static int publish_film_palette(int result,const unsigned *before)
{
    if (result>0 && memcmp(before,colors,sizeof colors)) memcpy(palette,colors,sizeof colors);
    return result;
}

/* 1CA1B start_hnm into DBDAh. */
static int start_film(unsigned id)
{
    unsigned before[256];
    memcpy(before,colors,sizeof before);
    return publish_film_palette(movie_start(&movie,id,frame,colors),before);
}

/* 1CA60 update_hnm. */
static void present_view(void);

static int update_film(void)
{
    unsigned before[256];
    memcpy(before,colors,sizeof before);
    int shown_frame=movie.frame;
    int result=publish_film_palette(movie_update(&movie,frame,colors),before);
    /* 1CC96 blits a frame drawn after 1C08E straight to the front page;
       the last one of a film is not left for the next tick. */
    if (result>=0 && drawing_front && showing && movie.frame!=shown_frame)
        present_view();
    return result;
}

/* 1C9F4 poll_hnm_frame_change: 1CA60, then whether DBE8h moved. */
static int film_frame_changed(void)
{
    int before=movie.frame;
    if (update_film()<0) return -1;
    return movie.frame!=before;
}

/* 1C9E8: 1CA60, then 1DD63; a key leaves with carry through 1DE4E. */
static int update_film_or_input(void)
{
    if (update_film()<0) return -1;
    if (!check_skip_input()) return 0;
    clear_pending_key();
    return 1;
}

/* 1061C */
static int intro_virgin(void)
{
    play_logo_music();                                  /* 1AD57 */
    return start_film(0x15);                            /* 10622 1CA1B */
}

/* 1064D */
static int intro_cryo(void)
{
    play_music(0x0a);                                   /* 1AD95 */
    return start_film(0x16);                            /* 10655 1CA1B */
}

/* 10658 */
static int intro_cryo_second(void)
{
    clear_draw_buffer();                                /* 1C0AD */
    return start_film(0x17);                            /* 1065E 1CA1B */
}

/* 10678 */
static int intro_present(void)
{
    reset_view_origin();                                /* 10579 */
    clear_draw_buffer();                                /* 1067B 1C0AD */
    return start_film(0x18);                            /* 10681 1CA1B */
}

/* 1CEFC. The caption sheet of the language (CEEBh), the first caption
   frame (3622h = 35A8h), the top row and a clear page for IRULAN.HNM.
   Port: the window plays the film's voice whole, as in the Book. */
static int intro_irulan(void)
{
    if (!select_sprite_sheet(0x69+runtime.language)) return 0; /* 1C13E */
    caption_cue=0;                                      /* 1CF05 */
    view_row=0;                                         /* 1CF0B 3939h */
    clear_draw_buffer();                                /* 1CF10 1C0AD */
    if (!start_film(0x19)) return 0;                    /* 1CF16 1CA1B */
    book_film_audio(BOOK_START_SOUND);
    return 1;
}

/* 1069E */
static int intro_title(void)
{
    drawing_front=0;                                    /* 1C07C */
    reset_view_origin();                                /* 106A1 10579 */
    return start_film(0x0f);                            /* 106A7 1CA1B */
}

/* 10625 and 10661: the film on the back page, each changed frame
   presented (1C4CD), to its end or a key. 10625 also stops the logo
   music (1AEB7) from bar 8 (DBCEh) while a song is playing (DBCBh). */
static int play_back_movie(int logo)
{
    drawing_front=0;                                    /* 1C07C */
    for (;;) {
        wait_irq();                                     /* Port: IRQ 0 of the busy loop */
        if (check_skip_input()) return 1;               /* 10628 1DD63 */
        int changed=film_frame_changed();               /* 1062D 1C9F4 */
        if (changed<0) return -1;
        if (!changed) continue;
        present_view();                                 /* 10632 1C4CD */
        if (logo && music_state.bar>=8 && music_state.playing) music_stop(); /* 10635..10643 */
        if (movie_finished(&movie)) return 0;           /* 10646 1CC85 */
    }
}

/* 106AA holds TITLE.HNM on the front page until frame 86 (56h). */
static int hold_title(void)
{
    reset_view_origin();                                /* 10579 */
    drawing_front=1;                                    /* 106AD 1C08E */
    for (;;) {
        wait_irq();                                     /* Port: IRQ 0 of the busy loop */
        int key=update_film_or_input();                 /* 106B0 1C9E8 */
        if (key) return key;
        if (movie.frame==0x56) return 0;                /* 106B5 */
    }
}

/* 106BD: the film on the front page from the top row, to its end or
   a key (10684 jumps here for PRESENT.HNM). */
static int play_front_movie(void)
{
    reset_view_origin();                                /* 10579 */
    drawing_front=1;                                    /* 106C0 1C08E */
    for (;;) {
        wait_irq();                                     /* Port: IRQ 0 of the busy loop */
        int key=update_film_or_input();                 /* 106C3 1C9E8 */
        if (key) return key;
        if (movie_finished(&movie)) return 0;           /* 106C8 1CC85 */
    }
}

/* 1CF4B. 3622h moves past the frame; its index is odd on a caption
   (1C22F at 0,190) and even after one, when 0B40h words from ED80h
   are cleared, the offset wrapping to the top of the page. Port: the
   600h bytes past the page in its segment are not modelled. */
static int show_caption(void)
{
    ++caption_cue;                                      /* 1CF4B */
    if (caption_cue&1) return sprite((int)(caption_cue>>1),0,190); /* 1CF57 */
    memset(frame+0xed80,0,sizeof frame-0xed80);         /* 1CF61 */
    memset(frame,0,0xb40*2-(0x10000-0xed80));
    return 1;
}

/* 1CF1B: IRULAN.HNM on the front page with its captions, to its end
   or a key, then the close (1CA01), the voice stop (1AC14) and the logo
   music (1AD57). */
/* 1CF22..1CF2D: the next cue of 3622h against DBE8. */
static int check_caption(int number)
{
    if (narration_cues[caption_cue]>(unsigned)number) return 1; /* 1CF2B */
    return show_caption();                              /* 1CF2D */
}

static int play_irulan(void)
{
    drawing_front=1;                                    /* 1CF1F 1C08E */
    int result;
    for (;;) {
        wait_irq();                                     /* Port: IRQ 0 of the busy loop */
        if (!check_caption(movie.frame)) {              /* 1CF22 */
            result=-1;
            break;
        }
        if ((result=update_film_or_input())) break;     /* 1CF30 1C9E8 */
        if (movie_finished(&movie)) break;              /* 1CF35 1CC85 */
    }
    movie_close(&movie);                                /* 1CF3C 1CA01 */
    stop_digital_audio();                               /* 1CF3F 1AC14 */
    movie_sound_stop();
    play_logo_music();                                  /* 1CF42 1AD57 */
    drawing_front=0;                                    /* 1CF46 pop DBDAh */
    return result;
}

/* 105B4 calls BP through draw_to_back_buffer. */
/* 1C097. A drawing routine may itself call a presenter. Save the
   current destination so nested draws restore the enclosing page. */
static int draw_to_back_buffer(int (*routine)(void))
{
    uint8_t *saved=front_page;
    drawing_front=0;                                    /* 1C07C */
    front_page=frame;
    int ok=routine();
    front_page=saved;
    return ok;
}

/* 105B4. Port: the opening's films are full pages (1 in the table);
   0 is a montage view, -1 leaves the row before's as it was. */
static int draw(unsigned fn)
{
    static const struct { uint16_t offset; int (*draw)(void); int full; } openings[]={
        {0x61c,intro_virgin,1}, {0x64d,intro_cryo,1}, {0x658,intro_cryo_second,1},
        {0x678,intro_present,1}, {0xcefc,intro_irulan,1}, {0x69e,intro_title,1},
        {0xf66,no_operation,-1}, {0xc0ad,clear_draw_buffer,-1}
    };
    for (size_t i=0;i<sizeof openings/sizeof *openings;++i)
        if (openings[i].offset==fn) {
            if (openings[i].full>=0) full_page=openings[i].full;
            return draw_to_back_buffer(openings[i].draw);
        }
    full_page=0;
    static const struct { uint16_t offset; int (*draw)(void); } routines[]={
        {0x6ce,intro_mtg1}, {0x6d3,intro_mtg2}, {0x6d8,intro_mtg3},
        {0x6ea,intro_plant}, {0x711,intro_worm_movie},
        {0x737,intro_int02}, {0x73c,intro_int04}, {0x740,intro_int05},
        {0x747,intro_int06}, {0x74b,intro_int07}, {0x752,intro_int08},
        {0x756,intro_int09}, {0x75a,intro_int10}, {0x75e,intro_int11},
        {0x762,intro_int13}, {0x766,intro_int14}, {0x76a,intro_int15},
        {0x771,intro_jessica}, {0x77c,intro_sietch}, {0x788,intro_chani},
        {0x7a3,intro_kynes}, {0x7c6,intro_stilgar}, {0x7e0,intro_sietch_room4},
        {0x7ee,intro_paul}, {0x7fd,intro_sunrise}, {0x868,intro_sunset},
        {0x886,intro_feyd}, {0x972,intro_palace_corridor},
        {0x98a,intro_palace_jessica}, {0x995,intro_duke},
        {0x9a5,intro_palace_exterior}, {0x9ad,intro_baron},
        {0xacd,intro_attack}
    };
    for (size_t i=0;i<sizeof routines/sizeof *routines;++i)
        if (routines[i].offset==fn) return draw_to_back_buffer(routines[i].draw);
    return 0;
}

/* 1C4CD and 1C0F4: the back page and its DAC on the screen. Port: the
   window shows PAGE with PALETTE, so with the montage origin the view
   goes to row 24 between black bands. The room and portrait palettes
   need not have black at index 0. A full page film is copied whole,
   as 1C4CD does. */
static void present_view(void)
{
    memcpy(palette,colors,sizeof colors);
    if (!view_row || full_page) {
        copy_full_page_to_front(frame);
        return;
    }
    int black=0;
    for (int i=1;i<255 && palette[black];++i)
        if (!palette[i]) black=i;
    if (palette[black]) {
        uint8_t used[256]={0};
        for (int i=0;i<320*152;++i) used[frame[i]]=1;
        for (int i=0;i<255;++i) if (!used[i]) {
            palette[black=i]=0;
            break;
        }
    }
    memset(page,black,sizeof page);
    const uint8_t *zoom=zooming ? portrait_zoom_view() : NULL;
    memcpy(page+view_row*320,zoom ? zoom : frame,152*320);
    if (row_draw==0xc0ad) memset(palette,0,sizeof palette);
}

/* 10798 sets DS 4780h to voice 190h for 19EFD. Port: the window
   plays the prepared line (portrait_voice) as the films do. */
static int speak_intro_line(void)
{
    if (portrait_start_voice((unsigned)cutscene_actor,0x190,0,0))
        book_film_audio(BOOK_START_SOUND);
    return 0;                                           /* 107A1 */
}

/* 1078D: the face's DAC, then 1C868 zooms into it (DBE6h, its step
   delay, is 6 there; the port's strip keeps its own timing) before the
   line. The view is on the page from here on. */
static int show_chani_and_speak(void)
{
    memcpy(palette,colors,sizeof colors);               /* 1C0F4 */
    zooming=1;
    if (play_portrait_zoom(0))                          /* 1C868 */
        while (portrait_zoom_step(0,frame) && portrait_zoom_view()) {
            present_view();                             /* 1C8C1 */
            wait_irq();
        }
    zooming=0;
    present_view();                                     /* 1C4DD */
    showing=1;
    return speak_intro_line();
}

/* 108B6 selects BACK and saves the room left by the previous row
   before sliding the guards in from x = -96, each step presented. */
static int slide_in_guard(void)
{
    if (!select_sprite_sheet(0x30)) return -1;
    const uint8_t *background=portrait_save_backdrop(frame); /* 1C412 */
    for (int x=-96;x<=0;x+=32) {
        memcpy(frame,background,sizeof frame);          /* 1C43E */
        if (!sprite(5,x,13) || !sprite(6,x,13)) return -1;
        present_view();                                 /* 1C4DD */
    }
    showing=1;
    return 0;                                           /* 108E3 */
}


/* 1071D plays effect 8, then 10724 presents each VER frame and 14937
   releases the effect at frame 11. */
static int play_worm_movie(void)
{
    play_effect(EFFECT_WORM);                           /* 1071F */
    for (;;) {
        if (poll_intro_movie()) {                       /* 1072C, 1C9F4 */
            present_view();                             /* 10724, 14B16 */
            if (movie.shown==WORM_RELEASE_FRAME) play_worm_sound(1); /* 14937 */
            if (movie_finished(&movie)) return 0;       /* 1CC85 */
            continue;
        }
        if (row_failed) return -1;
        if (check_skip_input()) return 1;               /* 10731 */
        wait_irq();
    }
}

/* 1070C, period 0. */
static void step_intro_movie(void)
{
    poll_intro_movie();
}

/* 10826 from 1085D (period 9) or 1087B (period 16): one step of the
   sky's 80 registers a call. */
static void intro_sky_timer(void)
{
    sky_timer_age+=sky_second ? 80 : 45;
    if (!sunrise(sky_second,sky_timer_age)) row_failed=1;
}

/* 105ED calls the fifth word with carry clear. 0 continues, 1 is a
   carry (a key), -1 a failure. */
static int start_callback(unsigned fn)
{
    switch (fn) {
    case 0x625: return play_back_movie(1);
    case 0x661: return play_back_movie(0);
    case 0x684:                                     /* 10684 */
    case 0x6bd: return play_front_movie();
    case 0x6aa: return hold_title();
    case 0xcf1b: return play_irulan();
    case 0x85d:
    case 0x87b:
        sky_timer_age=0;
        sky_second=fn==0x87b;
        return add_timed_callback(fn==0x85d ? 9 : 16,0x0826,intro_sky_timer) ? 0 : -1;
    case 0x6fc:                                     /* 106FC */
        session.sky_delay=0x3f;
        if (!add_timed_callback(16,TIMED_SKY_TRANSITION,step_sky_transition)) return -1; /* 13901 */
        /* fall through */
    case 0x704:
        if (!add_timed_callback(0,0x070c,step_intro_movie)) return -1; /* 10709 */
        poll_intro_movie();                         /* 1070C */
        return row_failed ? -1 : 0;
    case 0x798: return speak_intro_line();
    case 0x78d: return show_chani_and_speak();
    case 0x8b6: return slide_in_guard();
    case 0x71d: return play_worm_movie();
    }
    return 0;                                       /* 10F66 */
}

static unsigned sky_target[256];
static unsigned slide;

/* 1B9AE, period 1. DNVGA 3915h draws part of the disc on each call
   and returns carry every 110 calls; 1B98E then publishes the
   completed disc and 1B9E0 moves on by one equatorial cell. */
static unsigned globe_calls, globe_cell;
static int globe_latitude, globe_failed;

static int draw_prologue_globe(uint8_t *screen)
{
    return globe_intro(screen,(int)((globe_cell*65536+32768)/398),globe_latitude);
}

static void advance_prologue_globe(void)
{
    if (++globe_calls<110) return;
    globe_calls=0;
    if (!draw_prologue_globe(page)) globe_failed=1;      /* 1B98E */
    globe_cell=(globe_cell+1)%398;                       /* 1B9E0 */
}

/* 1B8EA adds 1B9AE to the timer list with period 1. Port: the disc
   of 1B8A7 is drawn here, and 1BA75 clamps its latitude. */
static int start_prologue_globe(void)
{
    globe_latitude=ui.globe_latitude;
    if (globe_latitude>-32 && globe_latitude<32) globe_latitude=globe_latitude<0 ? -32 : 32;
    globe_cell=ui.globe_longitude*398u>>16;
    globe_calls=0;
    return draw_prologue_globe(frame) && add_timed_callback(1,0xb9ae,advance_prologue_globe);
}

/* 102DE */
static int draw_prologue_stars(void)
{
    return stars_draw(frame,colors,0,-1);
}

/* 102E3, 1B85A. Draw the halo, reselect the star palette, then
   102F5 jumps to 1B8EA. */
static int draw_prologue_arrakis(void)
{
    return stars_draw(frame,colors,32,-1) &&
           select_sprite_sheet(1) && sprite(2,91,20) &&
           select_sprite_sheet(0x2c) && sprite(0,320,0) &&
           start_prologue_globe();
}

/* 1094A */
static int draw_desert_scene(void)
{
    return location_desert(frame,colors);
}

/* 10301 */
static int draw_prologue_palace(void)
{
    return clear_draw_buffer() && draw_sheet_origin(0x1b);
}

/* Port: the band below the slide uses a black DAC entry. Room and
   portrait palettes need not have black at index 0. */
static void fill_caption_band(void)
{
    int black=0;
    for (int i=1;i<255 && colors[black];++i)
        if (!colors[i]) black=i;
    if (colors[black]) {
        uint8_t used[256]={0};
        for (int i=0;i<320*152;++i) used[frame[i]]=1;
        for (int i=0;i<255;++i) if (!used[i]) {
            colors[black=i]=0;
            break;
        }
    }
    memset(frame+320*152,black,320*48);
}

/* 102C1 clears the buffer and calls word SI of CS:020Ah. Then
   1D068 loads phrase 117h plus SI, and 188AF presents it between
   two 19901 calls, all in the back buffer before the fade. */
static int prologue_slide(void)
{
    static int (*const slides[8])(void)={
        draw_prologue_stars, draw_prologue_arrakis, draw_desert_scene, intro_paul,
        intro_baron, draw_prologue_arrakis, intro_paul, intro_int15
    };
    clear_draw_buffer();                                  /* 1C0AD */
    if (!slides[slide-1]()) return 0;                     /* 102CC */
    session.phrase=(uint16_t)(0x117+slide);               /* 102D2 */
    clear_previous_phrase();                              /* 19901 */
    fill_caption_band();
    uint8_t *buffer=phrase_select_buffer(frame);
    int shown=present_phrase(session.phrase);             /* 102D5 188AF */
    phrase_select_buffer(buffer);
    if (!shown) return 0;
    clear_previous_phrase();                              /* 19901 */
    return 1;
}

/* 1C108 draw_with_transition. BP draws the back buffer (1C097), then
   DNVGA 3921h reveals it while it spins on CE7Ah, and 1C12A and 1C12D
   present the back page. DCE6h holds the timed callbacks meanwhile.
   The outgoing page and DAC are the ones 3959h last saved. */
static int draw_with_transition(unsigned type,int (*bp)(void))
{
    runtime.menu_transition=0x80;                         /* 1C108 */
    int ok=draw_to_back_buffer(bp);                       /* 1C10F */
    unsigned duration=transition_ms(type);
    for (unsigned ms=0;ok;ms+=5) {
        /* 272E swaps 5BFh entries 1..254 only, so 264D leaves entry 0
           at the outgoing colour for 3935h and later pages. */
        if (ms>=duration && type==0x3a) colors[0]=previous_colors[0];
        present_view();
        if (ms>=duration) break;                          /* 1C12A, 1C12D */
        transition_draw(type,ms,view_row,previous,previous_colors,page,palette);
        wait_irq();
    }
    runtime.menu_transition=0;                            /* 1C131 */
    return ok;
}

/* 1C102: 3959h saves the page and DAC, then 1C108 with transition 3Ah. */
static int save_and_fade(int (*bp)(void))
{
    intro_capture();                                      /* 1C102 3959h */
    return draw_with_transition(0x3a,bp);                 /* 1C106 */
}

/* 13916 through DNVGA 3951h with 227Dh set: the desert sky range
   moves toward the target by the difference over the steps left. */
static void fade_prologue_sky(unsigned bank,unsigned remaining)
{
    (void)bank;
    room_fade_sky(palette,sky_target,1,0,remaining);
    memcpy(colors,palette,sizeof colors);                 /* one DAC at 5BFh */
}

/* 138F1 with BL=0Ch: 13971 loads the target bank, 46D7h=40h and,
   unless a fade was running, 13916 joins the list with period 16.
   10277 then sets 46DFh. Port: the handler pointer goes with 46DFh,
   which leaves the bank in 46D8h as it was. */
static int start_prologue_sky(void)
{
    if (!room_sky(sky_target,12,1)) return 0;             /* 13971 */
    uint8_t bank=session.sky;
    time_sky_handler(fade_prologue_sky);                  /* 10277 */
    session.sky=bank;
    unsigned running=session.sky_delay;
    session.sky_delay=0x40;                               /* 138F7 */
    return running || add_timed_callback(16,TIMED_SKY_TRANSITION,step_sky_transition);
}

/* 13950, then 10285 clears 46DFh. */
static void stop_prologue_sky(void)
{
    session.sky_delay=0;
    remove_timed_callback(TIMED_SKY_TRANSITION);
    time_sky_handler(NULL);
}

/* 10911. Both a normal row boundary and early dismissal tear down
   the callbacks before the next row can inherit the old film. */
static int stop_intro_row(void)
{
    ripple_stop();                                        /* 139E6 */
    globe_close();                                        /* 1B930 */
    remove_timed_callback(0xb9ae);                        /* 1B935 */
    battle_close();                                       /* 10B21 */
    int ok=portrait_align(frame);                         /* 19985 */
    portrait_close();                                     /* 198E6 */
    ui.sky_fade_mode=1;                                   /* 22E3 */
    session.sky_delay=0;                                  /* 46D7 */
    remove_timed_callback(0x070c);
    remove_timed_callback(0x3916);
    remove_timed_callback(0x0a16);                        /* 10A3E */
    remove_timed_callback(0x0826);
    sky_timer_age=0;
    return ok;
}

void intro_close(void)
{
    showing=zooming=0;
    full_page=drawing_front=0;
    caption_cue=0;
    view_row=0;
    row_draw=0;
    if (mode!=INACTIVE) {
        stop_intro_row();
        sprite_release_sheet(intro_sheet_slot);
        intro_sheet_slot=-1;
        sheet=NULL;
        /* 10013 relocates the player at 102B8 after the prologue.
           The native attract loop can return to the title instead,
           so the montage gives back the locations it borrowed. */
        if (mode==MONTAGE) {
            world=borrowed;
            session.sky=saved_sky;
            session.animate_sky=saved_animate_sky;
        }
        mode=INACTIVE;
    }
}

/* Port: check_hnm's caption trace. 1CEFC's sheet and first cue, on a
   cleared page, then 1CF22 at each DBE8. */
int intro_captions_begin(unsigned language)
{
    intro_close();
    mode=PROLOGUE;
    if (!select_sprite_sheet(0x69+language)) return 0;
    caption_cue=0;
    memset(frame,0,sizeof frame);
    return 1;
}

const unsigned char *intro_caption_at(int number)
{
    return check_caption(number) ? frame : NULL;
}

int intro_active(void)
{
    return mode!=INACTIVE;
}

/* 1093F */
static unsigned next_word(void)
{
    return *montage_word++;
}

/* 1DE0C wait_for_music_cue. BX holds a bar shifted left four and a
   sixteenth: (60h less the ticks left in the bar) over six. Nothing
   waits while DBCDh is positive; a reached cue returns without carry
   and a key with it, both through 1DDE7's 1DE4E. Port guard: a song
   that stops inside the wait (its end, or Music Off) leaves the
   cue as reached, since DBCEh and DBD0h no longer move. */
int wait_for_music_cue(uint16_t cue)
{
    if (!(music_state.status&0x80)) return 0;             /* 1DE0C */
    runtime.scan_code=0;                                  /* 1DE16 */
    int skip=0;
    for (;;) {
        unsigned sixteenth=(((0x60u-music_state.left)&255)/6)&15; /* 1DE20 */
        unsigned at=((unsigned)music_state.bar<<4|sixteenth)&0xffff;
        if ((uint16_t)cue<=at) break;                     /* 1DE3D */
        if ((skip=check_skip_input())) break;             /* 1DE42 */
        if (!(music_state.status&0x80)) break;
        wait_irq();                                       /* 1DE48 */
    }
    clear_pending_key();                                  /* 1DDE8 */
    return skip;
}

/* 1DDF0 wait_for_music_or_ticks. With music the cue of the next row
   does the waiting. Otherwise a streaming voice (1ABA3) is waited out,
   and without one 1DDB0 waits AX ticks. A key during the voice keeps
   its carry and the key. */
static int wait_for_music_or_ticks(unsigned ticks)
{
    if (music_state.status&0x80) return 0;                /* 1DDF0 */
    if (!play_voice_streaming()) return wait_for_ticks_or_input(ticks); /* 1DDF7 */
    for (;;) {
        if (!play_voice_streaming()) return 0;            /* 1DDFC */
        if (check_skip_input()) return 1;                 /* 1DE01 */
        wait_irq();                                       /* 1DE04 */
    }
}

/* 105FD through 1061B, after a key (1) or a failure (-1). */
static int montage_exit(int result)
{
    showing=0;
    if (!portrait_align(frame)) result=-1;                /* 105FE, 19985 */
    memset(page,0,sizeof page);                           /* 10605, 38D5h */
    reset_view_origin();                                  /* 1060B, 10579 */
    movie_close(&movie);                                  /* 1060E, 1CA01 */
    world.ticks=2;                                        /* 10611 */
    if (!stop_intro_row()) result=-1;                     /* 10617 */
    return result;
}

/* 10592 through 1061B: the six words of each row from CS:4854h to the
   FFFFh after the last. 0 at the end (1059F jumps back to 10580), 1 on
   a key (105FD) and -1 when a drawing or film failed. */
static int play_rows(void)
{
    int result=0;
    for (;;) {
        view_row=24;                                      /* 10592, 3939h */
        unsigned cue=next_word();                         /* 10599 */
        if (cue==0xffff) return 0;                        /* 1059E */
        if (wait_for_music_cue((uint16_t)cue)) break;               /* 105A3 */
        showing=0;
        if (!stop_intro_row()) { result=-1; break; }      /* 105A8 */
        intro_capture();                                  /* 105AB, 3959h */
        row_draw=next_word();                             /* 105AF */
        row_failed=0;
        if (!draw(row_draw)) { result=-1; break; }        /* 105B4, 1C097 */
        portrait_run_sequence(0);                         /* 105B7 */
        ripple_stop();                                    /* 105BC */
        if (wait_for_music_cue((uint16_t)next_word())) break;       /* 105BF */
        unsigned transition=next_word();                  /* 105C9 */
        if (!(transition&0x8000)) {                       /* 105CE */
            if (!draw_with_transition(transition,no_operation)) { result=-1; break; } /* 105D3 */
            showing=1;                                    /* 105D6, 1C0F4 */
            ripple_stop();                                /* 105D9, 13A7C */
            if (world.room==4 && world.type<32 && !ripple_start(frame)) { result=-1; break; }
        }
        portrait_run_sequence(1);                         /* 105DC, 1C07C; 105DF */
        if (check_skip_input()) break;                    /* 105E4 */
        int called=start_callback(next_word());           /* 105E9 */
        if (called<0 || row_failed) { result=-1; break; }
        if (called) break;                                /* 105EF */
        unsigned ticks=next_word();                       /* 105F1 */
        if (ticks && wait_for_music_or_ticks(ticks)) break; /* 105F4, 105F8 */
        if (row_failed) { result=-1; break; }
    }
    return montage_exit(result ? result : 1);
}

/* 10580, one pass of the rows from CS:0337h. Escape (1DE54) leaves
   at once; otherwise 3959h saves the page, 1AEB7 stops the music and
   10945 points 4854h at the first row. */
static int montage_pass(void)
{
    if (consume_escape_key()) return montage_exit(1);     /* 10580 1DE54 */
    intro_capture();                                      /* 10585 3959h */
    music_stop();                                         /* 10589 1AEB7 */
    montage_word=&intro_script.virgin.prepare_at;         /* 1058C 10945 */
    return play_rows();
}

/* 10580 until a key (1) or a failure (-1). */
static int play_montage(void)
{
    for (;;) {
        int result=montage_pass();
        if (result) return result;
    }
}

/* Port: the view goes back on the page each tick once a row is
   presented, as the window paints only the page; a film drawn on the
   back page waits for its own 1C4CD. The sound driver's IRQ 0 goes
   with each tick of the host. */
static const PlayWaits *host_waits;

static void montage_tick(void)
{
    if (showing && (!full_page || drawing_front)) present_view();
    uint16_t before=(uint16_t)runtime.ticks;
    if (host_waits && host_waits->tick) host_waits->tick();
    else time_interrupt(1,1);
    for (uint16_t n=(uint16_t)((uint16_t)runtime.ticks-before);n;--n) movie_sound_tick();
}

/* Port: the opening's routines run with the montage tick, the skip
   input and the view as the portraits' page. */
static int run_opening(int (*routine)(void))
{
    host_waits=play_get_waits();
    PlayWaits waits=host_waits ? *host_waits : (PlayWaits){0};
    waits.tick=montage_tick;
    play_set_waits(&waits);
    int input=play_set_input_wait(WAIT_SKIP);
    portrait_timer_page(frame);
    int result=routine();
    portrait_timer_page(NULL);
    play_set_input_wait(input);
    play_set_waits(host_waits);
    return result;
}

/* Port: the montage borrows the world, the sky and the page. */
static int open_montage(void)
{
    intro_close();
    if (intro_script.end!=0xffff) return 0;
    borrowed=world;
    saved_sky=session.sky;
    saved_animate_sky=session.animate_sky;
    mode=MONTAGE;
    memcpy(colors,palette,sizeof colors);
    copy_full_page_to_back(frame);
    return 1;
}

/* 10580 from row 0337h. */
int intro_begin(void)
{
    if (!open_montage()) return -1;
    int result=run_opening(play_montage);
    intro_close();
    return result;
}

/* 109EF: CREDITS.HNM (descriptor 14h) into the view. */
static int intro_credits_film(void)
{
    return start_film(0x14);
}

/* 10309, after 10580 unless Escape left it (ZF, here CEE9h). The
   credits fade in (1C102) at row 24 of a clear page with 1AD50's song,
   and 10A16 (with 227Dh set, 10A23 draws on the front page through
   1C08E and 1CA60) plays them to their end or a key. */
static int play_credits(void)
{
    mode=PROLOGUE;
    clear_pending_key();                                  /* 1030B 1DE4E */
    drawing_front=0;                                      /* 1030E 1C07C */
    clear_draw_buffer();                                  /* 10311 1C0AD */
    full_page=0;
    view_row=24;                                          /* 10314 3939h */
    int result=-1;
    if (save_and_fade(intro_credits_film)) {              /* 1031E 1C102 */
        showing=1;
        play_credits_music();                             /* 10321 1AD50 */
        for (;;) {
            wait_irq();                                   /* Port: IRQ 0 of the busy loop */
            drawing_front=1;                              /* 10A16 10A23 1C08E */
            int shown=update_film();                      /* 10A2A 1CA60 */
            drawing_front=0;                              /* 10A1C pop DBDAh */
            if (shown<0) break;
            if (movie_finished(&movie)) { result=0; break; } /* 10327 1CC85 */
            if (check_skip_input()) { result=1; break; }  /* 1032C 1DD63 */
        }
    }
    showing=0;
    reset_view_origin();                                  /* 10332 10579 */
    return result;
}

int intro_credits(void)
{
    intro_close();
    int result=run_opening(play_credits);
    intro_close();
    return result;
}

/* 1000D..10013: the montage, the credits and the prologue, each
   skipped after Escape. */
int intro_opening(void)
{
    int result=intro_begin();                             /* 1000D 10580 */
    if (result<0) return result;
    if (!runtime.escape_key && (result=intro_credits())<0) return result; /* 10010 10309 */
    return intro_prologue();                              /* 10013 1021C */
}

/* 1021C play_prologue. 289Eh=8Ch sets the music level that 1ADE0
   lowers under each narration; 28E7h=1 forces the captions, which
   188DA would skip at 2, and 102AA clears it. Each slide fades in through
   1C102, starts its narrator, and waits 4000 ticks (1DDB0) while the
   timer list runs the globe and portrait callbacks. Escape at 1DE54
   or after the wait leaves through 10292. The caller holds 10226
   (Escape from the credits) and 1AD50 (the credits music), and the
   game start at 1029D (227Dh, C5h, DBE6h, 115h and 108F0). */
int intro_prologue(void)
{
    intro_close();
    if (!vga_initial_palette(colors)) return -1;
    mode=PROLOGUE;
    globe_failed=0;
    portrait_timer_page(page);
    ui.volume[2].level=0x8c;                              /* 1021C */
    ui.captions=1;                                        /* 10221 28E7 */
    int ok=1;
    if (runtime.escape_key) goto leave;                   /* 10226 */
    play_credits_music();                                 /* 10228 1AD50 */
    for (slide=1;slide<=8;++slide) {                      /* 1022E */
        if (!(ok=save_and_fade(prologue_slide))) goto leave; /* 10235 1C102 */
        play_special_voice(slide);                        /* 10238, 1023D */
        if (consume_escape_key()) goto leave;             /* 10241 */
        wait_for_ticks_or_input(0xfa0);                   /* 1024D */
        int escape=runtime.escape_key;
        ok=stop_intro_row() && !globe_failed;             /* 10251 */
        stop_digital_audio();                             /* 10254, 10257 */
        if (escape || !ok) goto leave;                    /* 1025C */
    }
    if (!(ok=draw_with_transition(0x10,draw_prologue_palace))) goto leave; /* 10269 */
    wait_for_ticks_or_input(0xc8);                        /* 1026F */
    ok=start_prologue_sky();                              /* 10274, 10277 */
    wait_for_ticks_or_input(0x4b0);                       /* 1027F */
    stop_prologue_sky();                                  /* 10282, 10285 */
    ok=draw_with_transition(0x10,clear_draw_buffer) && ok; /* 1028F */
leave:
    memset(page,0,sizeof page);                           /* 10292 lcall 38D5h */
    stop_digital_audio();                                 /* 1029A */
    ok=stop_intro_row() && !globe_failed && ok;           /* 102A7 */
    ui.captions=0;                                        /* 102AA 28E7 */
    portrait_timer_page(NULL);
    intro_close();
    return ok ? 0 : -1;
}


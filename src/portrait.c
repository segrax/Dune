#include "portrait.h"
#include "zoom.h"
#include "archive.h"
#include "sheet.h"
#include "sprite.h"
#include "room.h"
#include "init.h"
#include "state.h"
#include "text.h"
#include "dialogue.h"
#include "dispatch.h"
#include "timegame.h"
#include "mixer.h"
#include "speech.h"
#include "panel.h"
#include "battle.h"
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static uint8_t *sheet;
/* Offsets into the sheet: 47CCh part table, 47CAh sequence table,
   47D2h its last sequence, the mouth table, and 47C6h the next frame. */
static size_t size, parts, sequences, mouth, next_frame;
/* 1BF0h holds left and top. Width and height come from its right
   and bottom edges. */
static int left, top, width, height, shift_x, shift_y;
/* F0h is 0Ah, a byte offset into the sequence table, for the
   Harkonnen captain's second set of strips. Here it counts sequences. */
static unsigned sequence_base;
/* 22A6h, the sheet held in memory, and its 22A8h margin copied to the
   balloon layouts at 2224h, 222Ch and 2234h. */
enum { NO_SHEET=0xffff };
static unsigned loaded_sheet=NO_SHEET;
static unsigned tick, action_tick, timer_tick;

/* 19945. Callback ticks are consumed by portrait_step when its page is
   available. The cutscenes supply elapsed time without a game clock;
   a blocking cutscene wait names its page, and the callback draws on
   it as DOS does. */
static unsigned char *timer_page;

static void portrait_timer(void)
{
    ++timer_tick;
    if (timer_page) portrait_step(0,timer_page,NULL);
}

void portrait_timer_page(unsigned char *page)
{
    timer_page=page;
}

static void start_portrait_timer(void)
{
    timer_tick=tick;
    if (!timed_callback_installed(0x99be))
        add_timed_callback(16,0x99be,portrait_timer);
}
/* 47D0 holds the merchant, Fremen or Paul variant plus one, or zero.
   47D1 bit 80h runs the sequence and bit 10h selects the idle strips. */
static unsigned appearance, flags;
static unsigned digit_parts[5];
static int remaining, closing, enabled, report_inset;
static int cover_left, cover_right, cover_top, cover_bottom;
enum { FRAME_MS=16*5, EXIT_MS=12*5, CUE_MS=8*5, NO_CUE=255 };
static unsigned char layer[64000], overlay[64000], behind[64000];
static uint8_t report_page[64000];
static int actor_id, captioned;
/* The face origin the layer was drawn for. 198B2 keeps the inset on
   screen when the sheet changes, and 19D94 places the next sheet's lips
   from its own header origin, so the two differ until a fresh face. */
static int origin_left, origin_top;
/* 198C9 restores the old face's rectangle from the backdrop. */
static int erase_pending, erase_left, erase_top, erase_width, erase_height;
/* DS:DC26h, the state of the line 1A75C starts. */
#pragma pack(push,1)
typedef struct {
    uint16_t cue;       /* DC26h next cue in the type 5 block, 0 for none */
    uint16_t mouth_row; /* DC28h the 27FAh row 1A6CC resolved for the speaker */
    uint8_t last_cue;   /* DC2Ah shape on screen, FFh after 1A740 */
    uint8_t started;    /* DC2Bh set by 1A768 */
    uint16_t start;     /* DC2Ch CE7Ah where the current cue began */
    uint16_t fraction;  /* DC2Eh its fraction, 8000h at 1A77A */
    uint16_t place;     /* DC30h the place name 1A789 chains */
} DialogueVoice;
#pragma pack(pop)
static_assert(sizeof(DialogueVoice)==12, "DC26h dialogue voice");
static DialogueVoice line_voice={0,0,NO_CUE};
/* The troop record (4756h or 4758h) behind the face, and the speaker
   47C4h held when it was presented. */
static unsigned face_speaker=0xffff, face_troop;
/* The page the face was opened on, which 19E36 presents and 19E75
   draws the inset for, and whether 1A7C2 has changed it since the
   screen last looked. A failed draw is reported by portrait_step. */
static uint8_t *voice_page;
static int voice_drawn, voice_failed;
/* DS:37DA, the recording 1A8BC names and 1A83F opens. */
static char voice_file[sizeof voice_name];
static uint8_t zoom_view[320*152];
static uint16_t zoom_start;
static int idle_strip=-1;

/* 1C85B reset_portrait_idle_timer: 476E is CE7A, 4772 1770h ticks. */
void reset_portrait_idle_timer(void)
{
    session.idle_start=(uint16_t)runtime.ticks;
    session.idle_period=0x1770;
}

/* 1C868 play_portrait_zoom: no zoom while the voice plays, for a face
   past 22A6's 11h or one whose 27B6 centre is zero; random_masked picks
   the strip. 11B09 plays the strip to its end with wait_ticks. */
int play_portrait_zoom(int speaking)
{
    unsigned id=ui.portrait_id;
    if (!sheet || speaking || test_voice_active() || id>=17 || !(zoom_center[id].x || zoom_center[id].y))
        return 0;
    idle_strip=ui.opening ? ZOOM_CHANI : random_masked(1) ? ZOOM_SHORT : ZOOM_LONG;
    zoom_start=(uint16_t)runtime.ticks;
    return 1;
}

/* Port: one frame of the strip 1C868 plays, CE7A ticks of 5 ms after
   its start. A voice cuts it short. Nonzero while a strip was up. */
int portrait_zoom_step(int speaking,const uint8_t *page)
{
    if (idle_strip<0) return 0;
    unsigned age=(uint16_t)((uint16_t)runtime.ticks-zoom_start)*5u;
    if (!sheet || speaking || !zoom_draw(zoom_view,page,ui.portrait_id,idle_strip,age))
        idle_strip=-1;
    return 1;
}

const uint8_t *portrait_zoom_view(void)
{
    return idle_strip>=0 ? zoom_view : NULL;
}

/* 19BEE expands the parts into two 200-byte lists at 4540h and 4608h. */
#pragma pack(push,1)
typedef struct { uint16_t count; PartSprite items[66]; } FaceFrame;
#pragma pack(pop)
_Static_assert(offsetof(FaceFrame,items)==2 && sizeof(FaceFrame)==0x4608-0x4540,
               "CD portrait sprite list");
static FaceFrame previous;

/* VGA driver entry 3949 with BP=6 (DNVGA 3A46, DN386 3A52): the 80 by
   38 pixels of the view DS at DX,BX expanded into 4 by 4 blocks over
   the 320 by 152 page ES. */
void portrait_background(uint8_t *backdrop, const uint8_t *view, int x, int y)
{
    /* Port: native page bounds; 13B32 clamps the anchor first. */
    if (!backdrop || !view || x<0 || y<0 || x>240 || y>113) return;
    for (int row=0;row<38;++row) {
        uint8_t *line=backdrop+row*4*320;
        const uint8_t *source=view+(row+y)*320+x;
        for (int col=0;col<80;++col)
            memset(line+4*col,source[col],4);
        for (int i=1;i<4;++i) memcpy(line+320*i,line,320);
    }
}

static void reload_speaker_sheet(void);
static unsigned speaker_record(unsigned speaker);
static unsigned resolve_actor_appearance(unsigned actor, unsigned troop);

static const OffsetTable *table_at(size_t at)
{
    return (const OffsetTable *)(sheet+at);
}

#pragma pack(push,1)
/* Creative Voice files. The first block follows the 26-byte header. */
typedef struct {
    char signature[20];
    uint16_t first_block, version, check;
} VocHeader;
/* Block lengths are 24 bits and exclude this header. */
typedef struct {
    uint8_t type;               /* 1 sound, 5 text: the mouth cues */
    uint16_t length_low;
    uint8_t length_high;
} VocBlock;
/* Rate 211 is 22,050 Hz and codec 0 is 8-bit PCM. */
typedef struct {
    VocBlock block;
    uint8_t rate, codec;
} VocSound;
#pragma pack(pop)
static_assert(sizeof(VocHeader)==26, "VOC header");
static_assert(sizeof(VocBlock)==4, "VOC block");
static_assert(sizeof(VocSound)==6, "VOC sound block");
enum { VOC_SOUND=1, VOC_TEXT=5, VOC_22050HZ=211, VOC_PCM8=0 };

static size_t block_length(const VocBlock *block)
{
    return block->length_low | (size_t)block->length_high<<16;
}

static int is_sound_block(const VocSound *sound)
{
    return sound->block.type==VOC_SOUND && sound->rate==VOC_22050HZ &&
           sound->codec==VOC_PCM8;
}

/* 1A7A5 stop_dialogue_voice. 1A7A8 takes 1A7C2 off the timer list and
   1A7AB clears DC26h, 1A7B1 restores talk. A playing line (DC2B) clears
   DC2B, closes the 3821 stream and restores the music; the driver drains
   what it holds. DC30h stays. */
static void stop_dialogue_voice(void)
{
    remove_timed_callback(TIMED_DIALOGUE_VOICE);              /* 1A7A8 */
    line_voice.cue=0;                                         /* 1A7AB */
    show_plain_talk_command();                                /* 1A7B1 */
    if (!test_voice_active()) return;                         /* 1A7B4 */
    clear_voice_active();                                     /* 1A7B9 */
    close_voice_stream();                                     /* 1A7BC */
    restore_music_volume();                                   /* 1A7BF */
}

void portrait_stop_voice(void)
{
    stop_dialogue_voice();
}

/* 19B8B. Stop the voice and clear the sequence. The timer callback is
   removed only when a strip was running. */
static void stop_portrait_animation(void)
{
    stop_dialogue_voice();
    session.mirror_portraits=0;                                 /* 19B90 */
    remaining=0;
    flags&=0x7f;
    size_t running=next_frame;
    next_frame=0;
    if (running) {
        remove_timed_callback(0x99be);
        enabled=0;
    }
}

/* 198F5 clear_dialogue_rect_markers: the viewport 1C06, the portrait
   1BF8 and the caption 1BEA. */
void clear_dialogue_rect_markers(void)
{
    ui.viewport.flags=0;
    ui.portrait.flags=0;
    ui.caption.flags=0;
}

/* 198E6 clears the shared panel markers before 19B8B. The native
   portrait also releases its sheet, which DOS keeps in the cache. */
void portrait_close(void)
{
    /* 198F5 clear_dialogue_rect_markers, then 47C8, 47AA and 479E. */
    clear_dialogue_rect_markers();
    session.portrait_frame=0;
    session.first_room_actor=0;
    session.phrase_shown=0;
    idle_strip=-1;
    ui.portrait_id=0xffff;
    captioned=0;
    erase_pending=0;
    voice_page=NULL;
    voice_drawn=0;
    stop_portrait_animation();
    free(sheet);
    sheet=NULL;
    loaded_sheet=NO_SHEET;
}

/* 19B09 redirects the first five offsets in the sheet, without
   changing the one-based sprite numbers compared at 19C54. */
static int portrait_sprite(uint8_t number)
{
    return number<=5 ? (int)digit_parts[number-1] : number-1;
}

/* 19C01 and 19D76. A one introduces a part in the second page. */
static int next_portrait_part(size_t *at)
{
    if (*at>=size) return -1;
    int part=sheet[(*at)++];
    if (part!=FRAME_WIDE) return part;
    if (*at>=size) return -1;
    return 256+sheet[(*at)++];
}

/* 19C08..19C22. Copy triples up to the part terminator. */
static int expand_part(unsigned part,FaceFrame *frame)
{
    const OffsetTable *table=table_at(parts);
    if (part<FIRST_PART || part-FIRST_PART>=table->length/2u) return 0;
    size_t at=parts+table->offset[part-FIRST_PART];
    while (at<size) {
        if (!sheet[at]) return 1;
        if (size-at<sizeof(PartSprite) || frame->count>=66) return 0;
        memcpy(frame->items+frame->count++,sheet+at,sizeof(PartSprite));
        at+=sizeof(PartSprite);
    }
    return 0;
}

/* 19BEE expand_portrait_frame. SI ends after the frame terminator. */
static int expand_portrait_frame(size_t *at,FaceFrame *frame)
{
    frame->count=0;
    for (;;) {
        int part=next_portrait_part(at);
        if (!part) return 1;
        if (part<0 || !expand_part((unsigned)part,frame)) return 0;
    }
}

/* 19D2D. Port: the layer is relative to the face, so translate the
   origin and clipping box together before entering the sprite driver. */
static int draw_parts_at(const FaceFrame *frame,PanelBounds box,unsigned *palette,int dx,int dy)
{
    for (unsigned i=0;i<frame->count;++i) {
        PartSprite part=frame->items[i];
        if (!sprite_draw_clipped(sheet,size,portrait_sprite(part.sprite),layer,palette,
                                 part.x+dx,part.y+dy,box.left,box.top,box.right,box.bottom))
            return 0;
    }
    return 1;
}

/* 19D16 copies just the count and the live triples before drawing. */
static int draw_parts(const FaceFrame *frame,PanelBounds box,unsigned *palette)
{
    memcpy(&previous,frame,2+frame->count*sizeof(PartSprite));
    return draw_parts_at(frame,box,palette,0,0);
}

/* 19D94. Draw the individual triples at the current sheet's
   absolute origin in the report page. The 46D2 crop and 47D4
   destination shift are common to all triples at presentation. */
static int draw_translated_portrait_part(unsigned part,unsigned *palette)
{
    FaceFrame sprites={0};
    if (!expand_part(part,&sprites)) return 0;
    for (unsigned i=0;i<sprites.count;++i) {
        const PartSprite *p=sprites.items+i;
        if (!sprite_draw_clipped(sheet,size,portrait_sprite(p->sprite),report_page,palette,
                                 left+p->x,top+p->y,0,0,320,152)) return 0;
    }
    return 1;
}

/* 19D6A draws each part directly. No 4540 comparison or 1BF8 marker. */
static int draw_translated_portrait_frame(size_t *at,unsigned *palette)
{
    memset(report_page,0,sizeof report_page);
    for (;;) {
        int part=next_portrait_part(at);
        if (!part) return 1;
        if (part<0 || !draw_translated_portrait_part((unsigned)part,palette)) return 0;
    }
}

/* 19DF8 clips the voice sprites to the rectangle at DC28h, the row of
   the sheet 1A6CC resolved for the speaker, offset by 1BF0h. Some
   parts include an entire face layer to restore the skin behind lips. */
static const PanelBounds *mouth_box(void)
{
    unsigned row=(uint16_t)(line_voice.mouth_row-0x27fa);
    if (row%sizeof(PanelBounds) || row/sizeof(PanelBounds)>=sizeof mouth_bounds/sizeof *mouth_bounds)
        return NULL;
    return &mouth_bounds[row/sizeof(PanelBounds)];
}

static int draw_mouth(size_t entry,unsigned *palette)
{
    const PanelBounds *row=mouth_box();
    if (!row) return 0;
    /* 19E75 sends the part through 19D94, which adds this sheet's
       1BF0h less the crop at 46D2h, and clips it to the inset at 47D4h
       alone. portrait_crop applies that clip. */
    if (report_inset) return draw_translated_portrait_part(sheet[entry],palette);
    PanelBounds box=*row;
    if (box.left>=box.right || box.right>320 || box.top>=box.bottom || box.bottom>152)
        return 0;
    FaceFrame lips={0};
    return expand_portrait_frame(&entry,&lips) &&      /* 19E33 */
           draw_parts_at(&lips,box,palette,left-origin_left,top-origin_top);
}

/* 19D3C and 19DFE use the same origin for body and mouth. The panel
   texture goes behind the speaker, while the text stays in front. */
static void compose(unsigned char *page)
{
    int x=left+shift_x, y=top+shift_y;
    if (captioned==2)
        for (int i=0;i<320*152;++i)
            if (overlay[i]) page[i]=overlay[i];
    for (int j=0;j<height && y+j<152;++j)
        for (int i=0;i<width && x+i<320;++i) {
            unsigned char color=layer[j*320+i];
            if (color) page[(y+j)*320+x+i]=color;
        }
    /* 197BD: subtitles are blitted again only while 479E holds 223Ch,
       which 18888 replaces with 1. */
    if (captioned==2 || (captioned==1 && session.phrase_shown==0x223c))
        for (int i=0;i<320*152;++i)
            if (overlay[i] && (captioned==1 || overlay[i]==240)) page[i]=overlay[i];
}

/* 109C7 shifts the rectangle for the Baron and Feyd in cutscenes, only
   when its left edge is less than DX. The right edge is clipped at 320,
   which compose applies per pixel. DOS has no vertical offset. */
int portrait_position(int dx,int dy,unsigned char *page,unsigned *palette)
{
    if (!sheet || !page || !palette || dx<0 || dy<0 || dy>=152-top)
        return 0;
    shift_x=left<dx ? dx : 0;
    shift_y=dy;
    memcpy(page,behind,320*152);
    compose(page);
    return 1;
}

static void caption_palette(unsigned *palette)
{
    /* The room normally supplies the first and last sixteen entries.
       Special scenes can start with an empty palette. */
    if (!palette[15]) palette[15]=0xffffff;
    if (!palette[250]) palette[250]=0xd37945;
    if (!palette[251]) palette[251]=0xd7864d;
}

/* 191FC. Sequence offsets are relative to their own table, as added
   by "add si,es:[bp+si]". An invalid index yields the end of the sheet,
   which draw_frame rejects. */
static size_t sequence_at(unsigned sequence)
{
    const OffsetTable *table=table_at(sequences);
    if (sequence>=table->length/2u) return size;
    return sequences+table->offset[sequence];
}

/* 1994F. Ordinary actors pick one of four strips after the Harkonnen
   captain's offset at F0h. Other appearances have their own strip. */
static unsigned choose_portrait_sequence(void)
{
    if (!appearance) return random_masked(6)/2+sequence_base;
    return appearance-1;
}

/* 1996C. A forced appearance has a 64-frame strip starting at frame 32. */
static size_t seek_portrait_midpoint(size_t at)
{
    if (appearance)
        for (unsigned n=32;n && at<size;--n) {
            while (at<size && sheet[at]!=FRAME_END) ++at;
            ++at;
        }
    return at;
}

/* 105B7 and 105DF suspend 47D1 while the prepared page waits. */
void portrait_run_sequence(int running)
{
    if (!sheet || !next_frame) return;
    if (running) flags|=0x80;
    else flags&=0x7f;
}

/* 19908. 19918 takes the word count 18E16 left in 478C; cutscenes set
   their own with portrait_duration. 19936 schedules the timer at 19945
   only for a newly started sequence. */
static void start_portrait_sequence(void)
{
    unsigned sequence=choose_portrait_sequence();
    flags=0xc0;                                                  /* 19913 */
    remaining=4*(int)session.phrase_words;                       /* 19918 */
    size_t at=seek_portrait_midpoint(sequence_at(sequence));
    size_t running=next_frame;
    next_frame=at;
    session.portrait_frame=(uint16_t)at;
    if (!running && (int8_t)world.contact_mode<=0 &&
        !(actor_id==4 && world.stage>=21 && world.stage<32))
    {
        enabled=1;
        start_portrait_timer();
    }
}

/* 19CC6 extend_portrait_dirty_rect. The rectangle at D834 is in
   screen coordinates. Sprite width is the low nine bits of word zero. */
static int extend_portrait_dirty_rect(PanelBounds *box,const PartSprite *part)
{
    const SpriteHeader *sprite=(const SpriteHeader *)sprite_lookup(
        sheet,size,portrait_sprite(part->sprite),NULL);
    if (!sprite) return 0;
    int x=left+shift_x+part->x, y=top+shift_y+part->y;
    if (x<box->left) box->left=(uint16_t)x;
    if (y<box->top) box->top=(uint16_t)y;
    x+=sprite->width_flags&511;
    y+=sprite->height;
    if (x>box->right) box->right=(uint16_t)x;
    if (y>box->bottom) box->bottom=(uint16_t)y;
    return 1;
}

/* 19C54. For each triple, scan the entire other list. Clip the
   accumulated rectangle at the end of EACH pass, including the first. */
static int compare_part_list(PanelBounds *box,const FaceFrame *a,const FaceFrame *b)
{
    for (unsigned i=0;i<a->count;++i) {
        unsigned j=0;
        while (j<b->count && memcmp(a->items+i,b->items+j,sizeof(PartSprite))) ++j;
        if (j==b->count && !extend_portrait_dirty_rect(box,a->items+i)) return 0;
    }
    unsigned action=session.action&255;
    if (action!=0x81 && test_voice_active()) {                      /* 19C79 */
        unsigned actor=session.speaker&255;
        if (actor==9 || actor==12) return 1;
        const PanelBounds *row=mouth_box();
        if (!row) return 0;
        uint16_t limit=row->top;
        if (limit<box->bottom) {
            box->bottom=limit;
            if (limit<=box->top) {
                box->left=319;                           /* 19CBF */
                return 1;
            }
        }
    }
    if (action==0x80 && box->bottom>76) {                /* 19CA6 */
        box->bottom=76;
        if (box->bottom<=box->top) box->left=319;
    }
    return 1;
}

/* 19C2D. Removals first, then additions, sharing D834. */
static int compare_portrait_parts(PanelBounds *box,const FaceFrame *current)
{
    *box=(PanelBounds){319,199,0,0};
    return compare_part_list(box,&previous,current) &&
           compare_part_list(box,current,&previous);
}

/* 19BB1. Restore the dirty rectangle before redrawing in part order.
   Port: clear the transparent layer there. refresh presents the changes
   over the saved backdrop without overwriting a later panel or caption. */
static int draw_portrait_frame(unsigned *palette)
{
    FaceFrame current;
    if (!expand_portrait_frame(&next_frame,&current)) return 0;
    int x=left+shift_x, y=top+shift_y;
    PanelBounds box;
    if (!previous.count) {
        box=(PanelBounds){(uint16_t)x,(uint16_t)y,(uint16_t)(x+width),(uint16_t)(y+height)};
        ui.portrait.flags=0x80;                           /* 19BC5 */
        memset(layer,0,sizeof layer);
    } else {
        if (!compare_portrait_parts(&box,&current)) return 0;
        if (box.left==319) return 1;                      /* 19BCF */
    }
    if (box.bottom>152) box.bottom=152;                   /* 19BDA */
    if (box.right>320) box.right=320;
    if (box.left>=box.right || box.top>=box.bottom) return 1;
    box.left=(uint16_t)(box.left-x);
    box.top=(uint16_t)(box.top-y);
    box.right=(uint16_t)(box.right-x);
    box.bottom=(uint16_t)(box.bottom-y);
    for (int row=box.top;row<box.bottom;++row)
        memset(layer+row*320+box.left,0,box.right-box.left);
    return draw_parts(&current,box,palette);
}

/* 19BAC. SI survives the speaker sheet reload. */
static int draw_frame(unsigned *palette)
{
    size_t at=next_frame;
    reload_speaker_sheet();
    next_frame=at;
    return sheet && draw_portrait_frame(palette);
}

/* 1A25B. Each row has a phrase key followed by the COMMAND text,
   x, y and ink/background pair to place on the raised panel. */
void portrait_action(unsigned phrase)
{
    for (unsigned i=0;i<sizeof gestures/sizeof *gestures;++i) {
        const PortraitGesture *row=&gestures[i];
        if (row->phrase>phrase) break;
        if (row->phrase!=phrase) continue;
        session.action_detail=(uint16_t)i;
        session.action=row->command==56 ? 0x1001 : 0x0a01;
        return;
    }
}

/* 19B09 substitutes sprites 0..4 with a right-aligned five-digit
   amount. Slot 5 is blank, 6..15 contain the decimal digits. */
static void install_portrait_digits(void)
{
    if (session.action_detail>=sizeof gestures/sizeof *gestures) return;
    const PortraitGesture *row=&gestures[session.action_detail];
    if (row->command<56) return;
    unsigned amount=row->command==56 ? world.smuggler_debt : world.trade_price;
    unsigned first=5, divisor=10000;
    for (unsigned i=0;i<5;++i) {
        unsigned digit=(amount/divisor)%10;
        if (digit) first=6;
        digit_parts[i]=first+digit;
        divisor/=10;
    }
}

/* 19AB4. A queued gesture (47E1h=1) starts the 20-frame raise strip
   and returns 1, the DOS carry. The next call (81h) prints the command
   on the raised panel, leaving 80h until 19B49 lowers it. 19CA6 then
   clips subsequent animation at scanline 76. */
static int advance_portrait_gesture(uint8_t *page,size_t *at,int *changed)
{
    unsigned state=session.action&255;
    if (!state) return 0;
    if (!(state&128)) {
        session.action|=128;
        install_portrait_digits();
        *at=sequence_at(session.action>>9);
        remaining=20;
        return 1;
    }
    if (!(state&1)) return 0;
    session.action=(uint16_t)((session.action&0xff00)|128);
    if (session.action_detail>=sizeof gestures/sizeof *gestures) return 0;
    const PortraitGesture *row=&gestures[session.action_detail];
    if (row->command>=56) return 0;
    char label[256];
    if (!text_read(0,row->command,0,label,sizeof label)) return 0;
    int y=row->y;
    for (char *line=label;line;) {
        char *next=strchr(line,'\n');
        if (next) *next++=0;
        text_small(page,row->x,y,row->ink,line);
        line=next;
        y+=7;
    }
    *changed=1;
    return 0;
}

/* 19A60. Skip into the chosen idle strip and play eight frames. */
static size_t skip_portrait_frames(size_t at,unsigned count)
{
    for (;count && at<size;--count) {
        while (at<size && sheet[at]!=FRAME_END) ++at;
        ++at;
    }
    remaining=8;
    return at;
}

/* 19A7B. Returns the random word. A non-zero high byte leaves the
   current frame in place, except at 19F27 when a recorded line starts. */
static unsigned choose_portrait_blink_strip(size_t *at)
{
    unsigned sequence=appearance, mask=0xf18;
    if (!sequence) {
        sequence=5;
        mask=0xf38;
        if (actor_id==7 && world.stage>=200) ++sequence;
    }
    *at=sequence_at(sequence-1+sequence_base);
    return random_masked((uint16_t)mask);
}

/* 199F6. Count and draw one frame. 19B6E also enters here. */
static int advance_portrait_frame(size_t at,unsigned *palette)
{
    --remaining;
    next_frame=at;
    session.portrait_frame=(uint16_t)at;
    return draw_frame(palette) ? 1 : -1;
}

/* 199DA. Long expressions play to their terminator. After the word
   countdown expires the timer picks short eight-frame idle segments. */
static int advance_portrait_sequence(uint8_t *page,unsigned *palette)
{
    int changed=0;
    /* 199DA reloads the sheet of 47C4h first. */
    reload_speaker_sheet();
    if (!sheet) return -1;
    size_t at=next_frame;
    if (!(flags&0x80)) return 0;
    if (!(flags&0x10)) {
        while (at<size && sheet[at]==SEQUENCE_END) {
            /* 19A1D */
            if (remaining<0) {
                flags|=0x10;
                goto idle;
            }
            at=seek_portrait_midpoint(sequence_at(choose_portrait_sequence()));
            next_frame=at;
        }
        return advance_portrait_frame(at,palette);
    }
idle:
    /* 19A40 */
    at=next_frame;
    if (remaining<=0 && !advance_portrait_gesture(page,&at,&changed)) {
        unsigned pick=choose_portrait_blink_strip(&at);
        if (pick>>8) return changed;
        at=skip_portrait_frames(at,pick&255);
    }
    int result=advance_portrait_frame(at,palette);
    return result<0 ? -1 : (result|changed);
}

/* 19F1C. A recorded line always starts a fresh idle strip, on the
   sheet of the speaker now in 47C4h. */
static void begin_voiced_blink_strip(void)
{
    size_t at;
    reload_speaker_sheet();
    if (!sheet) {
        next_frame=size;
        return;
    }
    flags|=0x10;
    unsigned pick=choose_portrait_blink_strip(&at);
    next_frame=skip_portrait_frames(at,pick&255);
}

/* 19918. Cutscenes set a fixed word count before the timer starts. */
void portrait_duration(unsigned words)
{
    remaining=4*(int)words;
}

/* 13B43..13B55: DNVGA scales the room at DBDA into the DBDE backdrop,
   whose 1470 view 1C43E restores. */
int portrait_closeup(uint8_t *page, int x, int y)
{
    portrait_background(behind,page,x,y);                     /* 13B43 */
    return restore_view_from_backdrop(page,behind);           /* 13B55 */
}

/* 13AF9 prepare_dialogue_backdrop. In a battle 1C43E restores the view
   10B19 saved. A zoomed room (47A4 bit 7) stays, as does a speaker
   without an anchor (0Fh plus 476C for a chief). Otherwise 13B28 sets
   bit 7, 137B5 draws the room on the page without its figures and
   13B43 enlarges the 80 by 38 pixels at the anchor, clamped to F0h and
   71h, by four. Returns 0 if a page could not be drawn. */
int prepare_dialogue_backdrop(uint8_t *page, int (*draw_location_view)(uint8_t *page))
{
    if (world.battle) return battle_backdrop(page);           /* 13AF9, 13B00 */
    if ((int8_t)session.room_flags<0) return 1;               /* 13B03 */
    unsigned slot=session.speaker;                            /* 13B0A */
    if ((slot&255)==15) slot=(slot&0xff00)|((slot+session.chief_slot)&255); /* 13B11 */
    /* Port: DOS reads past 47F8h for speakers from 17h. */
    if (slot>=sizeof session.anchors/sizeof *session.anchors) return 1;
    unsigned x=session.anchors[slot].x, y=session.anchors[slot].y; /* 13B1B, 13B23 */
    if (x&0x8000) return 1;                                   /* 13B21 */
    session.room_flags|=0x80;                                 /* 13B28 */
    if (!draw_location_view(page)) return 0;                  /* 13B2D */
    if (x>=0xf0) x=0xf0;                                      /* 13B32 */
    if (y>=0x71) y=0x71;                                      /* 13B3B */
    return portrait_closeup(page,(int)x,(int)y);              /* 13B43..13B55 */
}

/* The drawn phrase's backdrop put back (18C95..). */
/* 1C412. Cutscenes and the portrait renderer use the same backdrop
   page. A 1C477 view capture leaves its lower panel untouched. */
const uint8_t *portrait_save_backdrop(const uint8_t *page)
{
    memcpy(behind,page,sizeof behind);
    return behind;
}

/* 1C477. The native face backdrop contains just the room view.
   Reject empty or inverted spans before copying any rows. */
static void save_backdrop_rectangle(const uint8_t *page,PanelBounds box)
{
    if (box.bottom>152) box.bottom=152;
    if (box.right>320) box.right=320;
    if (box.left>=box.right || box.top>=box.bottom) return;
    for (unsigned y=box.top;y<box.bottom;++y) {
        unsigned start=320*y+box.left;
        memcpy(behind+start,page+start,box.right-box.left);
    }
}

/* 19BE6 restores the face's rectangle from the backdrop. */
static void restore_face_rectangle(unsigned char *page)
{
    int n=320-left-shift_x;
    if (n>width) n=width;
    for (int j=0;n>0 && j<height && top+shift_y+j<152;++j) {
        int k=(top+shift_y+j)*320+left+shift_x;
        memcpy(page+k,behind+k,n);
    }
}

/* 18CB5. With 28E7 clear the whole view is restored, otherwise only
   the 1BE2 hit rectangle (empty after a subtitle, 18895). 18CC0
   invalidates the part comparison and
   18CC9 1C4DD presents 1470, repainting the panel animation. */
static void erase_caption(unsigned char *page)
{
    if (!captioned || !sheet || !page) return;
    PanelBounds box=ui.caption.bounds;
    if (!ui.captions) box=(PanelBounds){0,0,320,152};           /* 18C98 */
    for (unsigned y=box.top;y<box.bottom && y<152;++y)
        for (unsigned x=box.left;x<box.right && x<320;++x)
            if (overlay[y*320+x]) page[y*320+x]=behind[y*320+x];
    captioned=0;
    if (session.portrait_frame && !report_inset && session.portrait_frame<size) {
        size_t saved=next_frame;
        unsigned scratch[256]={0};
        previous.count=0;
        next_frame=session.portrait_frame;
        if (!draw_portrait_frame(scratch)) voice_failed=1;
        next_frame=saved;
        restore_face_rectangle(page);                  /* 18CC6 19BAC */
    }
    compose(page);
    static const PanelBounds view={0,0,320,152};
    (void)present_screen_rectangle(page,page,&view);
}

/* 19901 clear_previous_phrase. Leave all three hit rectangles alone. */
void clear_previous_phrase(void)
{
    session.phrase_shown=0;
}

/* 18C8A erase_previous_phrase: 479E is taken (xchg with 0), and a phrase
   that was drawn (2 or more) has its backdrop put back. */
void erase_previous_phrase(unsigned char *page)
{
    uint16_t phrase=session.phrase_shown;
    session.phrase_shown=0;                            /* 18C8C */
    if (phrase<2) return;
    if (ui.captions) ui.caption.flags=0;               /* 18CB0 */
    erase_caption(page);
}

static void draw_caption(unsigned char *page,unsigned *palette,const char *s,unsigned mode,int face)
{
    if (!sheet || !page || !palette) return;
    erase_caption(page);
    /* 18E9E adds the words on each line, then 1991D scales by four. */
    if (!tick && !(flags&0x10) && s) {
        int in_word=0;
        unsigned words=0;
        for (const char *p=s;*p;++p) {
            int letter=*p!=' ' && *p!='\n' && *p!=6 && *p!=8;
            if (letter && !in_word) ++words;
            in_word=letter;
        }
        portrait_duration(words);
    }
    if (!s || !*s || mode>=2) return;
    int roll=-1; /* 18DD3 rolls again for each phrase */
    if (mode==1 && text_balloon(overlay,s,ui.balloon_layouts[0],&roll)) captioned=2;
    else if (text_subtitles(overlay,s,(int8_t)world.contact_mode>0 ? 8 : 240)) captioned=1;
    else return;
    caption_palette(palette);
    if (face) compose(page);
    else if (captioned==2) for (int i=0;i<320*152;++i) if (overlay[i]) page[i]=overlay[i];
}

void portrait_caption(unsigned char *page,unsigned *palette,const char *s,unsigned mode)
{
    draw_caption(page,palette,s,mode,1);
}

/* 18B11 for 188E1: a balloon is drawn over the face, which 1978E draws
   again after it; subtitles wait for 197C5 blit_subtitles. */
void portrait_phrase(unsigned char *page,unsigned *palette,const char *s,unsigned mode)
{
    draw_caption(page,palette,s,mode,0);
}

void portrait_protect(int x,int y,int w,int h)
{
    cover_left=x;
    cover_top=y;
    cover_right=x+w;
    cover_bottom=y+h;
}

/* Apply only changed pixels. The compass and contact report can have
   been painted over the original layer after the portrait was opened. */
/* 1908C. A portrait blit crossing the subtitle baseline restores
   the nontransparent pixels of the scratch strip within its clip. */
static void restore_caption_strip(uint8_t *page,int x,int y,int right,int bottom)
{
    if (session.phrase_shown!=0x223c || bottom<=session.caption_top ||
        captioned!=1 || session.caption_top>146) return;
    int strip_top=session.caption_top;
    if (y<strip_top) y=strip_top;
    if (right>320) right=320;
    if (bottom>146) bottom=146;
    for (int row=y;row<bottom;++row)
        for (int col=x;col<right;++col) {
            if (col>=cover_left && col<cover_right && row>=cover_top && row<cover_bottom) continue;
            unsigned offset=320*row+col;
            if (overlay[offset]) page[offset]=overlay[offset];
        }
}

static void refresh(uint8_t *page,const uint8_t *old)
{
    int x=left+shift_x, y=top+shift_y;
    unsigned actor=session.speaker&255;
    int except=test_voice_active() && (actor==9 || actor==12);
    int bottom=!except && (session.action&255)==128 ? 76 : 152;
    for (int j=0;j<height && y+j<bottom;++j) {
        for (int i=0;i<width && x+i<320;++i) {
            int at=(y+j)*320+x+i, k=j*320+i;
            if (old[k]==layer[k]) continue;
            if (x+i>=cover_left && x+i<cover_right && y+j>=cover_top && y+j<cover_bottom)
                continue;
            if (captioned && overlay[at] && (captioned==1 || overlay[at]==240)) continue;
            unsigned bg=captioned==2 && overlay[at] ? overlay[at] : behind[at];
            if (page[at]==(old[k] ? old[k] : bg))
                page[at]=layer[k] ? layer[k] : (uint8_t)bg;
        }
    }
    if (bottom>y+height) bottom=y+height;
    restore_caption_strip(page,x,y,x+width,bottom);
}

/* 19E18. Each merchant has five mouth shapes, any other appearance
   four. 22A6h selects the merchant's stride. 19E2D doubles the index
   into the last sequence in the animation. */
static size_t select_mouth_shape(unsigned cue)
{
    unsigned index=cue;
    if (appearance)
        index+=(loaded_sheet==13 ? 5 : 4)*(appearance-1);
    return mouth+index*sizeof(MouthShape);
}

/* 19DE3 draw_speaker_mouth. A speaker of 10h or above has no mouth.
   Otherwise the sheet follows 47C4h first, so a speaker changed while
   the line plays puts its own lips on the face still on screen. */
static int draw_speaker_mouth(unsigned cue, unsigned *palette)
{
    if (session.speaker>=16) return 0;
    reload_speaker_sheet();
    if (!sheet) return -1;
    size_t entry;
    if (report_inset) {
        /* 19E75 adds four shapes per appearance in a byte, without the
           merchant's stride or a check for a fixed face, except for 0Ch. */
        unsigned index=cue;
        if (session.speaker!=12) index=(index+4*(appearance-1))&255;
        entry=mouth+index*sizeof(MouthShape);
    } else entry=select_mouth_shape(cue);
    if (entry+sizeof(MouthShape)>size) return 0;
    unsigned part=sheet[entry];
    if (!report_inset && part==FRAME_WIDE) part=256+sheet[entry+1];
    if (part<FIRST_PART || part-FIRST_PART>=table_at(parts)->length/2u) return 0;
    return draw_mouth(entry,palette) ? 1 : -1;
}

/* 198D9 puts the backdrop back where the erased face was and 198DF
   1C4F0 presents its rectangle 1BF0, whose 1C517 repaints the panel
   animation where they overlap. */
static void present_erase(uint8_t *page)
{
    if (!erase_pending || !page) return;
    erase_pending=0;
    for (int j=0;j<erase_height && erase_top+j<152;++j) {
        int n=erase_width;
        if (erase_left+n>320) n=320-erase_left;
        if (n>0) memcpy(page+(erase_top+j)*320+erase_left,behind+(erase_top+j)*320+erase_left,n);
    }
    const PanelBounds face={(uint16_t)erase_left,(uint16_t)erase_top,
                            (uint16_t)(erase_left+erase_width),(uint16_t)(erase_top+erase_height)};
    (void)present_screen_rectangle(page,page,&face);
}

/* 1A814 next_mouth_cue, from the type 5 block 1A83F left in the 3813
   buffer. FFh ends the block, and the pointer stays on it. */
static unsigned next_mouth_cue(void)
{
    unsigned di=line_voice.cue;
    if (!di || !speech_state.buffer || di>=VOICE_BUFFER) return NO_CUE; /* 1A818 */
    unsigned cue=speech_state.buffer[di];                     /* 1A824 */
    if (cue==NO_CUE) return NO_CUE;                           /* 1A827 */
    line_voice.cue=(uint16_t)(di+1);                          /* 1A82B */
    return cue;
}

/* 1A82E apply_mouth_cue draws only a changed shape. DOS has no limit on
   the cue: a shape past the appearance's four (five for a merchant) is
   the next appearance's. 19E36 presents a room face's lips unless EAh is
   above zero, which leaves them in the buffer; the inset is presented
   by the map's tick (19E75). */
static void apply_mouth_cue(unsigned cue)
{
    static uint8_t old[320*152];
    if (cue==line_voice.last_cue) return;
    line_voice.last_cue=(uint8_t)cue;
    unsigned scratch[256]={0};
    memcpy(old,layer,sizeof old);
    int result=draw_speaker_mouth(cue,scratch);
    if (result<0) {
        voice_failed=1;
        return;
    }
    if (report_inset) {
        voice_drawn|=result;
        return;
    }
    if (!voice_page || (int8_t)world.contact_mode>0) return;
    if (erase_pending) {
        /* 19DEC has changed the sheet and erased the face. */
        present_erase(voice_page);
        memset(old,0,sizeof old);
        result=1;
    }
    if (result) {
        refresh(voice_page,old);
        voice_drawn=1;
    }
}

int portrait_step(unsigned elapsed_ms, unsigned char *page, unsigned *palette)
{
    if (voice_failed) {
        voice_failed=0;
        return -1;
    }
    if (erase_pending && page) {
        present_erase(page);
        if (!sheet || !enabled || closing) return 1;
    }
    if (!sheet || !enabled || closing) return 0;
    unsigned target=elapsed_ms/FRAME_MS;
    if (!report_inset && timed_callback_installed(0x99be) && timer_tick>target)
        target=timer_tick;
    if (target<tick) tick=target;
    if (target==tick) return 0;
    uint8_t old[320*152];
    unsigned scratch[256]={0};
    memcpy(old,layer,sizeof old);
    int changed=0;
    while (tick<target) {
        ++tick;
        /* A slow host can cross both the final raise and the text draw
           in a single update. Commit the panel before the clip changes. */
        if (changed && (session.action&255)==129 && remaining<=0) {
            refresh(page,old);
            memcpy(old,layer,sizeof old);
        }
        /* 19945 every 10h ticks. 17AD9 paints a single frame of the
           report, which never schedules it. The lips are 1A7C2's. */
        if (!report_inset) {
            int result=advance_portrait_sequence(page,scratch);
            if (result<0) return -1;
            changed|=result;
        }
    }
    if (erase_pending) {
        /* A sheet change has erased the face. Whatever the new sheet
           drew goes onto the restored backdrop. */
        present_erase(page);
        memset(old,0,sizeof old);
        changed=1;
    }
    if (changed) refresh(page,old);
    (void)palette;
    return changed;
}

/* 19985. Finish the current group of eight body frames immediately.
   This calls the portrait timer directly, without advancing speech. */
int portrait_align(uint8_t *page)
{
    if (!sheet || report_inset || closing) return 1;
    uint8_t old[320*152];
    unsigned scratch[256]={0};
    while ((remaining&7) && (flags&0x80)) {
        memcpy(old,layer,sizeof old);
        int result=advance_portrait_sequence(page,scratch);
        if (result<0) return 0;
        if (result) refresh(page,old);
    }
    return 1;
}

/* 1949F/19B49. Lower the panel before scanning the next line. DOS
   waits 12 ticks between frames at 19B6E. Here each call draws the
   frames due by elapsed_ms and returns 1 until the strip ends. */
int portrait_finish_action(unsigned elapsed_ms, uint8_t *page, unsigned *palette)
{
    if (!sheet || !session.action) return 0;
    if (!closing) {
        if ((session.action&255)!=128) {
            session.action=0;
            return 0;
        }
        /* 19B52 */
        reload_speaker_sheet();
        if (!sheet) return 0;
        next_frame=sequence_at((session.action>>9)+1);
        session.action=(uint16_t)((session.action&0xff00)|0x81);
        closing=1;
        action_tick=0;
    }
    while (action_tick<=elapsed_ms/EXIT_MS) {
        if (advance_portrait_frame(next_frame,palette)<0) break;
        int n=320-left-shift_x;
        if (n>width) n=width;
        for (int j=0;n>0 && j<height && top+shift_y+j<152;++j) {
            int k=(top+shift_y+j)*320+left+shift_x;
            memcpy(page+k,behind+k,n);
        }
        compose(page);
        ++action_tick;
        if (next_frame>=size || sheet[next_frame]==SEQUENCE_END) break;
        if (action_tick>elapsed_ms/EXIT_MS) return 1;
    }
    /* 19B84 */
    session.action=0;
    closing=0;
    return 0;
}

/* 1A8B1 voice_hex_digit. */
static char voice_hex_digit(unsigned digit)
{
    digit&=15;
    return (char)(digit+'0'+(digit>9 ? 7 : 0));
}

/* 1A8BC format_voice_filename: "PX\PXhhhC .VOC" at 37DA for bank BL and
   recording AX. 37E2 is O unless the party is indoors at a location
   other than the palace hall; the suffix at 37E3 is the high nibble of
   AH with 47E0, as a letter, or a space. */
static void format_voice_filename(unsigned bank,unsigned id)
{
    if (!voice_file[0]) memcpy(voice_file,voice_name,sizeof voice_file);
    char *di=voice_file+1;                                    /* 1A8BC */
    di[0]=di[3]=(char)('A'+bank);                             /* 1A8C4 */
    di[4]=voice_hex_digit(id>>8);                             /* 1A8CD */
    di[5]=voice_hex_digit(id>>4);                             /* 1A8D3 */
    di[6]=voice_hex_digit(id);                                /* 1A8DB */
    char place='O';                                           /* 1A8E1 */
    if ((int8_t)world.contact_mode<=0 && world.mode==0x80 && world.room!=1)
        place='I';                                            /* 1A8F8 */
    di[7]=place;
    unsigned suffix=((id>>12)&15)|session.phrase_mode;        /* 1A8FD */
    di[8]=suffix ? (char)('A'+suffix) : ' ';                  /* 1A903 */
}

/* Port: DOS drops the padding of the 8.3 name 37DA opens. */
static uint8_t *read_voice_file(size_t *length)
{
    char path[sizeof voice_file];
    size_t n=0;
    for (const char *s=voice_file; *s; ++s)
        if (*s!=' ') path[n++]=*s;
    path[n]=0;
    return archive_voice(path,length);
}

const char *dialogue_voice_name(void)
{
    return voice_file[0] ? voice_file : voice_name;
}

/* 1AB4F play_narrator_voice: the indoor PZ line AX, played as its VOC
   file past the 1Ah-byte header, with 0AB92h each tick. Returns whether
   the stream started. Port: the WinMM driver opens the PZ lines at
   22050 Hz. */
int narrator_voice(unsigned id)
{
    session.phrase_mode=0;                                   /* 1AB4F */
    format_voice_filename(25,id);                            /* 1AB54 */
    voice_file[8]='I';                                       /* 1AB5A */
    if (test_voice_active()) return 0;                       /* 1AB5F */
    if (!mixer_has_voice()) return 0;                        /* 1AB64 */
    stop_digital_output();                                   /* 1AB6D */
    size_t n=0;
    uint8_t *voc=read_voice_file(&n);
    int opened=open_voice_stream(voc,n,22050);               /* 1AB70 */
    free(voc);
    if (!opened) return 0;
    speech_state.block[0].offset+=0x1a;                      /* 1AB75 */
    speech_state.voc=1;
    refill_voice_buffer();                                   /* 1AB7A */
    add_timed_callback(1,0xab92,update_special_voice);       /* 1AB80 */
    speech_driver()->play(&speech_state.block[0]);           /* 1AB86 */
    return 1;
}

/* 1AB45 play_special_voice. */
int special_voice(unsigned id)
{
    if (!mixer_has_voice()) return 0;                        /* 1AB45 */
    lower_music_for_speech();                                /* 1AB4B */
    return narrator_voice(id);
}

/* 1A83F open_dialogue_voice: open 37DA as the 3821 stream. A type 5
   block after the 1Ah-byte header holds the mouth cues, which DC26h
   points into past its two-byte prefix; the first block then starts at
   the sound block, and 1A9B9 queues the second. */
static int open_dialogue_voice(void)
{
    line_voice.cue=0;                                         /* 1A83F */
    if (!mixer_has_voice()) return 0;                         /* 1A845 */
    stop_digital_output();                                    /* 1A84A */
    size_t n=0;
    uint8_t *voc=read_voice_file(&n);
    int opened=open_voice_stream(voc,n,22050);                /* 1A84D */
    free(voc);
    if (!opened) return 0;                                    /* 1A851 */
    VoiceBlock *block=&speech_state.block[0];
    const uint8_t *buffer=speech_state.buffer;
    unsigned di=block->offset+0x1a;                           /* 1A853 */
    if (di+3<VOICE_BUFFER && buffer[di]==5) {                 /* 1A85A */
        unsigned cx=buffer[di+1]|buffer[di+2]<<8;             /* 1A860 */
        di+=4;                                                /* 1A864 */
        line_voice.cue=(uint16_t)(di+2);                      /* 1A86C */
        di+=cx;                                               /* 1A86F */
    }
    if (di>block->length) di=block->length;
    block->offset=(uint16_t)di;                               /* 1A871 */
    block->length=(uint16_t)(block->length-di);               /* 1A875 */
    speech_state.voc=1;
    refill_voice_buffer();                                    /* 1A879 */
    return 1;
}

/* 1A6CC prepare_actor_voice. Speaker FFFFh is the obituary: the face in
   22A6h says recording FFFh, whose high nibble 1A6D4 flips each time.
   Otherwise every Fremen, chief and report speaks from the PO bank: the
   speaker in BX is clamped to 0Eh before the file name is formed,
   whatever the troop. Lines whose low voice byte is 2Ch or 2Dh in that
   bank are the captive's (group 122 phrases FEh and FFh, spoken only for
   tasks 21h, 25h and 26h). 1A722 stores 0Ch in 47C4h, which stays until
   the next speaker is selected; the file is still a PO one. The voice
   is relative to the bank already (current_speaker). 1A745 tries the
   other environment when a recording is missing. */
static uint8_t obituary_voice_high=0x0f;  /* CS:1A6D3, the immediate's high byte */
static int prepare_actor_voice(unsigned speaker,unsigned ax,unsigned face)
{
    if (speaker==0xffff) {                                    /* 1A6CC */
        unsigned id=0xff|obituary_voice_high<<8;              /* 1A6D1 */
        obituary_voice_high^=0x10;                            /* 1A6D4 */
        format_voice_filename(face,id);                       /* 1A6DA..1A6DE */
        stop_dialogue_voice();                                /* 1A6E1 */
    } else {
        unsigned bank=(speaker&255)<14 ? speaker&255 : 14;    /* 1A6E7 */
        ax&=0xf3ff;                                           /* 1A6EE */
        if (session.shared_voice)                             /* 1A6F1 */
            ax=ax-dialogue_narrator_voice_base()+0x3e7;       /* 1A6F8 */
        else if (!ui.opening)                                 /* 1A701 */
            ax-=dialogue_voice_base(bank);                    /* 1A70A */
        ax&=0xffff;
        if (bank==14 && (ax&0xfe)==0x2c)                      /* 1A710 */
            session.speaker=(uint16_t)(speaker=(speaker&0xff00)|0x0c); /* 1A722 */
        format_voice_filename(bank,ax);                       /* 1A727 */
        stop_dialogue_voice();                                /* 1A72A */
        unsigned row=resolve_actor_appearance(speaker,speaker_record(speaker)); /* 1A72E */
        line_voice.mouth_row=(uint16_t)(row*8+0x27fa);        /* 1A73C */
    }
    line_voice.last_cue=NO_CUE;                               /* 1A740 */
    if (!open_dialogue_voice()) {                             /* 1A745 */
        voice_file[8]^=6;                                     /* 1A74A */
        if (!open_dialogue_voice()) return 0;                 /* 1A74F */
    }
    lower_music_for_speech();                                 /* 1A754 */
    show_emphasized_talk_command();                           /* 1A757 */
    return 1;
}

/* 1A553 play_voice_test's 1A8BC and 1A83F: line 4 of speaker 5. */
void open_voice_test_line(void)
{
    format_voice_filename(5,4);                               /* 1A558 */
    open_dialogue_voice();                                    /* 1A561 */
}

/* Port: 1A87E's model device. The host mixer consumes exactly 22050
   samples per second; the first 200 Hz interrupt at or after the final
   sample is the completion tick. */
uint16_t freq_ticks(const uint8_t *freq,size_t length)
{
    if (!freq || length<sizeof(VocHeader)+sizeof(VocSound)) return 0;
    const VocSound *sound=(const VocSound *)(freq+sizeof(VocHeader));
    size_t block=block_length(&sound->block);
    if (!is_sound_block(sound) || block<=2 ||
        block>length-sizeof(VocHeader)-sizeof(VocBlock)) return 0;
    uint64_t samples=block-2;
    return (uint16_t)((samples*200+22049)/22050);
}

/* Port: 1E7C2 measures the step once (1A87E). A reload of the DOS tables
   restores 0007:FFFF, in which case the first line reinstalls the
   measured step, or the model's without a voice device at 1E7C2. */
void portrait_calibrate_speech_ticks(void)
{
    static uint32_t step;
    if (!step) step=calibrated_speech_step();
    if (!step) {
        size_t length=0;
        uint8_t *freq=archive_load("FREQ.HSQ",&length);
        step=(uint32_t)freq_ticks(freq,length)*0x800;
        free(freq);
        if (!step) return;
    }
    ui.cue_ticks=(uint16_t)(step>>16);                    /* 2882 */
    ui.cue_fraction=(uint16_t)step;                      /* 2884 */
}

static void begin_dialogue_voice(void);

/* 1A789 finish_or_chain_voice. A place name in DC30h is prepared for
   speaker 0Eh (1A79C), so 1A6CC resolves the mouth row and 47D0h for
   4756h, and turns 2Ch and 2Dh into 0Ch; 1A75C then reloads the sheet
   from 47C4h and starts its cues. */
static void finish_or_chain_voice(void)
{
    unsigned next=line_voice.place;                           /* 1A789 */
    line_voice.place=0;
    stop_dialogue_voice();                                    /* 1A790, 1A795 */
    if (!next) return;
    if (prepare_actor_voice(14,next+dialogue_voice_base(14),0)) /* 1A798..1A79E, D810h */
        begin_dialogue_voice();                               /* 1A7A2 */
}

/* 1A7C2 update_dialogue_voice, period 0. DC2Ch:DC2Eh is the tick the
   shape on screen began; each cue lasts 2882h:2884h ticks. When CE7Ah
   has passed the next boundary, the cues are read until the one now due,
   and only that one is drawn. */
void update_dialogue_voice(void)
{
    if (!test_voice_active()) return;                         /* 1A7C2 */
    if (!line_voice.cue) {
        /* 1A7CE */
        if (!voice_block_playing()) finish_or_chain_voice();  /* 1A7D1 */
        else refill_voice_buffer();                           /* 1A811 */
        return;
    }
    /* 1A7D5 */
    uint16_t dx=(uint16_t)runtime.ticks, di=0, bx=line_voice.start, bp=line_voice.fraction;
    uint16_t cx=ui.cue_ticks, si=ui.cue_fraction;
    uint32_t sum=(uint32_t)bp+si;
    bp=(uint16_t)sum;
    bx=(uint16_t)(bx+cx+(sum>>16));
    dx=(uint16_t)(dx-bx);
    if (dx&0x8000) {
        refill_voice_buffer();                                /* 1A811 */
        return;
    }
    for (;;) {
        /* 1A7F3 */
        unsigned cue=next_mouth_cue();
        if (cue==NO_CUE) {
            finish_or_chain_voice();                          /* 1A789 */
            return;
        }
        /* 1A7FA */
        uint32_t borrow=(uint32_t)cx+(di<si);
        di=(uint16_t)(di-si);
        if (dx<borrow) {
            /* 1A806 */
            line_voice.start=bx;
            line_voice.fraction=bp;
            apply_mouth_cue(cue);
            refill_voice_buffer();                            /* 1A811 */
            return;
        }
        dx=(uint16_t)(dx-borrow);
        sum=(uint32_t)bp+si;
        bp=(uint16_t)sum;
        bx=(uint16_t)(bx+cx+(sum>>16));
    }
}

/* 1A75C. 19197 reloads the speaker's sheet, 1DA25 adds 1A7C2, 1A770
   plays the 3811 block, and 1A774 starts the clock at CE7Ah. 1A780
   draws the first cue at once. */
static void begin_dialogue_voice(void)
{
    reload_speaker_sheet();                                   /* 1A75C */
    add_timed_callback(0,TIMED_DIALOGUE_VOICE,update_dialogue_voice); /* 1A765 */
    line_voice.started=1;                                     /* 1A768 */
    speech_driver()->play(&speech_state.block[0]);            /* 1A770 */
    if (!ui.cue_ticks || (ui.cue_ticks==7 && ui.cue_fraction==0xffff))
        portrait_calibrate_speech_ticks();
    line_voice.start=(uint16_t)runtime.ticks;                 /* 1A774 */
    line_voice.fraction=0x8000;                               /* 1A77A */
    unsigned cue=next_mouth_cue();                            /* 1A780 */
    if (cue!=NO_CUE) apply_mouth_cue(cue);                    /* 1A786 */
}

/* 1B1F5. Suppress other digital effects until 1B233 clears DC2B. */
void begin_film_voice(void)
{
    line_voice.started=1;
}

/* 1ABC6. A timeout clears only DC2B. The device can still drain. */
void clear_voice_active(void)
{
    line_voice.started=0;
}

/* 1ABCC test_voice_active checks DC2B, including the interval before
   the device starts playing and the last cue before 1A789. */
int test_voice_active(void)
{
    return line_voice.started!=0;
}

/* Whether 1A7C2 has drawn since the screen last presented it. */
int portrait_voice_drawn(void)
{
    int drawn=voice_drawn;
    voice_drawn=0;
    return drawn;
}

/* 1A28E stores the place name in DC30h for a speaker of 0Eh or above;
   1A789 opens it after the line. */
int portrait_queue_place(unsigned voice)
{
    if (session.speaker<14) return 0;                         /* 1A28E */
    line_voice.place=(uint16_t)voice;                         /* 1A296 */
    return 1;
}

/* 19EFD passes 47C4h as the speaker and 4780h, the phrase with its
   section in the high nibble, from which 1A6CC subtracts the speaker's
   bank base. Callers give the voice relative to the bank of the actor
   they spoke for (dialogue.c), or to the narrator's for a shared line;
   with 227Dh set the phrase itself is the voice. */
static unsigned current_speaker(unsigned actor)
{
    return session.speaker>=17 ? actor : session.speaker;
}

static unsigned shared_phrase_word(unsigned actor,unsigned voice,unsigned section,unsigned shared)
{
    unsigned phrase=voice;
    if (shared) phrase=voice+dialogue_narrator_voice_base()-0x3e7;
    else if (!ui.opening) phrase=voice+dialogue_voice_base(actor);
    return (phrase&0xfff)|(section&15)<<12;
}

static unsigned dialogue_phrase_word(unsigned actor,unsigned voice,unsigned section)
{
    return shared_phrase_word(actor,voice,section,session.shared_voice);
}

/* 19EFD start_dialogue_voice. 1A6CC stops the previous line before it
   opens this one. With 47C4h below 10h, 19F1C picks a fresh idle strip
   on the face, leaving the background and the actor's pose in place;
   then 1A75C starts the cues. */
static int start_dialogue_voice(unsigned speaker, unsigned ax, unsigned face)
{
    session.replay_shared_voice=session.shared_voice;         /* 19EFD */
    if (!prepare_actor_voice(speaker,ax,face)) return 0;      /* 19F09 */
    if (session.speaker<16) begin_voiced_blink_strip();       /* 19F0E, 19F1C */
    begin_dialogue_voice();                                   /* 19F19 */
    return 1;
}

/* The screens restart their clock with the line, and the body's with it. */
int portrait_start_voice(unsigned actor,unsigned voice,unsigned section,unsigned place_voice)
{
    if (!sheet || !voice || actor>=17) return 0;
    unsigned speaker=current_speaker(actor);
    timer_tick=tick=0;
    if (!start_dialogue_voice(speaker,dialogue_phrase_word(actor,voice,section),0)) return 0;
    if (place_voice) portrait_queue_place(place_voice);
    return sheet && next_frame<size;
}

/* 19EF1 replay_dialogue_voice: AL is 47DCh for 19EFD, cleared after.
   Shared lines already carry the 1A6F8 voice number calculated from
   D814 in dialogue_shared. Replay must preserve that bank mode. */
static int replay_dialogue_voice(unsigned shared,unsigned speaker,unsigned ax,unsigned face)
{
    session.shared_voice=(uint8_t)shared;                     /* 19EF1 */
    int result=start_dialogue_voice(speaker,ax,face);         /* 19EF4 */
    session.shared_voice=0;                                   /* 19EF7 */
    return result;
}

/* 19ED5. A replay can interrupt a raised panel. Queue its gesture
   again after alignment, before the new voice selects a blink strip. */
int portrait_repeat(unsigned actor,unsigned voice,unsigned section,unsigned place_voice,uint8_t *page)
{
    if (!sheet || !voice || !page) return 0;
    if (actor<16) {
        if (!portrait_align(page)) return 0;
        if ((session.action&255)==129) session.action&=0xff7f;
    }
    reset_portrait_idle_timer();   /* 19EEB */
    idle_strip=-1;
    if (!sheet || actor>=17) return 0;
    unsigned speaker=current_speaker(actor);
    timer_tick=tick=0;
    /* 19EEE. The port forms the 4780h word 19EFD replays. */
    unsigned shared=session.replay_shared_voice;
    if (!replay_dialogue_voice(shared,speaker,shared_phrase_word(actor,voice,section,shared),0))
        return 0;
    if (place_voice) portrait_queue_place(place_voice);
    return sheet && next_frame<size;
}

/* 17AC1 and 19D94 translate the face by 1BF0h less the crop at 46D2h
   into the inset. The report page already includes each sheet origin.
   An ordinary troop face still uses a layer relative to its origin. */
void portrait_crop(uint8_t *dst,int x,int y,const unsigned *old_palette,unsigned *pal)
{
    if (!sheet) return;
    for (int j=0;j<59;++j)
        for (int i=0;i<59;++i) {
            int u=x+i, v=y+j;
            if (!report_inset) { u-=origin_left; v-=origin_top; }
            if (u<0 || u>=320 || v<0 || v>=152) continue;
            unsigned char c=(report_inset ? report_page : layer)[v*320+u];
            if (c) {
                dst[j*320+i]=c;
                pal[c]=old_palette[c];
            }
        }
}

/* 10E1F 19EFD with 47C4h FFFFh, the face in 22A6h. The narrator is
   static even when the recording contains mouth cues. */
int portrait_obituary_voice(unsigned actor)
{
    portrait_close();
    if (actor>=17) return 0;
    session.speaker=0xffff;
    return start_dialogue_voice(0xffff,0,actor);
}

/* 10DE8 fills the bordered panel 2254h (17B1B). */
int portrait_obituary_frame(uint8_t *page)
{
    PanelBounds box=obituary_frame;
    if (box.right>320 || box.bottom>200 || box.left>=box.right || box.top>=box.bottom)
        return 0;
    for (int y=box.top;y<box.bottom;++y) {
        uint8_t *row=page+320*y;
        memset(row+box.left,y==box.top || y==box.bottom-1 ?
               obituary_border : obituary_fill,box.right-box.left);
        row[box.left]=row[box.right-1]=obituary_border;
    }
    return 1;
}

/* 10DFA..10E1B. The last two pictures before the animation descriptor
   form a small inset in the panel, one pixel in. Neither the idle
   strips nor blinks are run. */
int portrait_obituary(unsigned actor,uint8_t *page,unsigned *palette)
{
    PanelBounds box=obituary_frame;
    if (actor>=17) return 0;
    size_t length;
    uint8_t *data=archive_load(resource_name(actor+2),&length);
    if (!data) return 0;
    unsigned table=length>=sizeof(SheetHeader) ? ((const SheetHeader *)data)->table : 0;
    int first=table && table+2<=length ? (int)((const OffsetTable *)(data+table))->length/2-3 : -1;
    int x=box.left+1, y=box.top+1;
    int ok=first>=0 && sprite_draw(data,length,first,page,palette,x,y) &&
                       sprite_draw(data,length,first+1,page,palette,x,y);
    free(data);
    return ok;
}

/* 1811B start_dialogue_voice for the march prompt. 180DF has added
   10Ah to the phrase, so the voice is the PO one for any chief. 19EFD
   runs in full whether or not a report inset is open: 19197 loads the
   sheet for 47C4h and 1A7C2 moves its lips, on the inset or, with no
   face on screen, only in the buffer. */
int portrait_march_voice(unsigned id)
{
    return start_dialogue_voice(current_speaker(15),dialogue_phrase_word(15,id,0),0);
}

/* 19123. Returns the sheet number kept at 22A6h and stores the
   appearance plus one at 47D0h (19173), or zero for a fixed face. */
static unsigned resolve_actor_appearance(unsigned actor, unsigned troop)
{
    appearance=0;
    if (actor>=17) {
        /* 1917A. Paul ages with the clock and tans in the desert. */
        unsigned age=(world.ticks>>6)&255;
        appearance=2*(age>8 ? 8 : age)+(world.desert_exposure>=16)+1;
        return 0x2d;                                   /* 19193 */
    }
    if (actor<13) return actor;
    /* 19143 bypasses both chief lookups at stage C8h. */
    if (actor>=15 && world.stage==200) return actor;
    if (actor==13) {
        /* 1912F. The merchant follows the site's region at 114Eh. */
        const Site *site=site_at(world.location);
        unsigned variant=site ? site->region/2u : 0;
        if (variant>5) variant=0;
        appearance=variant+1;
        return 13;
    }
    /* 1913B. The troop number survives recruitment and changes of job.
       FRM1 has 15 faces, FRM2 and FRM3 have 17 each. A face opened
       without a troop shows its family's first appearance. */
    if (!troop) {
        appearance=1;
        return actor;
    }
    unsigned family=troop%3;
    appearance=(troop/3)%(family ? 17 : 15)+1;
    return 14+family;
}

/* 198AF erase_caption_and_portrait. Leave the conversation menu up. */
void erase_caption_and_portrait(uint8_t *page)
{
    erase_previous_phrase(page);
    erase_current_portrait();
    present_erase(page);
}

/* 198B2 erase_current_portrait. Only a face that 1992A or 199FA has
   put on screen (47C8h) is erased: its rectangle 1BF0h is restored from
   the backdrop and 19B8B stops the animation and the voice. The report
   inset stays where it is. The sheet itself stays in DOS's cache.
   198B7: nothing is erased while 10F35's pair (47C3h) is up. */
void erase_current_portrait(void)
{
    if (session.mirror_portraits) return;             /* 198B7 */
    previous.count=0;
    flags&=0x3f;
    uint16_t frame=session.portrait_frame;
    session.portrait_frame=0;
    if (!frame) return;                               /* 198C9 */
    ui.portrait.flags=0;
    ui.viewport.flags=0;
    erase_left=left+shift_x;
    erase_top=top+shift_y;
    erase_width=width;
    erase_height=height;
    erase_pending=1;
    memset(layer,0,sizeof layer);
    stop_portrait_animation();
}

/* 19858, the close-up exit of 197CF close_conversation: 4540, 479E,
   the 47D1 bits C0h, 47C8 and the 47A4 close-up bit, then 19B8B. */
void leave_portrait_closeup(void)
{
    previous.count=0;                                 /* 1985A */
    session.phrase_shown=0;                           /* 1985D */
    flags&=0x3f;                                      /* 19860 */
    session.portrait_frame=0;                         /* 19865 */
    session.room_flags&=0x7f;                         /* 19868 */
    stop_portrait_animation();                        /* 1986D */
}

/* 19B8B as 19840 calls it in an attack. */
void portrait_stop_animation(void)
{
    stop_portrait_animation();
}

/* 1920F. AX is the sheet number, including 2Dh for Paul. */
static uint8_t *select_portrait_sheet(unsigned id,size_t *length)
{
    return archive_load(resource_name(id+2),length);
}

/* 191A0. Select the speaker's sheet and copy its animation header. */
static int load_portrait_animation(unsigned actor, unsigned troop)
{
    /* 191A6. The Harkonnen captain has a second set of strips once
       10A7h bit 10h is set. */
    sequence_base=actor==12 && (world.actors[12].flags&16) ? 5 : 0;
    unsigned resolved=resolve_actor_appearance(actor,troop);
    /* 191BF. A sheet still held is only selected again. */
    if (resolved==loaded_sheet) return sheet!=NULL;
    int kept=sheet && !session.portrait_frame;
    erase_current_portrait();
    /* Port: release the old allocation only when replacing the sheet. */
    free(sheet);
    loaded_sheet=resolved;
    ui.portrait_id=(uint16_t)resolved;
    /* 1920F */
    sheet=select_portrait_sheet(resolved,&size);
    if (!sheet || size<sizeof(SheetHeader)) return 0;
    /* 191CE */
    /* 191CE reads 22A8h+AX; Paul's 2Dh lands on 22D5h, byte 0Ch of the
       22C9h table (62h), which nothing writes. */
    ui.balloon_layouts[0]=ui.balloon_layouts[4]=ui.balloon_layouts[8]=
        resolved==0x2d ? 0x62 : balloon_left[resolved];
    /* 191E0. The last sprite holds the animation header. */
    size_t table=((const SheetHeader *)sheet)->table;
    if (table+2>size) return 0;
    const OffsetTable *sprites=table_at(table);
    if (sprites->length<2 || sprites->length>size-table) return 0;
    size_t header=table+sprites->offset[sprites->length/2-1];
    if (header+sizeof(AnimationHeader)+2>size) return 0;
    const AnimationHeader *anim=(const AnimationHeader *)(sheet+header);
    /* 191EC: the rectangle goes to the portrait item 1BF0. */
    ui.portrait.bounds=(PanelBounds){anim->left,anim->top,anim->right,anim->bottom};
    left=anim->left;
    top=anim->top;
    width=(int)anim->right-left;
    height=(int)anim->bottom-top;
    if (width<=0 || height<=0 || left+width>320 || top+height>152) return 0;
    shift_x=shift_y=0;
    if (!kept) {
        origin_left=left;
        origin_top=top;
    }
    /* 191F3 */
    parts=header+sizeof *anim;
    /* 191FC */
    sequences=header+offsetof(AnimationHeader,sequences)+anim->sequences;
    if (parts+table_at(parts)->length>size || sequences+12>size) return 0;
    /* 19200 */
    const OffsetTable *list=table_at(sequences);
    if (list->length<2 || list->length>size-sequences) return 0;
    mouth=sequences+list->offset[list->length/2-1];
    return mouth<=size;
}

/* The troop record 19123 reads for a speaker: 4756h for 0Eh, 4758h
   indexed by 476Ch for 0Fh. The face on screen was opened for its own
   troop, which the store before its presentation had put there. */
static unsigned speaker_record(unsigned speaker)
{
    if (speaker==face_speaker) return face_troop;
    const Troop *unit=NULL;
    if (speaker==14) unit=troop_at(session.fremen);
    else if (speaker==15 && session.chief_slot<8) unit=troop_at(session.chiefs[session.chief_slot]);
    return unit ? unit->id : 0;
}

/* 19197 reload_speaker_sheet. Nothing while 47C4h is FFFFh. */
static void reload_speaker_sheet(void)
{
    unsigned speaker=session.speaker;
    if (speaker==0xffff) return;
    load_portrait_animation(speaker,speaker_record(speaker));
}

/* 1A276 adds 4*(47D0h-1)+2 to the strip in 47E2h before 1A284 and
   1A288 store the state and row, which portrait_action has already
   chosen. Only the merchant's sheet has the six raise and lower pairs.
   For the debt row DOS also keeps the 10h base, which selects the
   lowering strip of the next merchant and then expands its FFh
   terminator as a part. Use the price row's strip for both. */
static void offset_gesture_strip(void)
{
    if (loaded_sheet==13 && (session.action&255)==1)
        session.action=(uint16_t)(((0x0a+4*(appearance-1)+2)<<8)|1);
}

/* 17AD9 reads the very first frame of the appearance's sequence.
   The report skips the ordinary idle-strip selection at 1994F. */
static void select_report_frame(void)
{
    flags=0xc0;
    remaining=0;
    next_frame=sequence_at(appearance ? appearance-1 : 0);
    enabled=(int8_t)world.contact_mode<=0 &&
            !(actor_id==4 && world.stage>=21 && world.stage<32);
}

/* The part of 191A0 the opened face shares: the speaker stores, the
   sheet and the state 1978E starts from. */
static unsigned face_actor;

static int load_face(unsigned actor, unsigned troop, int report)
{
    portrait_close();
    /* 10960 stores 2Dh for Paul in 47C4h; 1917A resolves it. */
    if (actor>=18 && actor!=0x2d) return 0;
    /* Every face DOS presents follows a store to 47C4h, with 4756h or
       4758h for a troop. A Fremen face keeps a chief speaker. */
    if (!troop || (session.speaker!=14 && session.speaker!=15))
        session.speaker=(uint16_t)actor;
    face_speaker=session.speaker;
    face_troop=troop;
    face_actor=actor;
    if (!load_portrait_animation(actor,troop)) return 0;
    actor_id=(int)loaded_sheet;
    for (unsigned i=0;i<5;++i) digit_parts[i]=i;
    portrait_protect(0,0,0,0);
    offset_gesture_strip();
    report_inset=report;
    timer_tick=tick=0;
    closing=0;
    return 1;
}

/* 19BAC draws the first pose of the strip the caller started, then
   19EFD starts the voice once the face is on screen. */
static int show_face(int report, unsigned voice, unsigned section, unsigned char *page, unsigned *palette)
{
    if (next_frame>=size || sheet[next_frame]==SEQUENCE_END) return 0;
    size_t first=next_frame;
    previous.count=0;
    if (report) {
        if (!draw_translated_portrait_frame(&next_frame,palette)) return 0;
    } else if (!draw_frame(palette)) return 0;
    next_frame=first;
    if (report) {
        for (unsigned i=0;i<320*152;++i)
            if (report_page[i]) page[i]=report_page[i];
    } else {
        restore_face_rectangle(page);
        compose(page);
    }
    voice_page=page; /* 19DE3 presents room lips; the inset defers to its panel */
    /* A line that does not open leaves the face silent. */
    if (voice && face_actor<17 && !portrait_start_voice(face_actor,voice,section,0) &&
        test_voice_active()) return 0;
    if (!sheet) return 0;
    /* The caller presents the opened page, lips included. */
    if (!report) voice_drawn=0;
    return portrait_step(0,page,palette)>=0;
}

static int open_face(unsigned actor, unsigned troop, int room, unsigned voice, unsigned section, int report, unsigned char *page, unsigned *palette)
{
    if (!load_face(actor,troop,report)) goto fail;
    if (report) select_report_frame();
    else start_portrait_sequence();
    if (next_frame>=size || sheet[next_frame]==SEQUENCE_END) goto fail;
    if (room>=0 && !room_draw(room,-1,page,palette)) goto fail;
    save_backdrop_rectangle(page,(PanelBounds){0,0,320,152});
    if (show_face(report,voice,section,page,palette)) return 1;
fail:
    portrait_close();
    return 0;
}

/* 19FF3 191A0 for a dialogue line: the sheet of the speaker (a troop's
   face for 0Eh and 0Fh) is loaded but not drawn, since 188AF draws the
   phrase before 1A0AA presents the face. The backdrop holds the view
   13AF9 left. Port: the layer is emptied for the phrase's compose. */
int portrait_load(int actor, unsigned troop, const unsigned char *page, unsigned *palette)
{
    if ((troop && troop>67) || !load_face((unsigned)actor,troop,0) ||
        !vga_load_palette(sheet+2,sheet+((const SheetHeader *)sheet)->table,palette)) { /* 191CB 1920F 1C13E */
        portrait_close();
        return 0;
    }
    memset(layer,0,sizeof layer);
    save_backdrop_rectangle(page,(PanelBounds){0,0,320,152});
    return 1;
}

/* 1978E present_actor_portrait after the phrase: 19908 starts the strip
   (47CE from the 478C words of 18E16), 19BAC draws the first pose over
   the drawn phrase, 197CB 1C4DD presents 1470 (0,0,320,152), whose
   1C517 repaints the panel animation, then 1A0D3 19EFD starts the
   voice. */
int portrait_present(unsigned voice, unsigned section, unsigned char *page, unsigned *palette)
{
    static const PanelBounds view={0,0,320,152};
    if (!sheet || report_inset) return 0;
    start_portrait_sequence();
    if (show_face(0,voice,section,page,palette) && present_screen_rectangle(page,page,&view)) return 1;
    portrait_close();
    return 0;
}

int portrait_open(int actor, int room, unsigned voice, unsigned section,
                  unsigned char *page, unsigned *palette)
{
    return open_face((unsigned)actor,0,room,voice,section,0,page,palette);
}

/* 19123 picks the face from the troop number. */
static int open_troop(unsigned id, unsigned voice, unsigned section,
                      int report, unsigned char *page, unsigned *palette)
{
    if (!id || id>67) return 0;
    return open_face(14,id,-1,voice,section,report,page,palette);
}

int portrait_troop(unsigned id, unsigned voice, unsigned section,
                   unsigned char *page, unsigned *palette)
{
    return open_troop(id,voice,section,0,page,palette);
}

/* 17A6A. A captured unit reports through the Harkonnen portrait while
   its site is contested or still an occupied fort. 17A82 and 17A96 put
   0Ch or 0Fh in 47C4h before the face is loaded. */
int portrait_report(unsigned id, unsigned char *page, unsigned *palette)
{
    if (!id || id>67) return 0;
    const Troop *unit=&world.troops[id-1];
    const Site *site=site_at(unit->location);
    if ((unit->task&0x20) && site &&
        ((site->flags&2) || (site->type>=40 && !(site->flags&8)))) {
        session.speaker=12;
        return open_face(12,0,-1,0,0,1,page,palette);
    }
    /* 17A96. The reporting troop becomes the first chief. */
    session.speaker=15;
    session.chiefs[0]=(uint16_t)troop_offset(unit);
    session.chief_slot=0;
    return open_troop(id,0,0,1,page,palette);
}

/* 17C37 start_dialogue_voice for the report. 17C2D next_telepathic_report
   (19719) has stored 0Fh in 47C4h after the face; the port's caller chose
   the line before 17A6A, which does not depend on it, and the store is
   made here in its DOS place. A captive's face then takes the sheet of
   the chief in 4758h on 19F1C, whose lips 19E75 draws over it. */
int portrait_report_voice(unsigned voice, unsigned section)
{
    if (!sheet || !report_inset) return 0;
    session.speaker=15;
    return portrait_start_voice(15,voice,section,0);
}

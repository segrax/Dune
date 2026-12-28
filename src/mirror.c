#include "mirror.h"
#include "archive.h"
#include "hud.h"
#include "init.h"
#include "sheet.h"
#include "sprite.h"
#include "state.h"
#include "timegame.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t length, parts, sequences, current, next;
    int x, y, remaining, blinking;
    unsigned pose;
} Reflection;

static Reflection paul, chani;
static uint8_t *mirror;
static size_t mirror_size;
static unsigned room_colours[256], tick;
static int paired;

void mirror_close(void)
{
    free(mirror);
    mirror = NULL;
    free(paul.data);
    free(chani.data);
    memset(&paul, 0, sizeof paul);
    memset(&chani, 0, sizeof chani);
}

/* 191A0. The last entry is an animation header. Its rectangle is in
   screen coordinates, with offsets for both part and sequence tables. */
static int load_reflection(Reflection *r, const char *name)
{
    uint8_t *d = r->data = archive_load(name, &r->length);
    if (!d || r->length < sizeof(SheetHeader)) return 0;
    size_t table = ((const SheetHeader *)d)->table;
    if (table+2 > r->length) return 0;
    const OffsetTable *sprites = (const OffsetTable *)(d+table);
    if (sprites->length < 2 || sprites->length > r->length-table) return 0;
    size_t header = table + sprites->offset[sprites->length/2-1];
    if (header+sizeof(AnimationHeader)+2 > r->length) return 0;
    const AnimationHeader *anim = (const AnimationHeader *)(d+header);
    r->x = anim->left;
    r->y = anim->top;
    r->parts = header+sizeof *anim;
    r->sequences = header+offsetof(AnimationHeader,sequences) + anim->sequences;
    return r->parts + ((const OffsetTable *)(d+r->parts))->length <= r->length &&
           r->sequences+2 <= r->length &&
           r->sequences + ((const OffsetTable *)(d+r->sequences))->length <= r->length;
}

/* 1996C. Paul starts at the midpoint of the selected appearance. */
static int seek(Reflection *r, unsigned sequence, unsigned skip)
{
    const uint8_t *d = r->data;
    const OffsetTable *sequences = (const OffsetTable *)(d+r->sequences);
    if (sequence >= sequences->length/2u) return 0;
    size_t start = r->sequences + sequences->offset[sequence];
    if (start >= r->length || d[start]==SEQUENCE_END) return 0;
    size_t i = start;
    while (skip--) {
        while (i < r->length && d[i]!=FRAME_END) ++i;
        if (++i >= r->length || d[i]==SEQUENCE_END) return 0;
    }
    r->next=i;
    return 1;
}

/* 199DA, 19A7B. The mirror has two independent animation cursors
   but shares the masked random stream. Chani advances before Paul. */
/* 199B2. Exchange the two records in word order. Use byte copies
   for native pointer fields, so no unaligned word accesses are required. */
static void exchange_words(void *a,void *b,size_t count)
{
    uint8_t *left=a,*right=b;
    for (;count;--count,left+=2,right+=2) {
        uint8_t temp[2];
        memcpy(temp,left,2);
        memcpy(left,right,2);
        memcpy(right,temp,2);
    }
}

/* 1998E. Native reflection records collect the saved frame, sheet,
   sequence and part state kept in the four DOS spans at 4C60. */
static void exchange_reflections(void)
{
    _Static_assert(sizeof(Reflection)%2==0,"word-sized reflection state");
    exchange_words(&paul,&chani,sizeof(Reflection)/2);
}

static int advance(Reflection *r,int forced)
{
    if (r->next>=r->length) return 0;
    if (!r->blinking && r->data[r->next]==SEQUENCE_END) {
        if (r->remaining<0) r->blinking=1;
        else if (!seek(r,forced ? r->pose : random_masked(6)/2,forced ? 32 : 0))
            return 0;
    }
    if (r->blinking && r->remaining<=0) {
        unsigned pick=random_masked(forced ? 0xf18 : 0xf38);
        if (pick>=256) return 1;
        if (!seek(r,forced ? r->pose : 4u+(world.stage>=200),pick)) return 0;
        r->remaining=8;
    }
    --r->remaining;
    r->current=r->next;
    while (r->next<r->length && r->data[r->next]!=FRAME_END) ++r->next;
    return ++r->next<r->length;
}

/* 19BEE. Part code 2 is the first table entry. Sprite IDs start at one.
   19BDA stops the dirty rectangle at row 98h, and 19D16 draws each part
   through DNVGA 38CDh clipped to it. */
static int draw_reflection(const Reflection *r, int x, int y,
                           uint8_t *screen, unsigned *palette)
{
    const uint8_t *d = r->data;
    const OffsetTable *parts = (const OffsetTable *)(d+r->parts);
    size_t i=r->current;
    while (i < r->length) {
        unsigned part = d[i++];
        if (part==FRAME_END) return 1;
        if (part == FRAME_WIDE) {
            if (i == r->length) return 0;
            part = 256 + d[i++];
        }
        if (part-FIRST_PART >= parts->length/2u) return 0;
        size_t p = r->parts + parts->offset[part-FIRST_PART];
        for (;;) {
            if (p >= r->length) return 0;
            const PartSprite *sprite = (const PartSprite *)(d+p);
            if (!sprite->sprite) break;
            if (p+sizeof *sprite > r->length ||
                !sprite_draw_clipped(d,r->length,sprite->sprite-1,screen,palette,
                                     x+r->x+sprite->x,y+r->y+sprite->y,0,0,320,0x98)) return 0;
            p += sizeof *sprite;
        }
    }
    return 0;
}

static unsigned paul_pose(void)
{
    unsigned age = (game_time() >> 6) & 255;
    if (age > 8) age = 8;
    return age*2 + (world.desert_exposure >= 16);
}

static int begin_portraits(unsigned pose,int together)
{
    if (!load_reflection(&paul,"PAUL.HSQ") ||
        !load_reflection(&chani,"CHAN.HSQ")) {
        mirror_close();
        return 0;
    }
    tick=0;
    paired=together;
    paul.pose=pose;
    paul.remaining=4;
    if ((paired && !seek(&chani,random_masked(6)/2,0)) || !seek(&paul,pose,32)) {
        mirror_close();
        return 0;
    }
    /* 10F35: 198B2 leaves the pair alone until 19B8B or 10EBB. */
    if (paired) ++session.mirror_portraits;
    /* 197AC presents the first frame without consuming it. */
    chani.current=chani.next;
    paul.current=paul.next;
    return 1;
}

static int advance_portraits(unsigned target)
{
    while (tick<target) {
        if (paired) {
            exchange_reflections(); /* 199C5 */
            int ok=advance(&paul,0);
            exchange_reflections(); /* 199D1, Paul active again */
            if (!ok) return 0;
        }
        if (!advance(&paul,1)) return 0;
        ++tick;
    }
    return 1;
}

static int draw_portraits(uint8_t *screen,unsigned *palette)
{
    return (!paired || draw_reflection(&chani,0,15,screen,palette)) &&
           draw_reflection(&paul,paired ? 45 : 0,0,screen,palette);
}

/* 10F13 is shared by the mirror, the scripted room and the ending.
   Outside the mirror both actors appear over the caller's background. */
static uint8_t scene_backdrop[320*152];

int portrait_pair_begin(uint8_t *screen,unsigned *palette)
{
    mirror_close();
    memcpy(scene_backdrop,screen,sizeof scene_backdrop);
    return begin_portraits(paul_pose(),1) && draw_portraits(screen,palette);
}

int portrait_pair_step(uint8_t *screen,unsigned *palette,unsigned elapsed_ms)
{
    unsigned target=elapsed_ms/80;
    if (target==tick) return 1;
    if (!advance_portraits(target)) return 0;
    memcpy(screen,scene_backdrop,sizeof scene_backdrop);
    return draw_portraits(screen,palette);
}

int mirror_draw(uint8_t *screen, unsigned *palette, unsigned elapsed_ms)
{
    if (!screen || !palette) return 0;
    unsigned pose=paul_pose();
    int together = (world.followers & 128) != 0;
    unsigned target=elapsed_ms/80;
    if (mirror && (together!=paired || pose!=paul.pose || target<tick))
        mirror_close();
    if (!mirror) {
        mirror = archive_load("MIRROR.HSQ",&mirror_size);
        if (!mirror) {
            mirror_close();
            return 0;
        }
        /* The mirror keeps the palette of palace room nine. */
        size_t size;
        uint8_t *por = archive_load("POR.HSQ",&size);
        int ok = por && sprite_draw(por,size,0,screen,palette,0,0);
        free(por);
        if (!ok) {
            mirror_close();
            return 0;
        }
        memcpy(room_colours,palette,sizeof room_colours);
        if (!begin_portraits(pose,together)) return 0;
    }
    if (!advance_portraits(target)) return 0;
    memset(screen,0,64000);
    memcpy(palette,room_colours,sizeof room_colours);
    /* 10ED0 and 10F08 sandwich the two reflections between layers. */
    if (!sprite_draw(mirror,mirror_size,0,screen,palette,0,0) ||
        !sprite_draw(mirror,mirror_size,1,screen,palette,0,0))
        return 0;
    if (paired) memcpy(scene_backdrop,screen,sizeof scene_backdrop); /* 10F13 */
    if (!draw_portraits(screen,palette) ||
        !sprite_draw(mirror,mirror_size,2,screen,palette,0,0) ||
        !hud_draw(screen,palette,0,9) ||   /* 10EEE draw_panel_animation */
        !hud_blank_panel(screen,palette))  /* 10EF1 set_direction_panel(1D1E) */
        return 0;
    /* 1C1BA skips the one-colour transparency key at register zero. */
    palette[0] = 0;
    return 1;
}

#include "harvester.h"
#include "archive.h"
#include "sprite.h"
#include "state.h"
#include "dispatch.h"
#include "game.h"
#include "timegame.h"
#include "panel.h"
#include <stdlib.h>
#include <string.h>

static struct {
    uint8_t *sheet, *backdrop;
    size_t size, groups, sequence, next;
    int x, y, width, height;
    unsigned frames, remainder;
} harvester;

static int word(size_t pos)
{
    const uint8_t *p=harvester.sheet+pos;
    return p[0] | (p[1]<<8);
}

/* 14D00. Stop the callback before replacing its background. */
void harvester_close(void)
{
    remove_timed_callback(TIMED_HARVESTER);
    free(harvester.sheet);
    free(harvester.backdrop);
    memset(&harvester,0,sizeof harvester);
}

/* 14C45. Each group contains (one-based sprite, x, y) triples. */
static int draw_group(uint8_t *screen,unsigned *pal,unsigned group)
{
    size_t slot=harvester.groups+2*(group-2);
    if (slot+2>harvester.size) return 0;
    size_t pos=harvester.groups+word(slot);
    while (pos<harvester.size) {
        unsigned sprite=harvester.sheet[pos++];
        if (!sprite) return 1;
        if (pos+2>harvester.size) return 0;
        int x=harvester.x+harvester.sheet[pos++];
        int y=harvester.y+harvester.sheet[pos++];
        if (!sprite_draw_clipped(harvester.sheet,harvester.size,sprite-1,screen,pal,x,y,
                harvester.x,harvester.y,harvester.x+harvester.width,harvester.y+harvester.height))
            return 0;
    }
    return 0;
}

/* 14BDF. A zero terminates each frame, FF ends the sequence. */
static int frame(uint8_t *screen,unsigned *pal,size_t *pos)
{
    while (*pos<harvester.size) {
        unsigned group=harvester.sheet[(*pos)++];
        if (!group) return 1;
        if (group==1) {
            if (*pos>=harvester.size) return 0;
            group=256+harvester.sheet[(*pos)++];
        }
        if (screen && !draw_group(screen,pal,group)) return 0;
    }
    return 0;
}

/* 14D57, 14C92. The last entry in the MOIS sprite table describes
   the clip rectangle, group directory and two animation sequences. */
static int prepare(uint8_t *screen,unsigned *pal,unsigned distance,int active)
{
    harvester.sheet=archive_load(resource_name(0x31),&harvester.size);
    if (!harvester.sheet || harvester.size<4) return 0;
    size_t table=word(0);
    if (table+2>harvester.size) return 0;
    size_t length=word(table);
    if (length<2 || table+length>harvester.size) return 0;
    size_t header=table+word(table+length-2);
    if (header+14>harvester.size) return 0;
    /* 14B5F. Both velocities are zero. Only the right and bottom
       edges can exceed the viewport, even after the byte shift in BH. */
    harvester.x=(uint8_t)(5+4*distance);
    harvester.y=41;
    harvester.width=word(header+8)-word(header+4);
    harvester.height=word(header+10)-word(header+6);
    if (harvester.width<=0 || harvester.height<=0) return 0;
    if (harvester.width>320-harvester.x) harvester.width=320-harvester.x;
    if (harvester.height>152-harvester.y) harvester.height=152-harvester.y;
    harvester.groups=header+14;
    size_t table_start=header+12+word(header+12);
    if (table_start+4>harvester.size) return 0;
    size_t parked=table_start+word(table_start+2);
    if (!frame(screen,pal,&parked)) return 0;
    if (!active) return 1;

    harvester.next=harvester.sequence=table_start+word(table_start);
    size_t pos=harvester.sequence;
    while (pos<harvester.size && harvester.sheet[pos]!=255) {
        if (!frame(NULL,NULL,&pos)) return 0;
        ++harvester.frames;
    }
    if (!harvester.frames || pos==harvester.size) return 0;
    harvester.backdrop=malloc(harvester.width*harvester.height);
    if (!harvester.backdrop) return 0;
    for (int y=0;y<harvester.height;++y)
        memcpy(harvester.backdrop+y*harvester.width,
               screen+(harvester.y+y)*320+harvester.x,harvester.width);
    return 1;
}

/* 14BB9 advance_harvester. The current 1F0E menu and the absence of a
   face gate the frame, not the position of the pointer. 14BC9 restores
   the parked rectangle 4860, 14BCF draws the next frame and 14BD8
   presents 4860 (1C4F0, with the HUD where it overlaps). Port: the
   window draws its cursor on a separate copy, so 1DB74/1DB67 have no
   pixels to save; the page is already the presented one. */
static void advance_harvester(void)
{
    if (session.reserved_47c6[0] || session.reserved_47c6[1]) return;   /* 14BBC */
    if (get_active_menu_table()!=MENU_ROOM) return;                     /* 14BC3 */
    if (!harvester_tick(page,80)) return;                               /* 14BC9 */
    PanelBounds bounds={ (uint16_t)harvester.x,(uint16_t)harvester.y,
                         (uint16_t)(harvester.x+harvester.width),
                         (uint16_t)(harvester.y+harvester.height) };   /* 4860 */
    present_screen_rectangle(page,page,&bounds);                        /* 14BD8 */
}

/* 14D06. Sequence 1 is painted once and saved under sequence 0. */
int harvester_start(uint8_t *screen,unsigned *pal,unsigned distance,int active)
{
    harvester_close();
    int ok=screen && pal && prepare(screen,pal,distance,active);
    if (ok && active && screen==page)
        ok=add_timed_callback(16,TIMED_HARVESTER,advance_harvester); /* 14D4D */
    if (!ok || !active) harvester_close();
    return ok;
}

/* 14BB9. Each callback restores the parked image, so only the last
   frame is visible if several callbacks fall within one Windows poll. */
int harvester_tick(uint8_t *screen,unsigned elapsed_ms)
{
    if (!screen || !harvester.backdrop) return 0;
    uint64_t elapsed=(uint64_t)harvester.remainder+elapsed_ms;
    harvester.remainder=(unsigned)(elapsed%80);
    unsigned steps=(unsigned)(elapsed/80);
    if (!steps) return 0;
    unsigned skip=(steps-1)%harvester.frames;
    size_t pos=harvester.next;
    for (;;) {
        if (harvester.sheet[pos]==255) pos=harvester.sequence;
        if (!skip) break;
        if (!frame(NULL,NULL,&pos)) return 0;
        --skip;
    }
    for (int y=0;y<harvester.height;++y)
        memcpy(screen+(harvester.y+y)*320+harvester.x,
               harvester.backdrop+y*harvester.width,harvester.width);
    /* MOIS has no DAC blocks. Keep the scene's live sky ramp untouched. */
    unsigned pal[256]={0};
    if (!frame(screen,pal,&pos)) return 0;
    harvester.next=pos;
    return 1;
}

#include "menu_motion.h"
#include "archive.h"
#include "hud.h"
#include "sprite.h"
#include <stdlib.h>
#include <string.h>

enum { LEFT=92, TOP=159, WIDTH=136, HEIGHT=41, CENTRE=HEIGHT/2 };
typedef struct { uint8_t row[HEIGHT][WIDTH]; } MenuRows;

static struct {
    MenuRows old_menu,new_menu;
    uint8_t page[320*200];
    uint8_t *icons;
    size_t size;
    unsigned elapsed;
    int pending;
} motion;

static uint8_t *row(unsigned y)
{
    return motion.page+320*(TOP+y)+LEFT;
}

static void save(MenuRows *menu,const uint8_t *page)
{
    for (unsigned y=0;y<HEIGHT;++y)
        memcpy(menu->row[y],page+320*(TOP+y)+LEFT,WIDTH);
}

static void show(const MenuRows *menu)
{
    for (unsigned y=0;y<HEIGHT;++y) memcpy(row(y),menu->row[y],WIDTH);
}

/* 1D239 / 1D23D. The two side items from 1AF4 step their own sprites
   (1D259, 1D25C), so the map's and globe's left panel 6 slides through
   7 and 8, the book's 9 through 10 and 11, and the room's 0 through 1
   and 2, each drawn by 1D1F2 with CX=2 (1D262, 1D279). The steps leave
   1AE6, the map's globe button, alone. 11A34 skips the clock on both
   intermediate sprites. The caller's complete page already has the
   final clock. */
static int panels(int pose)
{
    PanelControl side[2]={ui.hud_items[1],ui.hud_items[2]}; /* 1D23F SI=1AF4 */
    side[0].sprite=(uint16_t)(side[0].sprite+pose);
    side[1].sprite=(uint16_t)(side[1].sprite+pose);
    return hud_draw_item_list(motion.icons,motion.size,motion.page,side,2);
}

static void stripe(uint8_t *line,unsigned phase)
{
    for (unsigned i=0;i<WIDTH;++i) line[i]=((i+phase)&1) ? 242 : 8;
}

/* DNVGA 3382, 32C1. Compress the old menu towards the centre,
   then expand the new menu. Table 30F2 counts copied and skipped
   lines on each side of the centre line. */
static void effect(unsigned pass)
{
    static const uint8_t groups[][2]={
        {0,0},{17,1},{7,1},{4,1},{2,1},{3,2},{4,5},{1,2},{1,5}
    };
    if (pass==1) {
        show(&motion.new_menu);
        return;
    }
    if (pass==9) {
        for (unsigned y=0;y<40;++y) {
            if (y>=16 && y<24) stripe(row(y),y);
            else memset(row(y),254,WIDTH);
        }
        return;
    }
    const MenuRows *menu=pass>9 ? &motion.old_menu : &motion.new_menu;
    unsigned band=pass>9 ? 18-pass : pass;
    unsigned count=groups[band][0], skip=groups[band][1];
    memcpy(row(CENTRE),menu->row[CENTRE],WIDTH);
    /* The initial destinations cross. 32E1 starts the rising copy
       one line below centre and the falling copy one above it. */
    unsigned dest=CENTRE+1;
    for (unsigned src=1;src<=CENTRE;++src) {
        memcpy(row(dest),menu->row[CENTRE+2-src],WIDTH);
        memcpy(row(HEIGHT-1-dest),menu->row[CENTRE-2+src],WIDTH);
        --dest;
        if (src%(count+skip)==count) src+=skip;
    }
    for (unsigned i=0;i<=dest;++i) {
        uint8_t *upper=row(dest-i), *lower=row(HEIGHT-1-dest+i);
        if (i<band) stripe(pass>9 ? lower : upper,i);
        else memset(pass>9 ? lower : upper,254,WIDTH);
        memset(pass>9 ? upper : lower,254,WIDTH);
    }
}

void menu_motion_cancel(void)
{
    free(motion.icons);
    motion.icons=NULL;
    motion.pending=0;
}

void menu_motion_capture(const uint8_t *page)
{
    menu_motion_cancel();
    if (!page) return;
    save(&motion.old_menu,page);
    motion.pending=1;
}

/* 1D316 guards the request while an HNM file is open. */
int menu_motion_begin(const uint8_t *page,int movie_open)
{
    if (!motion.pending) return 0;
    motion.pending=0;
    if (!page || movie_open) return 0;
    motion.icons=archive_load("ICONES.HSQ",&motion.size);
    if (!motion.icons) return 0;
    save(&motion.new_menu,page);
    memcpy(motion.page,page,sizeof motion.page);
    show(&motion.old_menu);
    motion.elapsed=0;
    if (panels(1)) return 1;
    menu_motion_cancel();
    return 0;
}

/* 1D280 polls speech during the seventeen waits. Leave the caller
   free to update it, even when several deadlines have elapsed. */
int menu_motion_advance(unsigned delta_ms)
{
    if (!motion.icons) return 0;
    if (delta_ms>=MENU_MOTION_MS-motion.elapsed) {
        menu_motion_cancel();
        return 1;
    }
    unsigned before=motion.elapsed;
    motion.elapsed+=delta_ms;
    int changed=0;
    for (unsigned step=0;step<=17;++step) {
        unsigned when=MENU_SIDE_MS+step*MENU_PASS_MS;
        if (when<=before || when>motion.elapsed) continue;
        if ((!step && !panels(2)) || (step==17 && !panels(1))) {
            menu_motion_cancel();
            return 1;
        }
        if (step<17) effect(17-step);
        changed=1;
    }
    return changed;
}

const uint8_t *menu_motion_frame(void)
{
    return motion.icons ? motion.page+320*152 : NULL;
}

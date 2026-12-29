/* Emit native page transfers for tools/check_page.py: the backdrop
   copies 1C43E, 1C443, 1C446 and 1C46F, the saves 1C474, 1C477 and
   1C412, the presentations 1C4ED and 1C4DD and the front intersection
   1C7D4 of map.c, the ICONES offsets of 1C1F4, the ICONES tiling of
   1C370 into the back page and the phrase fill 18FD1 of map.c on the
   screen page.

   The probe includes portrait.c for its statics; page_map.c exposes
   the map.c one. It sends
   DNVGA.HSQ, five random pages (back DBD6, front DBD8, backdrop DBDE,
   scratch DC32 and screen DBDA), then per case the operation, the
   rectangles and state bytes followed by the destination page and the
   cursor counter after the native call. Every case starts from the
   same five pages. */
#include "../src/portrait.c"
#include "panel.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { PAGE=64000 };

void page_restore_front_intersection(uint8_t *back,const uint8_t *front,
                                     const PanelBounds *panel,const PanelBounds *clip);
void page_fill_report_phrase(uint8_t *page,int y,int height);

static uint32_t seed=0x9e3779b9u;
static uint8_t pages[5][PAGE], initial[5][PAGE];

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void put_rect(const PanelBounds *r)
{
    put_word(r->left); put_word(r->top); put_word(r->right); put_word(r->bottom);
}

/* Mostly ordered spans, some empty or reversed, within the page. */
static PanelBounds random_rect(unsigned rows)
{
    PanelBounds r;
    unsigned a=rnd(321), b=rnd(321), c=rnd(rows+1), d=rnd(rows+1);
    int ordered=rnd(5)!=0;
    r.left=(uint16_t)(ordered && a>b ? b : a);
    r.right=(uint16_t)(ordered && a>b ? a : b);
    r.top=(uint16_t)(ordered && c>d ? d : c);
    r.bottom=(uint16_t)(ordered && c>d ? c : d);
    return r;
}

/* 1C4FB: the panel overlay is drawn first for these bounds. */
static int needs_panel(const PanelBounds *r)
{
    return (int16_t)r->bottom>=137 && (int16_t)r->right>=126 && (int16_t)r->left<194;
}

static uint8_t *icons;
static size_t icons_size;

static void one_case(unsigned op)
{
    PanelBounds rect=random_rect(op==5 ? 152 : 200), clip=random_rect(200);
    memcpy(pages,initial,sizeof pages);
    memcpy(behind,pages[2],PAGE);
    ui.opening=(uint8_t)rnd(2);
    if ((op==7 && needs_panel(&rect)) || op==8) ui.opening=1;
    ui.input_handlers=rnd(4) ? INPUT_GLOBE : INPUT_MIXER;
    runtime.pointer_y=(int16_t)rnd(200);
    runtime.cursor_visible=(int8_t)(0x80+rnd(128));
    putchar(op);
    put_rect(&rect); put_rect(&clip);
    putchar(ui.opening); put_word(ui.input_handlers);
    put_word((unsigned)runtime.pointer_y); putchar((uint8_t)runtime.cursor_visible);
    uint8_t *back=pages[0], *front=pages[1], *scene=pages[2], *scratch=pages[3], *screen=pages[4];
    const uint8_t *out=back;
    switch (op) {
    case 0: restore_view_from_backdrop(back,scene); break;
    case 1: restore_clip_from_backdrop(back,scene,&rect); break;
    case 2: restore_rectangle_from_backdrop(back,scene,&rect); break;
    case 3: copy_scratch_rectangle_to_back(back,scratch,&rect); break;
    case 4: save_view_to_backdrop(scene,back); out=scene; break;
    case 5: save_backdrop_rectangle(back,rect); out=behind; break;
    case 6: out=portrait_save_backdrop(screen); break;
    case 7: present_clip_rectangle(front,back,&rect); out=front; break;
    case 8: present_view_rect(front,back); out=front; break;
    case 9: page_restore_front_intersection(back,front,&rect,&clip); break;
    case 11: {
        /* 1C370: a drawable sprite tiled over an ordered rectangle. */
        static unsigned palette[256];
        unsigned table=icons[0]|icons[1]<<8, count=(icons[table]|icons[table+1]<<8)/2;
        unsigned index;
        const uint8_t *p;
        do {
            index=rnd(count);
            p=sprite_lookup(icons,icons_size,(int)index,NULL);
        } while (!p || !(p[0]+((p[1]&1)<<8)) || !p[2] || p[0]+((p[1]&1)<<8)>320 || p[2]>200);
        /* The callers' rectangles hold at least one tile: a narrower
           span makes 1C3D1 copy a negative width. */
        unsigned span=p[0]+((p[1]&1)<<8), rows=p[2];
        rect.left=(uint16_t)rnd(321-span);
        rect.right=(uint16_t)(rect.left+span+rnd(321-rect.left-span));
        rect.top=(uint16_t)rnd(201-rows);
        rect.bottom=(uint16_t)(rect.top+rows+rnd(201-rect.top-rows));
        put_word(index); put_rect(&rect);
        if (!sprite_tile(icons,icons_size,(int)index,back,palette,rect.left,rect.top,
                         rect.right,rect.bottom)) exit(1);
        break;
    }
    case 12: {
        /* 18FD1: the rect 1BE2 of 18F28, x 78 width 153, two rows of
           fill above it, inside the 152-row view. */
        unsigned y=2+rnd(120), rows=1+rnd(150-y);
        put_word(y); put_word(rows);
        page_fill_report_phrase(screen,(int)y,(int)rows);
        out=screen;
        break;
    }
    default: {
        unsigned table=icons[0]|icons[1]<<8, count=(icons[table]|icons[table+1]<<8)/2;
        unsigned index=rnd(count);
        const uint8_t *found=sprite_lookup(icons,icons_size,(int)index,NULL);
        put_word(index);
        put_word(found ? (unsigned)(found-icons) : 0xffff);
        break;
    }
    }
    fwrite(out,1,PAGE,stdout);
    putchar((uint8_t)runtime.cursor_visible);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init()) return 1;
    size_t length;
    uint8_t *driver=archive_load("DNVGA.HSQ",&length);
    if (!driver) return 1;
    put_word((unsigned)length);
    fwrite(driver,1,length,stdout);
    free(driver);
    for (unsigned i=0;i<5;++i)
        for (unsigned n=0;n<PAGE;++n) initial[i][n]=(uint8_t)rnd(256);
    fwrite(initial,1,sizeof initial,stdout);
    icons=archive_load("ICONES.HSQ",&icons_size);
    if (!icons) return 1;
    put_word((unsigned)icons_size);
    fwrite(icons,1,icons_size,stdout);
    for (unsigned i=0;i<520;++i) one_case(i%13);
    free(icons);
    return 0;
}

#include "panel.h"

/* 1C085. Port: return DC32 to the caller as its drawing target.
   Flight owns the inset in the upper rows, captions use rows 152..199. */
uint8_t *select_scratch_buffer(void)
{
    static uint8_t scratch[320*200];
    return scratch;
}
#include "hud.h"
#include "dispatch.h"
#include "state.h"
#include <string.h>

static const PanelBounds view_rect={0,0,320,152}; /* 1470 */

/* 15BA0 and 15BA8. DOS keeps independent D83C and D834 records.
   A native view supplies its own destination for the four-word copy. */
void reset_secondary_clip_rect(PanelBounds *clip)
{
    *clip=view_rect;
}

void reset_sprite_clip(PanelBounds *clip)
{
    *clip=view_rect;
}

/* 1C449. Both sources use a 320-byte pitch. SI specifies exclusive
   right and bottom edges. The unsigned SUB/JBE checks precede 38ED. */
static int copy_to_back(uint8_t *back,const uint8_t *source,const PanelBounds *r)
{
    if (r->right<=r->left || r->bottom<=r->top) return 1;
    if (r->right>320 || r->bottom>200) return 0; /* Port: native page bounds. */
    for (unsigned y=r->top;y<r->bottom;++y) {
        unsigned offset=320*y+r->left;
        memcpy(back+offset,source+offset,r->right-r->left);
    }
    return 1;
}

/* 1C446. AX takes DBDE, the scene backdrop. */
int restore_rectangle_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *r)
{
    return copy_to_back(back,scene,r);
}

/* 1C43E selects the 1470 viewport. */
int restore_view_from_backdrop(uint8_t *back,const uint8_t *scene)
{
    return restore_rectangle_from_backdrop(back,scene,&view_rect);
}

/* 1C443 uses the current clip D834. */
int restore_clip_from_backdrop(uint8_t *back,const uint8_t *scene,const PanelBounds *clip)
{
    return restore_rectangle_from_backdrop(back,scene,clip);
}

/* 1C46F selects scratch DC32 and joins 1C446 at 1C449. */
int copy_scratch_rectangle_to_back(uint8_t *back,const uint8_t *scratch,const PanelBounds *r)
{
    return copy_to_back(back,scratch,r);
}

/* 1C51E. SUB/JBE rejects empty and reversed unsigned spans. The
   mixer writes directly to the front buffer, so its 1AD6 record
   prevents a transfer even though the back page has been painted. */
static int present_bounds(uint8_t *front,const uint8_t *back,
                          unsigned dx,unsigned bx,unsigned bp,unsigned ax)
{
    if (bp<=dx || ax<=bx || ui.input_handlers==INPUT_MIXER) return 1;
    /* Port: the native pages have no VGA segment beyond the display. */
    if (bp>320 || ax>200) return 0;
    if (front==back) return 1; /* Port: one page is already presented. */
    for (unsigned y=bx;y<ax;++y)
        memcpy(front+320*y+dx,back+320*y+dx,bp-dx);
    return 1;
}

/* 1C4FB. Compare signed bounds, including an edge touching x=126
   or y=137. 1C517 paints both ICONES sprites before the size checks. */
static int present_bounds_with_panel(uint8_t *front,uint8_t *back,
                                     unsigned dx,unsigned bx,unsigned bp,unsigned ax)
{
    if (!ui.opening && (int16_t)ax>=137 && (int16_t)bp>=126 && (int16_t)dx<194)
        if (!hud_panel_animation(back,world.panel_frame)) return 0;
    return present_bounds(front,back,dx,bx,bp,ax);
}

/* 1C4F0. SI gives the four words DX, BX, BP and AX, in that order. */
int present_screen_rectangle(uint8_t *front,uint8_t *back,const PanelBounds *bounds)
{
    return present_bounds_with_panel(front,back,bounds->left,bounds->top,
                                     bounds->right,bounds->bottom);
}

/* 1C4ED selects D834 before 1C4F0 loads its bounds. */
int present_clip_rectangle(uint8_t *front,uint8_t *back,const PanelBounds *clip)
{
    return present_screen_rectangle(front,back,clip);
}

/* 1C4DD. Hide the cursor only when DC38 is in the 1470 view. */
int present_view_rect(uint8_t *front,uint8_t *back)
{
    if ((uint16_t)runtime.pointer_y<152) hide_cursor();
    return present_screen_rectangle(front,back,&view_rect);
}

/* 1C474 and 1C4AA. These are opposite directions of transfer. */
int save_view_to_backdrop(uint8_t *scene,const uint8_t *back)
{
    return copy_to_back(scene,back,&view_rect);
}

int copy_front_rectangle(uint8_t *back,const uint8_t *front,const PanelBounds *r)
{
    return copy_to_back(back,front,r);
}

/* DNVGA 1A07. Horizontal and vertical runs start at the lesser endpoint.
   The oblique loop 1B1F steps before plotting and includes the last point.
   Rotate BP even for clipped pixels. */
void draw_masked_line(uint8_t *screen,const PanelBounds *clip,int x,int y,int xe,int ye,
                      uint8_t colour,uint16_t mask)
{
    int sx=xe<x ? -1 : 1, sy=ye<y ? -1 : 1;
    int dx=(xe-x)*sx,dy=(ye-y)*sy;
    int major=dx>dy ? dx : dy, error=major/2;
    int axis=!dx || !dy;
    if (axis) {
        if (xe<x) x=xe;
        if (ye<y) y=ye;
        sx=sy=1;
        if (!dx && y<0) { major+=y; y=0; }
    }
    for (int i=axis ? 0 : 1;i<=major;++i) {
        if (i) {
            error+=dx>dy ? dy : dx;
            if (dx>=dy || error>=major) x+=sx;
            if (dy>=dx || error>=major) y+=sy;
            if (error>=major) error-=major;
        }
        mask=(uint16_t)((mask<<1)|(mask>>15));
        if ((mask&1) && x>=clip->left && x<clip->right && y>=clip->top && y<clip->bottom)
            screen[320*y+x]=colour;
    }
}

/* 1C53E. SI=276A, BP=2772, AL=DBE4. */
void draw_panel_line(uint8_t *screen,int x0,int y0,int x1,int y1,uint8_t colour)
{
    static const PanelBounds page_bounds={0,0,320,200};
    draw_masked_line(screen,&page_bounds,x0,y0,x1,y1,colour,0xffff);
}

/* 1C551, 1C560. Byte 8 goes to DBE4. The edges are drawn top, bottom, left
   and right, with the right and bottom words exclusive. */
void outline_panel_rectangle(uint8_t *screen,const PanelRect *r)
{
    int right=r->right-1, bottom=r->bottom-1;
    draw_panel_line(screen,r->left,r->top,right,r->top,r->outline);
    draw_panel_line(screen,r->left,bottom,right,bottom,r->outline);
    draw_panel_line(screen,r->left,r->top,r->left,bottom,r->outline);
    draw_panel_line(screen,right,r->top,right,bottom,r->outline);
}

/* 17B1B. DNVGA 38DD fills the exclusive rectangle with byte 9, then
   the routine tail-jumps to 1C551. */
void fill_bordered_panel(uint8_t *screen,const PanelRect *r)
{
    for (int y=r->top;y<r->bottom;++y)
        memset(screen+320*y+r->left,r->fill,(size_t)(r->right-r->left));
    outline_panel_rectangle(screen,r);
}

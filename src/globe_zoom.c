#include "globe_zoom.h"
#include "panel.h"
#include <string.h>

enum { STEPS=8, HOLD=10 };
typedef struct { int left,top,right,bottom; } Box;

/* 1BCB5..1BCF1: the box at DD06 grows by four columns and two rows each
   way, clipped to the rectangle at DS:2440 (beyond the clickable globe).
   Right and bottom are exclusive. */
static void expand(Box *box)
{
    box->left-=4;
    box->top-=2;
    box->right+=4;
    box->bottom+=2;
    if (box->left<96) box->left=96;
    if (box->top<15) box->top=15;
    if (box->right>234) box->right=234;
    if (box->bottom>134) box->bottom=134;
}

/* 1C551 draws a one-pixel outline using the inclusive line primitive. */
static void outline(uint8_t *page,Box box)
{
    PanelRect r={(int16_t)box.left,(int16_t)box.top,(int16_t)box.right,(int16_t)box.bottom,7,0};
    outline_panel_rectangle(page,&r);
}

/* DNVGA 3581, one pass. Each 2 by 2 block takes its colour from one
   source pixel. */
static void pixelate(uint8_t *page,const uint8_t *backdrop,Box box,unsigned pass)
{
    static const int offsets[]={0,321,1,320};
    int offset=offsets[pass%4];
    for (int y=box.top+1;y+1<box.bottom-1;y+=2)
        for (int x=box.left+1;x+1<box.right-1;x+=2) {
            int i=y*320+x;
            uint8_t colour=backdrop[i+offset];
            page[i]=page[i+1]=page[i+320]=page[i+321]=colour;
        }
}

/* 1BD00 pixelate_globe_interior: 1C0D5 run_backdrop_effect 0 for 0Ah
   ticks inside the outline. DNVGA 3581 repeats the table at 2FB7 as fast
   as it can until the timer expires; the port runs one pass per tick. It
   skips its wait if no complete pixel pair fits. */
static void pixelate_globe_interior(uint8_t *page,const uint8_t *backdrop,Box box,void (*wait)(void))
{
    if (box.bottom-box.top<4) return;
    for (unsigned pass=0;pass<HOLD;++pass) {
        pixelate(page,backdrop,box,pass);
        wait();
    }
}

int animate_globe_zoom(uint8_t *page,const uint8_t *backdrop,int x,int y,void (*wait)(void))
{
    if (!page || !backdrop || page==backdrop || !wait || x<96 || x>=224 || y<25 || y>=134)
        return -1;                                       /* Port guard. */
    Box box={x,y,x+2,y+1};                               /* 1BC99..1BCAA */
    for (int i=0;i<STEPS;++i) {                          /* 1BCB1 */
        expand(&box);
        outline(page,box);                               /* 1BCF6 */
        /* Clipped edges can preserve part of a preceding outline. */
        pixelate_globe_interior(page,backdrop,box,wait); /* 1BCF9 */
    }
    return 1;
}

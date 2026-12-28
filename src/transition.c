#include "transition.h"
#include "world.h"
#include "book_turn.h"
#include <string.h>

/* DNVGA 2DC3. Erase and then reveal one pixel per 4x4 cell.
   The timer wait follows the write, including the first write. */
static void dissolve(unsigned pass, unsigned top, unsigned height, const uint8_t *old_page,
                     const unsigned *old_colors, uint8_t *page, unsigned *colors)
{
    static const unsigned offset[16]={
        321,960,643,2,320,962,0,641,3,961,322,963,642,1,323,640
    };
    if (pass>=32) return;
    if (pass<16) {
        memcpy(page,old_page,64000);
        memcpy(colors,old_colors,256*sizeof *colors);
    } else {
        memcpy(page,old_page,top*320);
        unsigned end=(top+height)*320;
        if (end<64000) memcpy(page+end,old_page+end,64000-end);
    }
    for (unsigned i=0;i<16;++i) {
        if (pass<16 ? i>pass : i<=pass-16) continue;
        for (unsigned y=top;y<top+height;y+=4) {
            uint8_t *row=page+320*y+offset[i];
            for (int x=0;x<320;x+=4) row[x]=0;
        }
    }
}

/* DNVGA 2EEA, transition 2Ah. The offsets at 2E66 wind in from
   the lower left of each 8x8 tile. Erase in reverse order, install
   the incoming DAC (2F24), then reveal in table order. 320 appears
   twice, so both passes at that position consume a timer wait. */
static void spiral(unsigned pass,unsigned top,const uint8_t *old_page,
                   const unsigned *old_colors,uint8_t *page,unsigned *colors)
{
    static const unsigned offset[65]={
        2240,2241,2242,2243,2244,2245,2246,2247,1927,1607,1287,967,647,
        327,7,6,5,4,3,2,1,0,320,320,640,960,1280,1600,1920,1921,1922,1923,
        1924,1925,1926,1606,1286,966,646,326,325,324,323,322,321,641,961,
        1281,1601,1602,1603,1604,1605,1285,965,645,644,643,642,962,1282,
        1283,1284,964,963
    };
    if (pass>=130) return; /* 1C12A copies the complete incoming page. */
    if (pass<65) {
        memcpy(page,old_page,64000);
        memcpy(colors,old_colors,256*sizeof *colors);
    } else {
        memcpy(page,old_page,320*top);
        unsigned end=320*(top+152);
        if (end<64000) memcpy(page+end,old_page+end,64000-end);
    }
    /* The first write to the doubled cell reveals it. */
    unsigned first=pass<65 ? 64-pass : pass-64;
    if (pass>=65 && first==23) ++first;
    for (unsigned i=first;i<65;++i) {
        for (unsigned y=top;y<top+152;y+=8) {
            uint8_t *row=page+y*320+offset[i];
            for (unsigned x=0;x<320;x+=8) row[x]=0;
        }
    }
}

/* DNVGA 2D44. The bottom of the incoming picture enters at the top
   of the view, pushing the old picture down one row per step. */
static void roll(unsigned elapsed,unsigned top,
                 const uint8_t *old_page,const unsigned *old_colors,
                 uint8_t *page,unsigned *colors)
{
    if (elapsed>=ROLL_MS) return;
    unsigned rows=elapsed/ROLL_STEP_MS;
    unsigned start=top*320, end=(top+152)*320;
    unsigned bytes=rows*320;
    memmove(page+start,page+end-bytes,bytes);
    memcpy(page+start+bytes,old_page+start,320*152-bytes);
    memcpy(page,old_page,start);
    memcpy(page+end,old_page+end,64000-end);
    memcpy(colors,old_colors,256*sizeof *colors);
}

/* 2A10 / 2A15. The 15-bit shift register visits every nonzero offset.
   Reconstruct a timed sample from the untouched next page by restoring
   the pixels the driver has yet to copy. 1C12A publishes the whole
   page and new palette after the final incomplete batch. */
static void scatter(unsigned elapsed,unsigned top,unsigned batch,
                    const uint8_t *old_page,const unsigned *old_colors,
                    uint8_t *page,unsigned *colors)
{
    unsigned passes=elapsed/5;
    if (passes>=32767/batch) return;
    unsigned start=top*320, end=start+152*320;
    memcpy(colors,old_colors,256*sizeof *colors);
    memcpy(page,old_page,start+1);
    if (end<64000) memcpy(page+end,old_page+end,64000-end);
    unsigned copied=(passes+1)*batch;
    unsigned index=1;
    do {
        if (copied) --copied;
        else {
            unsigned pos=start+index;
            page[pos]=old_page[pos];
            pos+=32767;
            if (pos<end) page[pos]=old_page[pos];
        }
        index=(index>>1)^((index&1) ? 0x4400 : 0);
    } while (index!=1);
}

/* 2F53. Each pass repeats its sampling table for 36 ticks. 2F63
   installs the incoming palette halfway through the six passes. */
static void mosaic(unsigned type,unsigned elapsed, unsigned top, const uint8_t *old_page,
                   const unsigned *old_colors, uint8_t *page, unsigned *colors)
{
    static const unsigned pair[] = {0,321,1,320};
    static const unsigned quad[] = {321,960,643,2,320,962,0,641,
                                    3,961,322,963,642,1,323,640};
    static const unsigned octet[] = {963,1600,1285,644,960,1604,640,1283,
                                     645,1603,964,1605,1284,643,965,1282};
    /* 2F87 (26h) and 2F9F (28h) have four sampling passes.
       The palette switch follows pass two and three respectively. */
    unsigned count=type==6 ? 6 : 4;
    if (elapsed>=36*5*count) return;
    unsigned tick=elapsed/5,pass=tick/36,phase=tick%36;
    unsigned split=type==0x26 ? 2 : 3;
    unsigned size=type==0x28 ? 2 : 2u<<(pass<count/2 ? pass : count-1-pass);
    unsigned sample = size == 2 ? pair[phase % 4] :
                      size == 4 ? quad[phase % 16] : octet[phase % 16];
    if (pass<split) {
        memcpy(page,old_page,64000);
        memcpy(colors,old_colors,256 * sizeof *colors);
    } else {
        memcpy(page,old_page,top * 320);
        unsigned end = (top + 152) * 320;
        memcpy(page + end,old_page + end,64000 - end);
    }
    for (unsigned y = top; y < top + 152; y += size)
        for (unsigned x = 0; x < 320; x += size) {
            uint8_t *block = page + y * 320 + x;
            uint8_t ink = block[sample];
            for (unsigned row = 0; row < size; ++row)
                memset(block + row * 320, ink, size);
        }
}

/* DNVGA 316D, one step of transition 4 at BASE (1A3): AL rows kept of
   every AL+AH (word 30F0+2*CL), outward from the centre rows 75 and 76
   of the source, then 31C5 blacks the rows between the new edge and
   EDGE, the edge of the step before (3118). The row count DX also pays
   for the skipped rows (31AF), so both halves end on the last source
   row. The DOS stores outside the page fall into unseen VGA memory. */
static void blank_row(uint8_t *screen, int offset)
{
    if (offset>=0 && offset<=64000-320) memset(screen+offset,0,320);
}

static void squeeze_step(uint8_t *screen, const uint8_t *source, uint16_t word,
                         int base, int *edge)
{
    int di=0x5dc0+base, bp=di+320, si=di, bx=bp;
    int dx=0x4c;
    unsigned al=word&0xff, ah=word>>8;
    for (int first=1;;first=0) {
        if (!first) {
            si-=640;                                  /* 318B */
            di-=640;
        }
        if (--dx<0) break;                            /* 3193 */
        memcpy(screen+di,source+si,320);              /* 3196 */
        memcpy(screen+bp,source+bx,320);              /* 319F */
        si+=320; di+=320; bx+=320; bp+=320;
        if (--al) continue;                           /* 31A8 */
        if ((unsigned)(dx&0xff)<=ah) {                /* 31AF */
            di-=640;                                  /* 31C1 */
            break;
        }
        dx-=(int)ah;
        si-=320*(int)ah;                              /* 31B3 */
        bx+=320*(int)ah;
        al=word&0xff;                                 /* 31BB */
        ah=word>>8;
    }
    int previous=*edge;                               /* 31C5 */
    *edge=di;
    while (previous<=di) {                            /* 31CE */
        blank_row(screen,bp);
        bp+=320;
        blank_row(screen,di);
        di-=320;
    }
}

/* DNVGA 3130, transition 4 with DL=0: CX=FF11h, so CL runs from 11h
   down to 1, one step per six ticks (253D). 2596 first copies the
   screen, which the steps above 9 squeeze; step 9 (311A) blacks 30 rows
   from the edge and flushes the incoming palette, and the steps below
   it read the back buffer. 1C12A then publishes the whole page. */
static void squeeze(unsigned elapsed, unsigned top, const uint8_t *old_page,
                    const unsigned *old_colors, uint8_t *page, unsigned *colors)
{
    static const uint16_t word[18]={0,0x111,0x107,0x104,0x102,0x203,0x504,0x201,0x501,
                                    0,0x501,0x201,0x504,0x203,0x102,0x104,0x107,0x111};
    static uint8_t screen[64000];
    unsigned last=elapsed/SQUEEZE_STEP_MS;
    if (last>=17) return;
    memcpy(screen,old_page,sizeof screen);
    const uint8_t *source=old_page;
    int base=(int)top*320, edge=base;
    for (unsigned step=0;step<=last;++step) {
        unsigned cl=17-step;
        if (cl==9) {
            if (edge>=0 && edge<=64000-9600) memset(screen+edge,0,9600);
            source=page;
            continue;
        }
        squeeze_step(screen,source,word[cl],base,&edge);
    }
    memcpy(page,screen,sizeof screen);
    if (last<8) memcpy(colors,old_colors,256*sizeof *colors);
}

/* 2661 adds only the part of the target component that fits into
   the remaining passes. 26E3 subtracts a fixed amount down to zero. */
static unsigned shade(unsigned rgb, unsigned amount)
{
    unsigned result=0;
    for (int shift=0;shift<24;shift+=8) {
        unsigned v=(rgb>>(shift+2))&63;
        v=v>amount ? v-amount : 0;
        result|=((v<<2)|(v>>4))<<shift;
    }
    return result;
}

/* DNVGA 2AB0. Each step copies four eight-byte rows, then adds AX
   to DI. The timer wait follows the last block of each run. */
static void map_blocks(uint8_t *screen,const uint8_t *source,int *di,
                       int count,int delta,void (*tick)(void))
{
    for (int i=0;i<count;++i) {
        for (int row=0;row<4;++row) {
            if (*di>=0 && *di<=64000-8) memcpy(screen+*di,source+*di,8);
            *di+=320;
        }
        *di+=delta;
    }
    tick();
}

/* DNVGA 2A68. Start at (156,74) and spiral outwards from the
   point to which 1BC99 zoomed. The two opening runs overlap. */
static void reveal_map(uint8_t *screen,const uint8_t *source,void (*tick)(void))
{
    int di=74*320+156;
    map_blocks(screen,source,&di,1,-0x4f8,tick);
    map_blocks(screen,source,&di,2,0,tick);
    for (int count=2;count<38;count+=2) {
        di-=0x508;
        map_blocks(screen,source,&di,count,-0x508,tick);
        di-=0x4f8;
        map_blocks(screen,source,&di,count,-0xa00,tick);
        di+=0x508;
        map_blocks(screen,source,&di,count+1,-0x4f8,tick);
        di+=0x4f8;
        map_blocks(screen,source,&di,count+1,0,tick);
    }
}

/* DNVGA 2CFE. DL=FFh, the open-globe branch of effect zero. Lift
   the previous view eight rows per pass, with a colour-7 separator.
   253D waits six IRQ ticks after each pass. */
static void reveal_globe(uint8_t *screen,const uint8_t *old,const uint8_t *source,
                         void (*tick)(void))
{
    for (int y=8;y<=152;y+=8) {
        int remaining=320*(152-y);
        memcpy(screen,old+320*y,remaining);
        memset(screen+remaining,7,320*8);
        if (y>8) memcpy(screen+remaining+320*8,source+remaining+320*8,320*8);
        for (int step=0;step<6;++step) tick();
    }
}

/* 1C108. DCE6 blocks nested menu transitions while BP composes the
   new page. Port: retain both images for synchronous map transitions.
   Film callers supply their own immutable pair to transition_draw. */
int draw_map_transition(unsigned type,int (*compose)(void),uint8_t *screen,
                         unsigned *colors,void (*tick)(void))
{
    static uint8_t previous[64000],incoming[64000];
    unsigned old_colors[256],new_colors[256];
    runtime.menu_transition=0x80;
    memcpy(previous,screen,sizeof previous);
    memcpy(old_colors,colors,sizeof old_colors);
    int result=compose(); /* 1C10F */
    if (result>0) {
        memcpy(incoming,screen,sizeof incoming);
        memcpy(new_colors,colors,sizeof new_colors);
        memcpy(screen,previous,sizeof previous);
        memcpy(colors,old_colors,sizeof old_colors);
        if ((type&0xfe)%0x3e==2) reveal_map(screen,incoming,tick);
        else reveal_globe(screen,previous,incoming,tick);
        memcpy(screen,incoming,sizeof incoming); /* 1C12A */
        memcpy(colors,new_colors,sizeof new_colors); /* 1C12D */
    }
    runtime.menu_transition=0;
    return result;
}

/* DNVGA 25E7 dispatches on the even transition number. The palette
   loops work on successive bands of 32, 64 or 85 DAC registers. */
void transition_draw(unsigned type, unsigned elapsed, unsigned top,
                     const uint8_t *old_page, const unsigned *old_colors,
                     uint8_t *page, unsigned *colors)
{
    /* DNVGA 2607. Dispatch is by even byte offset modulo 3Eh. */
    type=(type&0xfe)%0x3e;
    unsigned pass=elapsed/PASS_MS;
    if (top>48) return;
    if (type==0x30) { /* 2757 presents the 152-row band immediately. */
        memcpy(page,old_page,320*top);
        memcpy(page+320*(top+152),old_page+320*(top+152),320*(48-top));
        return;
    }
    if (type==0x04) {
        squeeze(elapsed,top,old_page,old_colors,page,colors);
        return;
    }
    if (type==0x06 || type==0x26 || type==0x28) {
        mosaic(type,elapsed,top,old_page,old_colors,page,colors);
        return;
    }
    if (type==0x2a) {
        spiral(pass,top,old_page,old_colors,page,colors);
        return;
    }
    if (type==0x22) {
        roll(elapsed,top,old_page,old_colors,page,colors);
        return;
    }
    if (type==0x10 || type==0x34) {
        if (type==0x34 && top) return;
        dissolve(pass,top,type==0x34 ? 200 : 152,old_page,old_colors,page,colors);
        return;
    }
    if (type==0x3c || type==0x08) {
        scatter(elapsed,top,type==0x3c ? 80 : 150,old_page,old_colors,page,colors);
        return;
    }
    unsigned bands,step;
    int brighten;
    switch (type) {
    case 0x36: /* 2628 */
        if (elapsed>=TITLE_FADE_MS) return;
        bands=8; step=1; brighten=1;
        break;
    case 0x38: /* 26B0 */
        if (elapsed>=BLACKOUT_MS) return;
        bands=4; step=2; brighten=0;
        break;
    case 0x3a: /* 272E */
        if (elapsed>=SCENE_FADE_MS) return;
        bands=3; step=3; brighten=pass>=66;
        if (brighten) pass-=66;
        break;
    default:
        return;
    }
    /* 272E swaps only entries 1..254 of 5BFh with the 2BFh copy, so
       entry 0 fades out from the incoming colour and 264D brings it
       back toward the outgoing one. */
    unsigned first=brighten ? old_colors[0] : colors[0];
    if (!brighten) {
        memcpy(page,old_page,64000);
        memcpy(colors,old_colors,256*sizeof *colors);
    }
    if (type==0x3a) colors[0]=first;
    unsigned width=256/bands;
    unsigned entries=type==0x38 ? 256 : 255;
    for (unsigned i=0;i<entries;++i) {
        unsigned count=pass/bands+(i/width<=pass%bands);
        unsigned amount=step*count;
        if (brighten) amount=(type==0x36 ? 64 : 66)-amount;
        colors[i]=shade(colors[i],amount);
    }
    /* 2635 clears and 2644 outputs entries 0..254 only, so entry 255
       keeps the DAC's old colour until a band covers it: 36h's eighth
       (bytes 2A0h..2FFh) from pass 7, none of 3Ah's 274E bands. */
    if (brighten && (type==0x3a || pass<7)) colors[255]=old_colors[255];
}

/* DNVGA 2AD1. The fold starts at the lower right. DOS rotates the
   underside into a 200-byte pitch buffer (2C52) and copies a narrowing
   triangle each pass (2B56). Read those samples directly instead. */
void book_fold(unsigned elapsed,int reverse,const uint8_t *previous,uint8_t *next)
{
    if (elapsed>=BOOK_FOLD_MS) return;
    int pass=(int)(elapsed/PASS_MS);
    int edge=reverse ? -312+8*pass : 144-8*pass;
    int top=edge>0 ? edge : 0;
    int right=edge<0 ? 320+edge : 320;
    int width=right<152 ? right : 152;
    int left=right-width+top;
    uint8_t underside[320*152];
    const uint8_t *paper=previous;
    if (reverse) {
        memcpy(underside,next,sizeof underside);
        paper=underside;
    }
    memcpy(next+320*152,previous+320*152,320*48);
    for (int y=0;y<152;++y) {
        uint8_t *row=next+320*y;
        int limit=right-(y-top);
        if (y<top || limit<=left) {
            if ((!reverse && y<top) || (reverse && limit<=left))
                memcpy(row,previous+320*y,320);
            continue;
        }
        if (reverse) memcpy(row+limit,previous+320*y+limit,320-limit);
        else memcpy(row,previous+320*y,left);
        for (int x=left;x<limit;++x) {
            int u=limit-1, v=width-1-(x-left);
            /* 2CAC removes the raised panel from the folded paper. */
            while (v>=144 && u>=126 && u<194) u+=54;
            unsigned ink=paper[v*320+u];
            row[x]=(uint8_t)(ink==96 || ink==97 ? ink+2 : ink);
        }
    }
}

/* DNVGA 0C10: the page offset of X,Y; rows past 199 clamp to 199. */
static unsigned rect_offset(unsigned x,unsigned y)
{
    return (y<200 ? y : 199)*320+x;
}

static void copy_rows(uint8_t *to,const uint8_t *from,unsigned rows,unsigned bytes)
{
    for (unsigned r=0;r<rows;++r) memmove(to+320*r,from+320*r,bytes);
}

/* DNVGA 33CA (effect 10h). Two rows of the source from the bottom of
   the rectangle enter at its top, then two more each step, so the
   picture slides down over the screen. The loop ends once the source
   offset would pass below 280h, then 1B8E copies the whole rectangle. */
static unsigned slide_down(const unsigned r[4],unsigned steps,const uint8_t *source,uint8_t *screen)
{
    unsigned si=rect_offset(r[0],r[3]-2), di=rect_offset(r[0],r[1]);
    unsigned bytes=(r[2]-r[0])/2*2, bx=2, n=0;
    for (;;) {
        if (n==steps) return n;
        unsigned rows=bx, limit=(64000-di)/320;
        if (rows>limit) rows=limit;
        if (si+320*(rows-1)+bytes<=64000) copy_rows(screen+di,source+si,rows,bytes);
        ++n;
        bx+=2;
        if (si<0x280) break;
        si-=0x280;
    }
    unsigned top=r[1]<200 ? r[1] : 199;                          /* 1B8E */
    for (unsigned y=top;y<r[3] && y<200;++y)
        memcpy(screen+320*y+r[0],source+320*y+r[0],r[2]-r[0]);
    return n;
}

/* DNVGA 3429 (effect 12h). The screen inside the rectangle scrolls up
   six rows a step and the source fills the six rows uncovered below.
   After the last full step a final step with no scroll fills the top. */
static unsigned slide_up(const unsigned r[4],unsigned steps,const uint8_t *source,uint8_t *screen)
{
    unsigned di=rect_offset(r[0],r[1]), bytes=(r[2]-r[0])/2*2, n=0;
    if (r[3]<r[1]+6) return 0;
    unsigned bx=r[3]-r[1]-6;
    for (;;) {
        if (n==steps) return n;
        copy_rows(screen+di,screen+di+0x780,bx,bytes);
        unsigned at=di+320*bx;
        if (at+320*5+bytes<=64000) copy_rows(screen+at,source+at,6,bytes);
        ++n;
        if (bx>=6) bx-=6;
        else if (bx) bx=0;
        else return n;
    }
}

/* DNVGA cs:34FC, the row counter, and cs:34FE, the offset of the last
   starting row, as the driver loads them. */
static unsigned signal_row;
static uint16_t signal_previous=5;

/* 12CC7 -> 1C0D5, effect 0Ah, on the rectangle 1478 (8,0)-(312,148).
   DNVGA 3500, 356F move 152 words horizontally on each row. The signed
   displacements at 3487 end in 80h. At 3521 the wrap frame resets the
   counter to zero, so row zero starts the pass twice in succession. */
void draw_report_signal(uint8_t *screen,const uint8_t *back)
{
    enum { LEFT=8, TOP=0, RIGHT=312, BOTTOM=148, WORDS=(RIGHT-LEFT)/2 };
    static const struct { int8_t shift,rows; } wave[]={
        {1,9},{2,7},{3,6},{4,6},{5,9},{4,7},{3,6},{2,5},{1,4},{0,3},
        {-1,3},{-2,4},{-3,5},{-4,6},{-5,9},{-4,6},{-3,6},{-2,7},{-1,8}
    };
    if (!screen || !back) return;
    unsigned row=TOP+signal_row++;                     /* 3507..3510 */
    unsigned count=BOTTOM-row;                         /* 3515 */
    if (BOTTOM<=row) {                                 /* 351B..352A */
        signal_row=0;
        row=TOP;
        count=BOTTOM-TOP;
    }
    uint16_t di=(uint16_t)(row*320+LEFT);              /* 352C 0C10 */
    /* 3537..3547: the previous starting row with five words of margin
       on each side, at an offset that wraps in the segment. */
    uint16_t at=(uint16_t)(signal_previous-5);
    signal_previous=di;
    for (unsigned n=0;n<2*(WORDS+5);++n,++at)
        if (at<64000) screen[at]=back[at];
    for (unsigned i=0;i<sizeof wave/sizeof *wave;++i) {
        for (int n=0;n<wave[i].rows;++n) {
            memcpy(screen+di+wave[i].shift,back+di,2*WORDS); /* 356F */
            di=(uint16_t)(di+320);
            if (--count==0) di=TOP*320+LEFT;           /* 3556..3566 */
        }
    }
}

unsigned backdrop_effect(unsigned type,const unsigned rect[4],unsigned steps,
                         const uint8_t *source,uint8_t *screen)
{
    /* DNVGA 320F, shared by 1C0D5 and 1C0E8. */
    type=(type&0xfe)%0x1a;
    if (rect[0]>=rect[2] || rect[2]>320 || rect[1]>=rect[3]) return 0;
    if (type==0x10) return slide_down(rect,steps,source,screen);
    if (type==0x12) return slide_up(rect,steps,source,screen);
    return 0;
}

/* Emit native cases for tools/check_mappopup.py: the strategy map's site
   popup, its panel effects and the two map markers. Each case is the op,
   the state before (DS:0000..3CBB, DS:46D6..4725 from the session, the
   page and the DAC), after enter_dune_map, ready for the op and after it.
   Ops 40 to 42 put the effect frames after the state. */
/* map.c's statics: its parameters named page and palette shadow
   play.c's, and play.c has its own static redraw_dune_map. */
#ifdef _MSC_VER
#pragma warning(disable:4459)
#endif
#define redraw_dune_map play_redraw_dune_map
#include "../src/play.c"
#undef redraw_dune_map
#include "../src/map.c"
#include "dos_image.h"
#include "archive.h"
#include "init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    fwrite(&session,1,0x50,stdout);
    fwrite(page,1,64000,stdout);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    fwrite(dac,1,sizeof dac,stdout);
}

/* The outline frames map_popup_frame shows while the effect of 17B0F
   or 17B2B runs, one per 1C0E8 step, then a zero byte. */
static void put_frames(void)
{
    while (popup.remaining) {
        const uint8_t *frame=map_popup_frame();
        putchar(1);
        fwrite(frame,1,320*152,stdout);
        popup.remaining=popup.remaining>POPUP_STEP_MS ? popup.remaining-POPUP_STEP_MS : 0;
    }
    putchar(0);
}

static int start(unsigned site)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    /* No popup is open between cases. */
    popup_site=popup_kind=0;
    session.popup_site=session.popup_kind=0;
    if (!scene_open(PALACE)) return 0;
    world.location=(uint16_t)(0x100+28*(site-1));
    return 1;
}

static const unsigned sites[]={1,2,5,9,12,20,26,33,41,48,55,63,70};

/* A shown site for case I, as check_r3map's op 9. */
static unsigned shown(size_t i)
{
    unsigned site=(unsigned)map_next(0,1);
    for (size_t j=0;j<i;++j) site=(unsigned)map_next((int)site,1);
    return site;
}

/* 40 1600E (open_site_popup), 41 15EE4 over the open popup
   (place_site_popup: the same kind refills it, another closes and
   reopens it), 42 15F91 (close_site_popup), 43 16314
   (draw_player_map_marker) and 44 162F2 (draw_selected_troop_target)
   over a cleared map, 45 179DE over a troop's summary
   (dismiss_troop_summary). The record DI follows the op byte. */
static int run(int op,size_t i,unsigned site)
{
    Site *s=(Site *)location((int)site);
    unsigned record=(unsigned)site_offset(s);
    if (op>=40 && op<=42) {
        /* 1605C: the vegetation line from story flag 20h on kind 0, a
           visited site (flag 10h; 8 for a fort). Cases step by two. */
        size_t k=i/2;
        if (k%2==0) world.story_flags|=32;
        if (k%3==2) s->flags^=32;
        if (k%3!=2) s->flags|=24;
        s->vegetation=(uint8_t)(i*3);
    }
    if (op==46) {
        /* 1605C's 1617A stack: a visited (10h) site of label class 0,
           prospected (20h) or not (1609D text 6Dh). Counts 1, 47, 139 and
           185 take each 1617A step: the full one, the overlap and the
           two-pixel minimum; the last case's zero count leaves at 1617E. */
        world.story_flags|=32;
        if (site_class(s)!=0) s->type=(uint8_t)(i%32);
        s->flags|=24;
        if ((i/2)%3==2) s->flags&=~32; else s->flags|=32;
        s->vegetation=(uint8_t)(i==12 ? 0 : 1+i*23);
    }
    if (op==41 || op==42) {
        if (!open_site_popup(page,palette,(int)site)) return 0;
        popup.remaining=0;
        if (op==41 && (i/2)%2) popup_kind=session.popup_kind=(uint8_t)(1+(session.popup_kind%3));
        if (op==42 && (i/2)%3==2) session.skip_panel_close=1;
    }
    if (op==45) {
        /* An open summary (178BC) of troop ID in rect 18DF. */
        unsigned id=1+(unsigned)(i%8);
        popup.left=20+(int)i*13;
        popup.top=4+(int)i*3;
        popup.height=100;
        popup.x=popup.left-17;
        popup.y=popup.top+48;
        summary_troop=id;
        ui.summary_troop=(uint8_t)id;
        session.summary_record=(uint16_t)troop_offset(&world.troops[id-1]);
        fill_bordered_panel(page,&(PanelRect){(int16_t)popup.left,(int16_t)popup.top,
                                              (int16_t)(popup.left+106),(int16_t)(popup.top+100),251,240});
        if (i%3==2) session.skip_panel_close=1;
    }
    if (op==43 || op==44) memset(page,0x33,320*152);
    if (op==44) {
        unsigned id=(unsigned)(1+(i*11)%67);
        ui.selected_troop=(uint8_t)id;
        if (i%2) world.troops[id-1].task^=64;
    }
    put_state();
    putchar(record&255);
    putchar(record>>8);
    int ok=1;
    switch (op) {
    case 40: case 46: ok=open_site_popup(page,palette,(int)site); break;
    case 41: ok=place_site_popup(page,(int)site,map_site_popup_kind(s)); break;
    case 42: close_site_popup(page); break;
    case 45: dismiss_troop_summary(page); break;
    case 43: ok=draw_player_map_marker(page,palette,DETAIL_VIEW,&sprite_clip,ui.globe_longitude,ui.globe_latitude); break;
    case 44: ok=draw_selected_troop_target(page,palette,DETAIL_VIEW,&sprite_clip,ui.selected_troop,
                                            ui.globe_longitude,ui.globe_latitude); break;
    }
    if (!ok) return 0;
    put_state();
    if (op<=42 || op>=45) {
        /* 1C6AD's restore leaves DS:18DF, which the DOS image keeps as
           data: the summary rect follows the frames. */
        put_frames();
        fwrite(effect_back,1,sizeof effect_back,stdout);
        if (op==45) {
            int16_t rect[4]={(int16_t)popup.left,(int16_t)popup.top,(int16_t)(popup.left+106),(int16_t)(popup.top+100)};
            fwrite(rect,1,sizeof rect,stdout);
        }
    }
    return 1;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    for (int op=40;op<=46;++op)
        for (size_t i=0;i<sizeof sites/sizeof sites[0];i+=op==43 || op==44 ? 1 : 2) {
            if (!start(sites[i])) return 2;
            world.current_view=(uint8_t)-world.current_view; /* 1186E */
            if (i%4==1 && (op==43 || op==44)) { /* in flight: DS:4 and the latitude in DS:6 */
                world.longitude=(uint16_t)(40+i*19);
                world.mode=(uint8_t)(i*9-60);
            }
            unsigned site=sites[i];
            if (op<=42 || op==46) {
                site=shown(i/2);
                world.location=(uint16_t)(0x100+28*(site-1));
                world.mode=128;
            }
            putchar(op);
            put_state();
            if (!enter_dune_map(0)) return 3;
            put_state();
            if (!run(op,i,site)) return 4;
        }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

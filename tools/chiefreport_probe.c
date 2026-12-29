/* Emit native cases for tools/check_chiefreport.py. Each case is the
   state before (DS:0000..3CBB, DS:46D6..4725 from the session, the page
   and the DAC), after enter_dune_map with the random states, after 18685..186B2
   (select_report_troop), the troop's offset and the state after the
   report: 186B5 present_troop_report (chief_panel), then 17BE0 on the
   same troop (refresh_chief_report), then 18064 over the troop's site
   (play_dispatch) and 182B7 (close_overview_refresh_troop_report), and
   last 17B58 (end_troop_contact) with its closing frames.
   A second pass gives, for each troop, the states before, after
   enter_dune_map and after chief_panel (with gear for odd troops), then
   after 17CF1 (open_equipment_panels), with rects 1936 and 1940 and the
   columns 4C60 and 4C7C. */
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
    fwrite((const uint8_t *)&session+0x50,1,0x188-0x50,stdout);
}

/* The random states D824, D826 and D828: 18944 draws the voice variant
   (189DA 1E3B7) when no field has chosen one. */
static void put_seeds(void)
{
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state()};
    fwrite(words,1,sizeof words,stdout);
}

/* The closing outlines map_popup_frame shows while 17B2B's effect 4
   runs, one per step, then a zero byte. */
static void put_frames(void)
{
    while (report_close_remaining) {
        putchar(1);
        fwrite(map_popup_frame(),1,320*152,stdout);
        report_close_remaining=report_close_remaining>REPORT_STEP_MS ? report_close_remaining-REPORT_STEP_MS : 0;
    }
    putchar(0);
}

static int start(void)
{
    static World initial;
    static uint8_t scripts[sizeof script_data];
    static int saved;
    if (!saved) { initial=world; memcpy(scripts,script_data,sizeof scripts); saved=1; }
    else { world=initial; memcpy(script_data,scripts,sizeof scripts); }
    play_new();
    if (!scene_open(PALACE)) return 0;
    return 1;
}

_Static_assert(sizeof session>=0x188,"Session covers 46D6..485D");

/* The troop's report as the first pass opens it. */
static int open_report(unsigned id)
{
    if (!start()) return -1;
    Troop *t=&world.troops[id-1];
    const Site *s=site_at(t->location);
    if (!t->id || !s || s==&world.retired_troop_site) return 0;
    world.location=t->location;
    world.telepathy_range=255;
    t->task&=(uint8_t)(id%5 ? 0x4f : 0x0f);   /* recruited */
    t->flags&=0x7f;
    ++world.troops_recruited;
    return id!=54 && map_troop_contact(id);
}

static int inventory_case(unsigned id)
{
    int ready=open_report(id);
    if (ready<=0) return ready+1;
    Troop *t=&world.troops[id-1];
    putchar(1);
    put_state();
    if (!enter_dune_map(0)) return 0;
    put_state();
    select_report_troop(id);
    if (chief_panel()<0) return 0;
    if (id%2) t->gear=(uint8_t)(id*0x5b&0xfe);
    putchar(map_report_top());
    put_state();
    if (!open_equipment_panels(t,site_at(t->location))) return 0;
    put_state();
    PanelBounds panels[2];
    uint16_t columns[2][7][2];
    map_equipment_layout(panels,columns);
    fwrite(panels,1,sizeof panels,stdout);
    fwrite(columns,1,sizeof columns,stdout);
    return 1;
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    mixer_devices(MIXER_DEVICE,0);   /* DBC8 bit 0 in the DOS run */
    unsigned prev=0;
    for (unsigned id=1;id<=67;++id) {
        if (!start()) return 2;
        Troop *t=&world.troops[id-1];
        const Site *s=site_at(t->location);
        if (!t->id || !s || s==&world.retired_troop_site) continue;
        world.location=t->location;
        world.telepathy_range=255;
        t->task&=(uint8_t)(id%5 ? 0x4f : 0x0f);   /* recruited */
        t->flags&=0x7f;
        ++world.troops_recruited;
        /* Troop 54's site enters the map differently (15A1A, check_r3map's). */
        if (id==54 || !map_troop_contact(id)) continue;
        if (prev && id%3==0) {
            Troop *p=&world.troops[prev-1];
            p->task&=(uint8_t)(prev%5 ? 0x4f : 0x0f);
            p->flags&=0x7f;
            ++world.troops_recruited;
        }
        putchar(1);
        put_state();
        if (!enter_dune_map(0)) return 3;
        put_state();
        /* 186CC and the map click (15C03) take the instructions down
           (15BEB) before 18685. */
        dismiss_map_instructions(page);
        /* Every third case first opens the report of the previous troop,
           so 18685 removes its ring and ends its contact. */
        putchar(prev && id%3==0);
        if (prev && id%3==0) {
            Troop *p=&world.troops[prev-1];
            putchar(troop_offset(p)&255);
            putchar(troop_offset(p)>>8);
            put_seeds();
            if (begin_report(prev)<=0) return 10;
            put_state();
        }
        put_seeds();
        if (select_report_troop(id)<=0) return 9;
        put_state();
        putchar(troop_offset(t)&255);
        putchar(troop_offset(t)>>8);
        put_seeds();
        if (chief_panel()<0) return 4;
        put_state();
        put_seeds();
        putchar(map_report_top());
        if (refresh_chief_report(id,0,0)<0) return 5;
        put_state();
        put_seeds();
        /* The troop's own site, or the next visible one, picked on the
           map before the dispatch. */
        int opened=play_dispatch(map_next((int)(s-world.sites),1))>0;
        putchar(opened);
        if (opened) {
            put_state();
            put_seeds();
            if (close_overview_refresh_troop_report()<0) return 6;
            put_state();
            put_seeds();
        }
        /* 17B58 end_troop_contact over the open report: 46D8 skips the
           effect-4 close (17B30), and without a contact troop 17B70
           returns at once. */
        if (id%5==3) session.skip_panel_close=1;
        if (id%7==4) session.contact_troop=0;
        put_state();
        if (!end_troop_contact(page)) return 7;
        put_state();
        put_frames();
        prev=id;
    }
    putchar(0);
    for (unsigned id=1;id<=67;++id)
        if (!inventory_case(id)) return 8;
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

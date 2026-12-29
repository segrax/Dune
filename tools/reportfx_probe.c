/* Emit native cases of 1C0E8 effects 2 and 4 for tools/check_reportfx.py:
   the chief report's corner and outline passes (DNVGA 3602 and 3841).

   The DNVGA resource comes first. Each case gives the marker corner
   (report_x, report_y), the panel top, the map page below the report
   (rows 0..151), then the 32 frames map_report_frame shows for the
   opening, through play_equipment_frame over a chief report on the map
   on odd cases, and the 32 frames map_popup_frame shows while
   close_panel_effect's effect 4 runs. 255 ends the trace. */
#ifdef _MSC_VER
#pragma warning(disable:4459)
#endif
#define redraw_dune_map play_redraw_dune_map
#include "../src/play.c"
#undef redraw_dune_map
#include "../src/map.c"
#include "archive.h"
#include "init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint32_t seed=0x2b17e5u;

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

static int resource(const char *name)
{
    size_t n;
    uint8_t *bytes=archive_load(name,&n);
    if (!bytes) return 0;
    put_word((unsigned)(n&0xffff));
    put_word((unsigned)(n>>16));
    fwrite(bytes,1,n,stdout);
    free(bytes);
    return 1;
}

/* The strategy map with the chief menu 210A on the stack (close 8751),
   as open_troop_contact_menu leaves it. */
static int reporting(void)
{
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=0x100;
    world.mode=128;
    world.current_view=(uint8_t)-world.current_view;
    if (!enter_dune_map(0)) return 0;
    ui.selected_troop=1;
    show_command_menu(MENU_CHIEF,CLOSE_CHIEF);
    return play_reporting();
}

static int run_case(unsigned i)
{
    static const int corners[][2]={{0,0},{300,147},{150,75},{4,140},{290,3},{60,0x4b},{200,0x4c}};
    if (i<sizeof corners/sizeof *corners) {
        report_x=corners[i][0];
        report_y=corners[i][1];
    } else {
        report_x=(int)rnd(301);
        report_y=(int)rnd(148);
    }
    report_top=report_y<0x4c ? 0x50 : 5;
    unsigned style=rnd(3);
    for (unsigned j=0;j<sizeof below_popup;++j)
        below_popup[j]=(uint8_t)(style==0 ? rnd(256) : style==1 ? j%320+j/320 : rnd(4)*51);
    put_word((unsigned)report_x);
    put_word((unsigned)report_y);
    put_word((unsigned)report_top);
    fwrite(below_popup,1,sizeof below_popup,stdout);
    int equipment=i%2;
    for (unsigned t=0;t<32;++t) {
        const uint8_t *frame;
        if (equipment) {
            report_ms=t*REPORT_STEP_MS;
            frame=play_equipment_frame();
        } else frame=map_report_frame(t*REPORT_STEP_MS,0);
        if (!frame) return 0;
        fwrite(frame,1,320*152,stdout);
    }
    session.skip_panel_close=0;
    close_panel_effect(NULL,4);
    for (unsigned t=0;t<32;++t) {
        const uint8_t *frame=map_popup_frame();
        if (!frame) return 0;
        fwrite(frame,1,320*152,stdout);
        report_close_remaining-=REPORT_STEP_MS;
    }
    return !report_close_remaining && !map_popup_frame() && !ferror(stdout);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    if (!resource("DNVGA.HSQ")) return 1;
    if (!reporting()) return 2;
    for (unsigned i=0;i<12;++i)
        if (!run_case(i)) return 3;
    putchar(255);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

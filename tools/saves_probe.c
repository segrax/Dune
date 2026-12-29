/* Emit native save slot cases for tools/check_saves.py: 1B28C
   show_save_menu and 1B29E show_load_menu with 1B30F read_save_header
   and 1B2C4 label_save_slot, 1B35A save_slot with 1B2CD
   insert_slot_date_and_time and 1B389 write_save_slot, and 1B3B0
   load_save_slot. The probe includes dispatch.c for its static routines
   and keeps the logs in the folder given as the argument.

   The output starts with the command bank and the map. Each case is the
   world before (DS:0000..3CBB, DCE4..DCE8, the drawn rows, the script
   at AA76, the history at CS:00AA and the changed map cells), the
   operation and row, then the menu state, the four row labels, and for
   a save the log the native wrote, for a load the world after. Tag 2
   then gives the TABLAT rows, the map and 140F9 cases. */
#include "../src/dispatch.c"
#include "../src/travel.c"
#include "init.h"
#include "dos_image.h"
#include "state.h"
#include "slots.h"
#include "archive.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { MAP=0xc5f9, CASES=200 };
static uint32_t seed=0x5a5e1u;
static char folder[512];

static unsigned rnd(unsigned n)
{
    seed=seed*1103515245u+12345u;
    return (seed>>8)%n;
}

static void emit_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static void emit_block(const void *data,size_t n)
{
    emit_word((unsigned)(n&0xffff));
    emit_word((unsigned)(n>>16));
    fwrite(data,1,n,stdout);
}

static void emit_world(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) emit_word(menu[i]);
    fwrite(script_data,1,sizeof script_data,stdout);
    fwrite(story_history,1,sizeof story_history,stdout);
}

static void emit_menu_state(void)
{
    static uint8_t ds[0x3cbc];
    dos_data_segment(ds,&world,&ui);
    fwrite(ds+0x1f0e,1,0x21dc-0x1f0e,stdout);
    putchar((uint8_t)runtime.menu_page);
    putchar(runtime.more_row);
    putchar(runtime.menu_transition);
    putchar(runtime.hover_row);
    putchar(runtime.menu_rows);
    for (unsigned i=0;i<5;++i) emit_word(menu[i]);
    putchar(ds[0x2788]);
    putchar(slot_labels_read);
    for (unsigned i=0;i<4;++i) {
        size_t n=strlen(slot_labels[i]);
        putchar((int)n);
        fwrite(slot_labels[i],1,n,stdout);
    }
}

static int log_present(unsigned id)
{
    return slot_status(id,NULL);
}

static void emit_log(unsigned id)
{
    static uint8_t data[0x20000];
    char path[600];
    snprintf(path,sizeof path,"%s/dune37s%u.sav",folder,id);
    FILE *file=fopen(path,"rb");
    size_t n=file ? fread(data,1,sizeof data,file) : 0;
    if (file) fclose(file);
    emit_block(data,n);
}

/* Sparse changes keep the log within the 5779h bytes 1B3D9 moves. */
static void randomize(void)
{
    world.ticks=(uint16_t)(rnd(4) ? rnd(0x1000) : rnd(65536));
    for (unsigned i=rnd(40);i--;) script_data[rnd(sizeof script_data)]=(uint8_t)rnd(256);
    for (unsigned i=rnd(12);i--;) story_history[rnd(sizeof story_history)]=(uint8_t)rnd(256);
    ui.time_paused=(uint8_t)(rnd(2) ? rnd(3) : rnd(256));
    runtime.pointer_x=runtime.pointer_y=0;
    unsigned cells=rnd(300);
    emit_word(cells);
    while (cells--) {
        unsigned i=rnd(MAP);
        world_map[i]=(uint8_t)((world_map[i]&0xcf)|rnd(4)<<4);
        emit_word(i);
        putchar(world_map[i]);
    }
}

static void one_case(void)
{
    unsigned op=rnd(10), row=rnd(2);
    unsigned rows[4], present=0;
    for (unsigned i=0;i<4;++i) if (log_present(i+1)) rows[present++]=i;
    if (op>=7 && !present) op=4;
    if (op==6) row=2+rnd(2);
    if (op>=7) row=rows[rnd(present)];
    putchar(1);
    randomize();
    emit_world();
    putchar((int)op);
    putchar((int)row);
    if (op<2) {
        show_save_menu();                                   /* 1B28C */
    } else if (op<3) {
        show_load_menu();                                   /* 1B29E */
    } else if (op<6) {
        show_save_menu();
        row_cx=(uint8_t)row;
        row_text=ui.save_menu[row].text;
        save_slot();                                        /* 1B35A */
        putchar(slot_notice.saved);
        emit_word(row_text);
        finish_slot_notice(0x12c);                          /* 1B37C */
    } else if (op<7) {
        putchar(slot_save(row+1u));                         /* 1B389 */
    } else {
        show_load_menu();
        load_save_slot((uint8_t)row);                       /* 1B3B0 */
    }
    emit_menu_state();
    if (op>=3 && op<7) emit_log(row+1u);
    if (op>=7) {
        emit_world();
        fwrite(world_map,1,MAP,stdout);
    }
}

/* 140F9 scan_for_companion_site (scan_sites) from 1407E's position,
   with 1B56C/1B53B sampling, 15124, 1425B, 14944 and the command rows.
   A hidden site lies near Paul; 0603h (stage 16) stays revealed. */
static void sightings(void)
{
    Site saved[70];
    memcpy(saved,world.sites,sizeof saved);
    putchar(2);
    for (int i=0;i<99;++i)
        for (int j=0;j<4;++j) emit_word(latitude[i][j]);
    fwrite(world_map,1,MAP,stdout);
    for (unsigned n=0;n<160;++n) {
        memcpy(world.sites,saved,sizeof saved);
        Site *near=&world.sites[rnd(70)];
        for (unsigned k=1+rnd(4);k--;) {
            Site *site=rnd(2) ? near : &world.sites[rnd(70)];
            site->flags|=128;
            site->discovery=(uint8_t)rnd(0x30);
        }
        for (unsigned k=0;k<70;++k)
            if (world.sites[k].region==3 && world.sites[k].name==6) world.sites[k].flags&=127;
        world.flight=(uint8_t)(rnd(8)==0 ? rnd(256)&~3 : rnd(256));
        world.followers=(uint16_t)(rnd(6)==0 ? 0 : 1+rnd(3));
        world.stage=(uint8_t)rnd(0x40);
        world.bearing=(uint8_t)rnd(256);
        world.longitude=(uint16_t)(near->longitude+(int)rnd(0x800)-0x400);
        int y=near->latitude+(int)rnd(9)-4;
        if (y>94) y=94;
        if (y< -96) y=-96;
        world.mode=(uint8_t)y;
        world.manual_heading=(uint8_t)rnd(2);
        world.exploration=(uint8_t)rnd(256);
        world.latitude_fraction=(uint16_t)rnd(256);
        world.event=(uint8_t)rnd(3);
        runtime.pointer_x=runtime.pointer_y=0;
        putchar(1);
        emit_world();
        int x=0;
        get_world_position(&x,&y);
        putchar(scan_sites(x,y));                          /* 140F9 */
        emit_world();
    }
    putchar(0);
    memcpy(world.sites,saved,sizeof saved);
}

int main(int argc,char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (argc<2 || strlen(argv[1])>=sizeof folder) return 1;
    strcpy(folder,argv[1]);
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !text_language(0) || !slots_open_directory(folder)) return 1;
    size_t n;
    uint8_t *bank=archive_load("COMMAND1.HSQ",&n);
    if (!bank) return 1;
    emit_block(bank,n);
    free(bank);
    fwrite(world_map,1,MAP,stdout);
    world.current_view&=0x7f;
    for (unsigned i=0;i<CASES;++i) one_case();
    sightings();
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

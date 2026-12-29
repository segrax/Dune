/* Emit native cases for tools/check_scenemenu.py: 12EBF
   set_scripted_scene_menu in the palace communications room (site 1,
   room 8). Each case (a case byte, 0 ending the trace) enters the room
   through initial_game_view from a new game, then sets 4774 and the
   table in 2220 (1FBA or 1FAE), the menu below it (the room's 1F0E or
   the scene table itself) and the pointer over the rows. The trace is
   the case byte, the states (DS:0000..3CBB, the session and its tail
   46D6..487F, the page and the DAC) before and after initial_game_view,
   the state before set_scripted_scene_menu and the state after it. */
#include "../src/play.c"
#include "dos_image.h"
#include "archive.h"
#include "console.h"
#include "init.h"
#include "intro.h"
#include "transmission.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t held[4*(0x3cbc+sizeof(Session)+sizeof(SessionTail)+64000+768)+6];
static size_t used;

static void put(const void *data,size_t n)
{
    memcpy(held+used,data,n);
    used+=n;
}

static void put_state(void)
{
    static uint8_t ds[0x3cbc];
    unsigned char dac[768];
    dos_data_segment(ds,&world,&ui);
    put(ds,sizeof ds);
    put(&session,sizeof session);
    put(&session_tail,sizeof session_tail);
    put(page,64000);
    for (int i=0;i<256;++i)
        for (int j=0;j<3;++j) dac[3*i+j]=(unsigned char)(palette[i]>>(18-8*j))&63;
    put(dac,sizeof dac);
}

/* The random states D824, D826 and D828. */
static void put_seeds(void)
{
    uint16_t words[]={random_masked_state(),random_word_state(),random_range_state()};
    put(words,sizeof words);
}

/* No window: wait_irq's guard advances CE7A one tick per wait. */
static void tick(void)
{
}

static int start(void)
{
    static World initial;
    static int saved;
    if (!saved) { initial=world; saved=1; }
    else world=initial;
    play_new();
    if (!scene_open(PALACE)) return 0;
    world.location=0x100;
    return 1;
}

int main(void)
{
    static const PlayWaits hooks={tick};
    static const int16_t points[][2]={{0,0},{160,163},{160,171},{120,165},{300,100}};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() || !text_init())
        return 1;
    play_set_waits(&hooks);
    static Interface initial_ui;
    initial_ui=ui;
    for (unsigned c=0;c<20;++c) {
        ui=initial_ui;
        session.scripted_scene=0;
        runtime.pointer_x=runtime.pointer_y=0;
        if (!start()) return 2;
        set_start_location((unsigned)world.sites[0].type<<8|8u,1u<<8|128u);
        world.last_site=world.location;
        world.current_view=0xff;
        used=0;
        put_state();
        if (!initial_game_view()) return 3;
        put_state();
        ui.scene_table=c&1 ? MENU_SCENE_DIALOGUE : MENU_SCENE;
        session.scripted_scene=1;
        if (c&2) set_command_menu(c&1 ? MENU_SCENE : MENU_SCENE_DIALOGUE,CLOSE_NONE,0xff);
        runtime.pointer_x=points[c/4][0];
        runtime.pointer_y=points[c/4][1];
        put_state();
        set_scripted_scene_menu();
        put_state();
        putchar((int)c+1);
        fwrite(held,1,used,stdout);
    }
    putchar(0);
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

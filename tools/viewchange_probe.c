/* Emit native view changes for tools/check_viewchange.py.

   10EA6 play_mirror runs from a patterned palace page with the panel
   at a chosen pose: the page at the first of each eight ticks of its
   1181E rewind, every 30 ms frame of the 1C108 squeeze (transition 4)
   that hud_view_transition presents, then the page, palette and DS
   0000..3CBB after. 10EB9 leave_palace_mirror and
   return_from_palace_mirror follow: the page, palette and DS the first
   enter_clock_location (12DB1) leaves, every 30 ms
   frame of the squeeze back, the page at each 117E6 rise wait, then the
   page, palette, panel background and DS after. The probe includes play.c and dispatch.c for their
   statics. */
#include "../src/play.c"
#include "../src/dispatch.c"
#include "archive.h"
#include "dos_image.h"
#include "sprite.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static unsigned ticks;
static uint8_t ds[0x3cbc];

static void put_word(unsigned value)
{
    putchar(value&255);
    putchar(value>>8&255);
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes) return 0;
    put_word((unsigned)(size&0xffff));
    put_word((unsigned)(size>>16));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

static void put_palette(const unsigned *colors)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8)
            putchar((colors[i]>>shift)&63);
}

static void put_state(void)
{
    dos_data_segment(ds,&world,&ui);
    fwrite(ds,1,sizeof ds,stdout);
    put_word(random_masked_state());
}

static unsigned view_step,view_ticks;
static int rising;

/* wait_irq. Outside a view change 1E387 wait_ticks(8) is entered once
   per eight calls; the last wait of the 117E6 rise (VIEW_STEP 8) also
   gives the panel background and DS, which the second 12DB1 replaces. In show_initial_location's loop each call follows
   a 5 ms step; DNVGA 253D waits six ticks after each squeeze step.
   The first call there also gives the page, palette and DS that 12DB1
   left, and 47C3 and 47A6. */
static void tick(void)
{
    const unsigned *colors;
    const uint8_t *frame=hud_view_frame(&colors);
    if (frame && view_step) {
        if (view_ticks==0) {
            putchar(3);
            fwrite(page,1,sizeof page,stdout);
            put_palette(palette);
            put_state();
            putchar(session.mirror_portraits);
            putchar(session.skip_reactions);
        }
        if (view_ticks++%view_step==0) {
            putchar(2);
            fwrite(frame,1,64000,stdout);
            put_palette(colors);
        }
        ticks=0;
        rising=1;
    } else if (ticks++%8==0) {
        int last=rising && world.panel_frame==10;
        putchar(last ? 4 : 1);
        fwrite(page,1,sizeof page,stdout);
        if (last) {
            PanelBackdrop saved=hud_panel_background();
            fwrite(&saved,1,sizeof saved,stdout);
            put_state();
        }
    }
    ++runtime.ticks;
}

/* The window presents the view change in 5 ms steps. DNVGA 253D
   waits six ticks after each squeeze step. */
static void present(unsigned step)
{
    const unsigned *colors;
    const uint8_t *frame;
    for (unsigned elapsed=0;(frame=hud_view_frame(&colors))!=NULL;elapsed+=5) {
        if (elapsed%step==0) {
            putchar(2);
            fwrite(frame,1,64000,stdout);
            put_palette(colors);
        }
        hud_view_advance(5);
    }
    putchar(0);
}

static int mirror_case(unsigned pose,int companion,unsigned start)
{
    for (unsigned i=0;i<256;++i) palette[i]=(i*0x10305u+pose*0x40404u)&0xfcfcfcu;
    /* The palace room palette is installed. */
    size_t size;
    uint8_t *por=archive_load("POR.HSQ",&size);
    static uint8_t scratch[64000];
    int drawn=por && sprite_draw(por,size,0,scratch,palette,0,0);
    free(por);
    if (!drawn) return 0;
    world.ticks=(uint16_t)((pose/2)*64);
    world.desert_exposure=(uint8_t)((pose&1)*16);
    world.followers=companion ? 128 : 0;
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*13+i/320+pose);
    /* The room's HUD lies under the mirror; 10ED0 keeps it. */
    if (!hud_draw(page,palette,0,9)) return 0;
    reset_menu_stack();
    set_command_menu(MENU_ROOM,CLOSE_NONE,0xff);
    hud_save_panel_background(page);
    fwrite(page,1,sizeof page,stdout);
    world.panel_frame=(uint8_t)start;
    if (!hud_panel_animation(page,start)) return 0;
    put_state();
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
    ticks=0;
    if (play_mirror()<0) return 0;
    putchar(0);
    present(SQUEEZE_STEP_MS);
    fwrite(page,1,sizeof page,stdout);
    put_palette(palette);
    put_state();
    /* 10EB9 leave_palace_mirror, then 1189A(4) and the second 12DB1. */
    if (leave_palace_mirror()!=DISPATCH_ENTER_LOCATION) return 0;
    view_step=6;
    view_ticks=0;
    int left=return_from_palace_mirror();
    view_step=0;
    rising=0;
    putchar(0);
    return left>0 && !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !text_init()) return 1;
    static const char *const files[]={"DNVGA.HSQ","ICONES.HSQ","MIRROR.HSQ",
                                      "PAUL.HSQ","CHAN.HSQ","POR.HSQ",
                                      "DNCHAR.BIN","DNCHAR2.BIN","COMMAND1.HSQ"};
    for (size_t i=0;i<sizeof files/sizeof *files;++i)
        if (!resource(files[i])) return 1;
    play_set_waits(&hooks);
    static const unsigned cases[][3]={{0,0,10},{5,1,10},{12,1,4},{17,0,0}};
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i)
        if (!mirror_case(cases[i][0],(int)cases[i][1],cases[i][2])) return 1;
    putchar(255);
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}

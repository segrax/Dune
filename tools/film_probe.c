/* Emit native film sequences for tools/check_film.py: rescue.c's
   10E77 play_desert_rescue_movie and play.c's 10083 opening panel.
   Every wait_irq writes the screen
   and the six-bit DAC, so the check can compare each IRQ of the DOS
   loop and of its 1C108 scatters. The probe includes play.c and
   rescue.c for their static routines. */
#include "../src/play.c"
#include "../src/rescue.c"
#include "archive.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void put_dac(const unsigned *colors)
{
    for (int i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8) putchar((colors[i]>>shift)&63);
}

static void put_screen(int tag)
{
    putchar(tag);
    fwrite(page,1,sizeof page,stdout);
    put_dac(palette);
}

static void tick(void)
{
    put_screen(1);
    ++runtime.ticks;
}

static int resource(const char *name)
{
    size_t size;
    uint8_t *bytes=archive_load(name,&size);
    if (!bytes || size>65535) {
        free(bytes);
        return 0;
    }
    putchar(size&255);
    putchar((int)(size>>8));
    fwrite(bytes,1,size,stdout);
    free(bytes);
    return !ferror(stdout);
}

/* The screen and DAC patterns the check also writes, the panel at
   START over them, then the whole film and its rewind. */
static int rescue(unsigned start)
{
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*13+i/320);
    for (unsigned i=0;i<256;++i) {
        unsigned c=0;
        for (unsigned k=0;k<3;++k) {
            unsigned v=(i*3+k+start)%64;
            c=c<<8|(v<<2|v>>4);
        }
        palette[i]=c;
    }
    hud_save_panel_background(page);
    world.panel_frame=(uint8_t)start;
    if (!hud_panel_animation(page,start)) return 0;
    runtime.ticks=0x1000;
    if (play_desert_rescue_movie()<0) return 0;
    rescue_stop();
    put_screen(0);
    putchar(world.panel_frame);
    return !ferror(stdout);
}

/* 10083: the default captions, then the cleared page with the panel
   items and pose, for each voice device, language and pose. */
static int initial(unsigned voice,unsigned language,unsigned frame)
{
    for (unsigned i=0;i<sizeof page;++i) page[i]=(uint8_t)(i*7+i/320);
    for (unsigned i=0;i<256;++i) palette[i]=0x040810u*(i&15);
    mixer_devices(voice ? MIXER_DEVICE : 0,MIXER_DEVICE);
    runtime.language=(uint8_t)language;
    ui.captions=ui.saved_captions=1;
    world.panel_frame=(uint8_t)frame;
    mixer_default_captions();
    if (!hud_prepare_initial_panel(page,palette)) return 0;
    put_screen(2);
    putchar(ui.captions);
    putchar(ui.saved_captions);
    return !ferror(stdout);
}

int main(void)
{
    static const PlayWaits hooks={tick};
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !game_init(42) || !state_init() ||
        !resource("DNVGA.HSQ") || !resource("ICONES.HSQ")) return 1;
    play_set_waits(&hooks);
    for (unsigned start=0;start<=10;start+=10)
        if (!rescue(start)) return 1;
    for (unsigned voice=0;voice<2;++voice)
        for (unsigned language=0;language<7;++language)
            if (!initial(voice,language,language*3%11)) return 1;
    game_shutdown();
    archive_close();
    return ferror(stdout)!=0;
}

/* Native centrepiece blits and the saved strips used during panel travel. */
#include "archive.h"
#include "actors.h"
#include "hud.h"
#include "init.h"
#include "map.h"
#include "play.h"
#include "state.h"
#include "text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static uint8_t page[64000],base[64000];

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

static int draw(unsigned pose)
{
    if (!hud_panel_animation(page,pose)) return 0;
    fwrite(page,1,sizeof page,stdout);
    return !ferror(stdout);
}

static void emit(const uint8_t *screen,const unsigned *palette)
{
    fwrite(screen,1,64000,stdout);
    for (unsigned i=0;i<256;++i)
        for (int shift=18;shift>=2;shift-=8)
            putchar((palette[i]>>shift)&63);
}

/* Use distinct scenes, including in the strip underneath the panel. */
static int scene(unsigned depth,int incoming,unsigned *palette)
{
    for (unsigned i=0;i<sizeof page;++i)
        page[i]=(uint8_t)(base[i]+incoming*113);
    world.panel_frame=(uint8_t)depth;
    if (!hud_draw(page,palette,incoming ? 10 : 7,2)) return 0;
    for (unsigned i=0;i<256;++i)
        palette[i]=(i*0x10203u+incoming*0x456789u)&0xffffff;
    palette[0]=0;
    palette[255]=0xffffff;
    emit(page,palette);
    return 1;
}

static int view_change(unsigned depth)
{
    unsigned palette[256]={0};
    if (!scene(depth,0,palette)) return 0;
    hud_view_capture(page,palette,depth);
    if (!scene(10,1,palette)) return 0;
    const World initial=world;
    static uint8_t target[64000];
    memcpy(target,page,sizeof target);
    if (!hud_view_begin(page,palette)) return 0;
    /* Sample every deadline but advance one millisecond at a time. */
    unsigned ms=0,frames=0;
    const unsigned *colors;
    const uint8_t *screen;
    while ((screen=hud_view_frame(&colors))!=NULL) {
        emit(screen,colors);
        ++frames;
        unsigned duration=depth && !ms ? 40 : ms<(depth ? 520u : 480u) ? 15 : 40;
        for (unsigned i=1;i<duration;++i)
            if (hud_view_advance(1)) return 0;
        if (!hud_view_advance(1)) return 0;
        ms+=duration;
        if (ms>880) return 0;
    }
    if (frames!=(depth ? 35u : 42u) || memcmp(page,target,sizeof target) ||
        memcmp(&initial,&world,sizeof initial)) return 0;
    hud_view_capture(page,palette,depth);
    if (!hud_view_begin(page,palette) || !hud_view_advance(497)) return 0;
    hud_view_cancel();
    return !hud_view_frame(NULL) && !hud_view_advance(1);
}

static int map_prompt(void)
{
    unsigned palette[256]={0},commands[5];
    world.panel_frame=10;
    if (!hud_draw(page,palette,7,2)) return 0;
    hud_view_capture(page,palette,10);
    if (!map_strategy(page,palette,1,0,commands)) return 0;
    world.current_view=255; /* 15A3D */
    map_instructions(page);
    const uint8_t *clean=map_unobscured_page();
    if (!clean || !memcmp(clean,page,100*320) || !hud_view_begin(page,palette)) return 0;
    if (!hud_view_advance(505) || memcmp(hud_view_frame(NULL),clean,100*320)) return 0;
    if (!hud_view_advance(15) || memcmp(hud_view_frame(NULL),page,100*320)) return 0;
    if (!hud_view_advance(40) || memcmp(hud_view_frame(NULL),page,sizeof page)) return 0;
    return hud_view_advance(40) && !hud_view_frame(NULL);
}

/* Close the conversation on the same tick as an existing phase, then
   poll at the next boundary and across wrap. No game RNG runs here. */
static int blink(void)
{
    static const struct {
        uint16_t tick;
        int actor;
        int hidden;
    } actions[]={
        {0,0,0},{63,1,0},{64,0,0},{65,0,0},{128,0,0},{129,4,0},
        {192,0,1},{255,0,0},{256,0,0},{4096,0,0},{16384+4096,0,0},
        {65535,0,0},{0,0,0},{64,0,0},{65,2,0},{128,0,0},{129,-4,0},
        {192,0,0},{193,1,0},{256,0,0},{257,-1,0}
    };
    unsigned palette[256]={0};
    uint16_t seed=random_word_state(),masked=random_masked_state();
    world.flight=0;
    world.companions[0]=world.companions[1]=255;
    if (!hud_draw(page,palette,15,1)) return 0;
    fwrite(page,1,sizeof page,stdout);
    unsigned count=sizeof actions/sizeof actions[0];
    putchar((int)count+18);
    for (unsigned i=0;i<count+18;++i) {
        uint16_t tick=i<count ? actions[i].tick : (uint16_t)((5+i-count)*64);
        int actor=i<count ? actions[i].actor : i==count ? 4 : 0;
        int hidden=i<count && actions[i].hidden;
        if (actor) {
            unsigned id=(unsigned)abs(actor);
            world.actors[id].flags=actor>0 ? 0x40 : 0;
            actor_end_dialogue(id);
            if (!hud_draw(page,palette,15,1)) return 0;
        }
        World before=world;
        int changed=hud_blink_companions(page,tick,hidden);
        if (memcmp(&before,&world,sizeof before) ||
            seed!=random_word_state() || masked!=random_masked_state()) return 0;
        putchar(tick&255);
        putchar(tick>>8);
        putchar(actor&255);
        putchar(hidden);
        putchar(changed);
        putchar(runtime.companion_phase);
        fwrite(world.companions,1,2,stdout);
        fwrite(ui.companion_timer,1,2,stdout);
        fwrite(page,1,sizeof page,stdout);
    }
    return !ferror(stdout);
}

/* The CD ships repeatable arrows but leaves the alternate-image flag
   clear. Exercise the same records again with just that bit set. */
static int buttons(void)
{
    const DirectionPanel *panels[]={&ui.room_panel,&destination_panel,
                                    &steering_panel,&globe_panel};
    const uint16_t times[]={65535,0,1,50,51,52,401};
    /* As check_panel.py clears 1B18: no book hotspot over the globe arrows. */
    ui.panel_items[3].flags=0;
    for (int art=0;art<=1;++art)
        for (unsigned p=0;p<4;++p)
            for (int i=0;i<4;++i) {
                ui.active_panel=*panels[p];
                PanelControl *item=&ui.active_panel.arrows[i];
                if (!(item->flags&128)) continue;
                if (item->flags&0x2000) return 0;
                if (art) item->flags|=0x2000;
                const DirectionPanel before=ui.active_panel;
                int x=(item->bounds.left+item->bounds.right)/2;
                int y=(item->bounds.top+item->bounds.bottom)/2;
                memcpy(page,base,sizeof page);
                int result=hud_press_control(page,x,y,65486);
                if (!!(result&HUD_PRESSED)!=art || memcmp(&ui.active_panel,&before,sizeof before))
                    return 0;
                putchar(result);
                fwrite(page,1,sizeof page,stdout);
                for (int j=0;j<7;++j)
                    putchar(hud_repeat_control(j==1 ? 0 : x,y,times[j])+1);
                if (hud_release_control(page)!=art || hud_release_control(page) ||
                    hud_repeat_control(x,y,500)!=-1) return 0;
                fwrite(page,1,sizeof page,stdout);
            }
    return !ferror(stdout);
}

int main(void)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout),_O_BINARY)==-1) return 1;
#endif
    if (!archive_open("data/DUNE.DAT") || !resource("DNVGA.HSQ") ||
        !resource("ICONES.HSQ")) return 1;
    for (unsigned i=0;i<sizeof base;++i) base[i]=(uint8_t)(i*13+i/320);
    for (unsigned pose=0;pose<=10;++pose) {
        memcpy(page,base,sizeof page);
        if (!draw(pose)) return 1;
    }
    PanelBackdrop saved;
    hud_panel_capture(&saved,base);
    /* Supply a separate saved page or the ten-line strip used by 11803. */
    for (int sequence=0;sequence<3;++sequence) {
        memcpy(page,base,sizeof page);
        if (!hud_panel_animation(page,sequence ? 10 : 0)) return 1;
        for (int step=1;step<=10;++step) {
            if (!hud_panel_refresh(page,&saved,sequence ? 10-step : step,sequence==2))
                return 1;
            fwrite(page,1,sizeof page,stdout);
        }
    }
    if (!game_init(42) || !state_init() || !text_init()) return 1;
    if (!view_change(10) || !view_change(3) || !view_change(0) || !map_prompt() ||
        !blink() || !buttons()) return 1;
    text_close();
    game_shutdown();
    archive_close();
    return ferror(stdout);
}
